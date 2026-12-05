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

std::vector<float> ramp() {
    std::vector<float> v(2000);
    for (size_t i = 0; i < v.size(); ++i) v[i] = (i / 10) % 2 ? 0.5f : -0.5f;
    return v;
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
        CHECK_EQ(w.sampleRate, kSampleSoundRate);
        CHECK_EQ(w.channels, 1);
        const std::vector<float> s = decodeSample(hidden, std::string(name) == "laser");
        CHECK(peakOf(s) >= 0.1);
    }
    CHECK(decodeSample({1, 2, 3}, false).empty());
}

TEST(sample_shape_pitch_length_volume) {
    const std::vector<float> src = ramp();
    SoundTune t;
    CHECK(shapeSample(src, t) .size() == src.size());
    t.pitch = 50;  // 低くすると長くなる
    CHECK(shapeSample(src, t).size() > src.size() * 3 / 2);
    t = SoundTune{};
    t.length = 50;
    CHECK_EQ(shapeSample(src, t).size(), src.size() / 2);
    CHECK(std::fabs(shapeSample(src, t).back()) <= 0.02);  // 切り口で鳴らない
    t = SoundTune{};
    t.volume = 50;
    CHECK(std::fabs(peakOf(shapeSample(src, t)) - 0.25) < 0.01);
    CHECK(shapeSample({}, t).empty());
    const SoundTune c = clampSoundTune(SoundTune{1, 999, 999});
    CHECK_EQ(c.pitch, 50);
    CHECK_EQ(c.length, 100);
    CHECK_EQ(c.volume, 200);
}

TEST(sample_default_tunes_follow_the_request) {
    CHECK(defaultSoundTune(SoundId::MissileFired).pitch < 100);
    CHECK(defaultSoundTune(SoundId::MissileFired).length < 100);
    CHECK(defaultSoundTune(SoundId::Destroyed).pitch < 100);
    CHECK_EQ(defaultSoundTune(SoundId::Hit).pitch, defaultSoundTune(SoundId::Destroyed).pitch);
    CHECK(defaultSoundTune(SoundId::Hit).volume < defaultSoundTune(SoundId::Destroyed).volume);
    const Settings s = defaultSettings();
    CHECK_EQ(s.sound[0].length, defaultSoundTune(SoundId::MissileFired).length);
    Settings m = s;
    m.sound[3].pitch = 120;
    CHECK_EQ(parseSettings(serializeSettings(m)).sound[3].pitch, 120);
    CHECK_EQ(parseSettings("sample.hit.variant=2\nsample.hit.noise=9\n").sound[2].volume, s.sound[2].volume);  // 昔の行は無視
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

// 合成音の版が保存した se.* の行（すべて 100）で、素材の初期値が上書きされないこと。
TEST(sample_old_synth_lines_do_not_override_new_defaults) {
    const Settings r = parseSettings("format=5\nse.missile.pitch=100\nse.missile.length=100\nse.destroyed.pitch=100\n");
    CHECK_EQ(r.sound[0].pitch, defaultSoundTune(SoundId::MissileFired).pitch);
    CHECK_EQ(r.sound[0].length, defaultSoundTune(SoundId::MissileFired).length);
    CHECK_EQ(r.sound[3].pitch, defaultSoundTune(SoundId::Destroyed).pitch);
}
