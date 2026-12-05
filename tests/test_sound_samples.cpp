// 段階 80: 効果音は素材（assets/se/*.bin。そのままでは再生できない形）を調整して鳴らす。
// 仕様は docs/plans/47-revision36.md。
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/settings.h"
#include "core/sim.h"
#include "core/sound.h"
#include "core/view.h"
#include "core/wav.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

std::vector<unsigned char> asset(const char* name) {
    std::string dir = __FILE__;
    const size_t slash = dir.find_last_of("/\\");
    dir = slash == std::string::npos ? std::string(".") : dir.substr(0, slash);
    std::ifstream in(dir + "/../assets/se/" + name + ".bin", std::ios::binary);
    return std::vector<unsigned char>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

double peakOf(const std::vector<float>& v) {
    double p = 0.0;
    for (float x : v) p = std::fmax(p, std::fabs(x));
    return p;
}

// ステレオ 1000 フレーム（左と右で大きさが違う）。
WavData ramp() {
    WavData w;
    w.sampleRate = 44100;
    w.channels = 2;
    for (int i = 0; i < 1000; ++i) {
        const float v = (i / 10) % 2 ? 0.5f : -0.5f;
        w.samples.push_back(v);
        w.samples.push_back(v / 2);
    }
    return w;
}

}  // namespace

TEST(sample_assets_are_hidden_and_decode_to_audible_sound) {
    for (const char* name : {"laser", "missile", "destroyed"}) {
        const std::vector<unsigned char> hidden = asset(name);
        CHECK(!hidden.empty());
        WavData w;
        CHECK(!parseWav(hidden, w, nullptr));  // そのままでは読めない
        CHECK(unscrambleAudio(unscrambleAudio(hidden)) == hidden);
        CHECK(parseWav(unscrambleAudio(hidden), w, nullptr));
        CHECK_EQ(w.sampleRate, 44100);  // 元の素材のまま
        CHECK_EQ(w.channels, 2);
        const WavData s = decodeSample(hidden);
        CHECK(s.samples == w.samples);  // 無音を削ったり継ぎ目を加工したりしない
        CHECK(peakOf(s.samples) >= 0.1);
    }
    CHECK(decodeSample({1, 2, 3}).samples.empty());
}

TEST(sample_shape_pitch_length_volume) {
    const WavData src = ramp();
    SoundTune t;
    CHECK(shapeSample(src, t).samples == src.samples);  // 100% は元のまま
    CHECK_EQ(shapeSample(src, t).channels, 2);
    t.pitch = 50;  // 低くすると長くなる
    CHECK_EQ(shapeSample(src, t).samples.size(), src.samples.size() * 2);
    t = SoundTune{};
    t.length = 50;
    CHECK_EQ(shapeSample(src, t).samples.size(), src.samples.size() / 2);
    CHECK(std::fabs(shapeSample(src, t).samples.back()) <= 0.02);  // 切り口で鳴らない
    t = SoundTune{};
    t.volume = 50;
    CHECK(std::fabs(peakOf(shapeSample(src, t).samples) - 0.25) < 0.01);
    CHECK(shapeSample(WavData{}, t).samples.empty());
    const SoundTune c = clampSoundTune(SoundTune{1, 999, 999});
    CHECK_EQ(c.pitch, 50);
    CHECK_EQ(c.length, 100);
    CHECK_EQ(c.volume, 200);
    WavData back;
    CHECK(parseWav(makeWavBytes(src.samples, 44100, 100, 2), back, nullptr));
    CHECK_EQ(back.channels, 2);
    CHECK_EQ(back.samples.size(), src.samples.size());
}

TEST(sample_default_tunes_keep_the_original_sound) {
    for (SoundId id : {SoundId::MissileFired, SoundId::CannonFired, SoundId::Hit, SoundId::Destroyed}) {
        const SoundTune t = defaultSoundTune(id);
        CHECK_EQ(t.pitch, 100);
        CHECK_EQ(t.length, 100);
        CHECK_EQ(t.volume, id == SoundId::Hit ? 40 : 100);  // 命中は撃破の音を小さく
    }
    const Settings s = defaultSettings();
    CHECK_EQ(s.sound[2].volume, 40);
    Settings m = s;
    m.sound[3].pitch = 120;
    CHECK_EQ(parseSettings(serializeSettings(m)).sound[3].pitch, 120);
}

// 前の版が保存した行（se.* と sample.*）で、初期値が上書きされないこと。
TEST(sample_old_lines_do_not_override_new_defaults) {
    const Settings r = parseSettings("format=5\nse.missile.pitch=75\nsample.missile.length=30\nsample.destroyed.pitch=70\n");
    CHECK_EQ(r.sound[0].pitch, 100);
    CHECK_EQ(r.sound[0].length, 100);
    CHECK_EQ(r.sound[3].pitch, 100);
}

TEST(sample_hit_sound_only_for_missile_on_hidden_flagship) {
    Battle b(BattleConfig{});
    CHECK(b.setSpeed(1, 2));
    CHECK(b.setSpeed(1, 0));
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + 250.0}));
    CHECK(orderTorpid(b, 0));
    int hits = 0;
    for (int i = 0; i < 150; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents())
            if (soundForEvent(e) == SoundId::Hit) ++hits;
    }
    CHECK_EQ(hits, 1);
    CHECK(b.fireCannon(0, 1));  // レーザーの命中は無音
    for (int i = 0; i < 10; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) CHECK(soundForEvent(e) != SoundId::Hit);
    }
}
