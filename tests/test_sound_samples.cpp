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

TEST(sample_shape_wavelength_and_amplitude) {
    const WavData src = ramp();
    SoundTune t;
    CHECK(shapeSample(src, t).samples == src.samples);  // 初期値は元のまま
    CHECK_EQ(shapeSample(src, t).channels, 2);
    t.wavelength = 200;  // 波長を延ばすと低く、長くなる
    CHECK_EQ(shapeSample(src, t).samples.size(), src.samples.size() * 2);
    t.wavelength = 50;
    CHECK_EQ(shapeSample(src, t).samples.size(), src.samples.size() / 2);
    t = SoundTune{};
    t.volume = 50;  // 振幅
    CHECK(std::fabs(peakOf(shapeSample(src, t).samples) - 0.25) < 0.01);
    CHECK(shapeSample(WavData{}, t).samples.empty());
    WavData back;
    CHECK(parseWav(makeWavBytes(src.samples, 44100, 100, 2), back, nullptr));
    CHECK_EQ(back.channels, 2);
    CHECK_EQ(back.samples.size(), src.samples.size());
}

TEST(sample_shape_range_keeps_the_chosen_part) {
    const WavData src = ramp();
    SoundTune t;
    t.start = 20;
    t.end = 70;
    const WavData out = shapeSample(src, t);
    CHECK_EQ(out.samples.size(), src.samples.size() / 2);
    CHECK(out.samples[250 * 2] == src.samples[450 * 2]);  // 中ほどは元の 20% 先と同じ
    CHECK(std::fabs(out.samples.front()) <= 0.02);  // 切り口で鳴らない
    CHECK(std::fabs(out.samples.back()) <= 0.02);
    t = SoundTune{};
    t.end = 50;  // 終わりだけ切ると、頭は元のまま
    CHECK(shapeSample(src, t).samples.front() == src.samples.front());
}

TEST(sample_shape_filters_cut_low_and_high) {
    auto tone = [](double hz) {
        WavData w;
        w.sampleRate = 44100;
        w.channels = 1;
        for (int i = 0; i < 44100; ++i) w.samples.push_back(static_cast<float>(0.5 * std::sin(6.283185307 * hz * i / 44100)));
        return w;
    };
    auto tail = [](const WavData& w) {  // 立ち上がりを除いた大きさ
        return peakOf(std::vector<float>(w.samples.begin() + w.samples.size() / 2, w.samples.end()));
    };
    SoundTune low;
    low.lowCut = 1000;
    CHECK(tail(shapeSample(tone(100), low)) < 0.05);
    CHECK(tail(shapeSample(tone(8000), low)) > 0.45);
    SoundTune high;
    high.highCut = 1000;
    CHECK(tail(shapeSample(tone(8000), high)) < 0.05);
    CHECK(tail(shapeSample(tone(100), high)) > 0.45);
}

TEST(sample_shape_wobble_swings_the_amplitude) {
    WavData src;
    src.sampleRate = 1000;
    src.channels = 1;
    src.samples.assign(1000, 0.5f);
    SoundTune t;
    t.wobbleRate = 5;  // 1 秒に 5 回（200 フレームで 1 周）
    CHECK(shapeSample(src, t).samples == src.samples);  // 深さ 0 は何もしない
    t.wobbleDepth = 100;
    const WavData out = shapeSample(src, t);
    CHECK(std::fabs(out.samples[0] - 0.5) < 0.001);
    CHECK(std::fabs(out.samples[100]) < 0.001);
    CHECK(std::fabs(out.samples[200] - 0.5) < 0.001);
    t.wobbleRate = 0;
    CHECK(shapeSample(src, t).samples == src.samples);
}

TEST(sample_tune_is_clamped) {
    SoundTune t{1, 999, 100, 0, 99999, 1, 999, 999};
    const SoundTune c = clampSoundTune(t);
    CHECK_EQ(c.wavelength, 50);
    CHECK_EQ(c.volume, 200);
    CHECK_EQ(c.start, 99);
    CHECK_EQ(c.end, 100);  // 終わりは必ず始まりより後
    CHECK_EQ(c.lowCut, 2000);
    CHECK_EQ(c.highCut, 200);
    CHECK_EQ(c.wobbleRate, 30);
    CHECK_EQ(c.wobbleDepth, 100);
}

TEST(sample_waveform_peaks_share_one_time_axis) {
    WavData w;
    w.channels = 2;
    w.sampleRate = 44100;
    w.samples = {0.1f, -0.2f, 0.5f, 0.0f, -0.7f, 0.3f, 0.2f, 0.2f};  // 4 フレーム
    const std::vector<WavePeak> p = waveformPeaks(w, 4, 8);  // 8 フレーム分の横幅
    CHECK_EQ(p.size(), 4u);
    CHECK(p[0].lo == -0.2f && p[0].hi == 0.5f);
    CHECK(p[1].lo == -0.7f && p[1].hi == 0.3f);
    CHECK(p[2].lo == 0.0f && p[2].hi == 0.0f);  // データの先は無音
    CHECK(waveformPeaks(WavData{}, 3, 0)[1].hi == 0.0f);
    CHECK(waveformPeaks(w, 0, 4).empty());
}

TEST(sample_default_tunes_keep_the_original_sound) {
    for (SoundId id : {SoundId::MissileFired, SoundId::CannonFired, SoundId::Hit, SoundId::Destroyed}) {
        SoundTune expected;
        if (id == SoundId::Hit) expected.volume = 40;  // 命中は撃破の音を小さく
        CHECK(defaultSoundTune(id) == expected);
    }
    const Settings s = defaultSettings();
    CHECK_EQ(s.sound[2].volume, 40);
    Settings m = s;
    m.sound[3] = SoundTune{120, 80, 10, 90, 300, 5000, 8, 60};
    CHECK(parseSettings(serializeSettings(m)).sound[3] == m.sound[3]);
}

// 前の版が保存した行（se.* と sample.*）で、初期値が上書きされないこと。
TEST(sample_old_lines_do_not_override_new_defaults) {
    const Settings r = parseSettings("format=5\nse.missile.pitch=75\nsample.missile.length=30\nsample.destroyed.pitch=70\nsound.missile.pitch=70\nsound.missile.length=30\n");
    CHECK(r.sound[0] == SoundTune{});
    CHECK(r.sound[3] == SoundTune{});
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
