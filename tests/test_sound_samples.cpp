// 段階 83: 効果音は合成音を作り、調整値をかけて鳴らす。仕様は docs/plans/49-revision38.md。
#include <cmath>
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

TEST(synth_sounds_are_audible_mono_and_repeatable) {
    for (SoundId id : {SoundId::MissileFired, SoundId::CannonFired, SoundId::Destroyed,
                       SoundId::FleetDestroyed}) {
        const WavData w = synthSound(id);
        CHECK_EQ(w.sampleRate, 44100);
        CHECK_EQ(w.channels, 1);
        CHECK(peakOf(w.samples) >= 0.2 && peakOf(w.samples) <= 1.0);
        CHECK(w.samples == synthSound(id).samples);  // 毎回同じ音
    }
    CHECK(synthSound(SoundId::None).samples.empty());
    // 艦隊の撃破は重い「ボン」
    CHECK(synthSound(SoundId::FleetDestroyed).samples.size() > synthSound(SoundId::Destroyed).samples.size());
}

// 「ジー」は繰り返し鳴らすので、途中で小さくならない。「ポン」「ボン」は消えて終わる。
TEST(synth_laser_sustains_and_the_others_die_away) {
    auto part = [](const WavData& w, size_t from, size_t len) {
        return peakOf(std::vector<float>(w.samples.begin() + from, w.samples.begin() + from + len));
    };
    const WavData laser = synthSound(SoundId::CannonFired);
    const size_t n = laser.samples.size();
    CHECK(part(laser, 0, 2000) > 0.2);
    CHECK(part(laser, n - 2000, 2000) > 0.2);
    for (SoundId id : {SoundId::MissileFired, SoundId::Destroyed, SoundId::FleetDestroyed}) {
        const WavData w = synthSound(id);
        CHECK(w.samples.size() <= 44100u);
        CHECK(part(w, w.samples.size() - 200, 200) < 0.05);
    }
}

// 「ポン」は短いので、小さく聞こえないように最大近くまで使い、波も太らせる。
TEST(synth_missile_is_loud_enough) {
    const WavData w = synthSound(SoundId::MissileFired);
    CHECK(peakOf(w.samples) >= 0.9);
    double sum = 0.0;
    for (size_t i = 0; i < 1323; ++i) sum += w.samples[i] * w.samples[i];  // 最初の 0.03 秒
    CHECK(std::sqrt(sum / 1323) >= 0.5);
}

TEST(sound_destroyed_differs_for_fleet_and_squad) {
    BattleEvent e{BattleEventType::Destroyed, 1, 1};
    CHECK(soundForEvent(e) == SoundId::FleetDestroyed);
    e.squad = true;
    CHECK(soundForEvent(e) == SoundId::Destroyed);
    CHECK(soundPriority(SoundId::FleetDestroyed) > soundPriority(SoundId::Destroyed));
    CHECK_EQ(kSoundKinds, 4);  // 艦隊への命中は分隊の撃破と 1 つの音
    Settings s = defaultSettings();
    s.sound[3].volume = 70;
    CHECK(parseSettings(serializeSettings(s)).sound[3] == s.sound[3]);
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
    for (SoundId id : {SoundId::MissileFired, SoundId::CannonFired, SoundId::Destroyed, SoundId::FleetDestroyed}) {
        SoundTune expected;
        // ユーザーが開発画面で調整した値（段階 85）
        if (id == SoundId::MissileFired) expected.volume = 50;
        if (id == SoundId::CannonFired) {
            expected.wavelength = 90;
            expected.volume = 60;
        }
        CHECK(defaultSoundTune(id) == expected);
    }
    const Settings s = defaultSettings();
    Settings m = s;
    m.sound[2] = SoundTune{120, 80, 10, 90, 300, 5000, 8, 60};
    CHECK(parseSettings(serializeSettings(m)).sound[2] == m.sound[2]);
}

// 前の版が保存した行（se.* と sample.*）で、初期値が上書きされないこと。
TEST(sample_old_lines_do_not_override_new_defaults) {
    const Settings r = parseSettings("format=5\nse.missile.pitch=75\nsample.missile.length=30\nsample.destroyed.pitch=70\nsound.missile.pitch=70\nsound.missile.volume=30\nsynth.hit.volume=40\nsynth.missile.wavelength=170\ntone.laser.volume=80\n");
    CHECK(r.sound[0] == defaultSoundTune(SoundId::MissileFired));
    CHECK(r.sound[1] == defaultSoundTune(SoundId::CannonFired));
    CHECK(r.sound[2] == SoundTune{});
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
            if (soundForEvent(e) == SoundId::Destroyed) ++hits;
    }
    CHECK_EQ(hits, 1);
    CHECK(b.fireCannon(0, 1));  // レーザーの命中は無音
    for (int i = 0; i < 10; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) CHECK(soundForEvent(e) != SoundId::Destroyed);
    }
}
