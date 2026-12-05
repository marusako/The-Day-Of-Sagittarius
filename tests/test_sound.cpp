// 段階 18: 効果音の仕組み（src/core/sound.h）。仕様は docs/plans/08-revision4.md の段階 18。
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "core/sim.h"
#include "core/sound.h"
#include "core/wav.h"
#include "test_main.h"

using namespace tdos;

namespace {
const SoundId kAll[] = {SoundId::MissileFired, SoundId::CannonFired, SoundId::Hit, SoundId::Destroyed};

double seconds(SoundId s) { return synthesizeSound(s, 22050).size() / 22050.0; }

double peak(const std::vector<float>& v) {
    double p = 0;
    for (float x : v) p = std::max(p, static_cast<double>(std::fabs(x)));
    return p;
}

BattleEvent ev(BattleEventType t) { return BattleEvent{t, 0, 0}; }
}  // namespace

TEST(sound_forEvent_maps_each_type) {
    CHECK(soundForEvent(ev(BattleEventType::MissileFired)) == SoundId::MissileFired);
    CHECK(soundForEvent(ev(BattleEventType::CannonFired)) == SoundId::CannonFired);
    CHECK(soundForEvent(ev(BattleEventType::Hit)) == SoundId::Hit);
    CHECK(soundForEvent(ev(BattleEventType::Destroyed)) == SoundId::Destroyed);
}

TEST(sound_priority_order_and_distinct) {
    CHECK(soundPriority(SoundId::Destroyed) > soundPriority(SoundId::Hit));
    CHECK(soundPriority(SoundId::Hit) > soundPriority(SoundId::CannonFired));
    CHECK(soundPriority(SoundId::CannonFired) > soundPriority(SoundId::MissileFired));
}

TEST(sound_synth_lengths_in_range) {
    CHECK(seconds(SoundId::MissileFired) >= 0.12 && seconds(SoundId::MissileFired) <= 0.3);
    CHECK(seconds(SoundId::CannonFired) >= 0.4 && seconds(SoundId::CannonFired) <= 0.6);  // 繰り返す音
    CHECK(seconds(SoundId::Hit) >= 0.1 && seconds(SoundId::Hit) <= 0.3);
    CHECK(seconds(SoundId::Destroyed) >= 0.3 && seconds(SoundId::Destroyed) <= 0.8);
}

TEST(sound_synth_peak_range_and_bounds) {
    for (SoundId s : kAll) {
        std::vector<float> v = synthesizeSound(s, 22050);
        CHECK(!v.empty());
        if (v.empty()) continue;
        double p = peak(v);
        CHECK(p >= 0.1);
        CHECK(p <= 1.0);
        for (float x : v) CHECK(x >= -1.0f && x <= 1.0f);
    }
}

TEST(sound_synth_edges_are_quiet) {
    for (SoundId s : kAll) {
        std::vector<float> v = synthesizeSound(s, 22050);
        if (v.empty()) { CHECK(false); continue; }
        CHECK(std::fabs(v.front()) <= 0.02);
        CHECK(std::fabs(v.back()) <= 0.02);
    }
}

TEST(sound_synth_is_deterministic) {
    for (SoundId s : kAll) CHECK(synthesizeSound(s, 22050) == synthesizeSound(s, 22050));
}

TEST(sound_synth_nonpositive_rate_is_empty) {
    for (SoundId s : kAll) {
        CHECK(synthesizeSound(s, 0).empty());
        CHECK(synthesizeSound(s, -1).empty());
    }
}

TEST(sound_synth_length_scales_with_rate) {
    std::vector<float> v = synthesizeSound(SoundId::Destroyed, 44100);
    double sec = v.size() / 44100.0;
    CHECK(sec >= 0.3 && sec <= 0.8);
}

TEST(sound_wav_roundtrip_values) {
    std::vector<float> mono = {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 0.25f};
    std::vector<unsigned char> bytes = makeWavBytes(mono, 22050, 100);
    CHECK_EQ(bytes.size(), static_cast<size_t>(44 + mono.size() * 2));
    WavData w;
    std::string err;
    CHECK(parseWav(bytes, w, &err));
    CHECK_EQ(w.channels, 1);
    CHECK_EQ(w.sampleRate, 22050);
    CHECK_EQ(w.samples.size(), mono.size());
    for (size_t i = 0; i < w.samples.size() && i < mono.size(); ++i) CHECK(std::fabs(w.samples[i] - mono[i]) <= 1e-3);
}

TEST(sound_wav_volume_scales) {
    std::vector<float> mono = {0.0f, 0.8f, -0.8f, 0.4f};
    WavData w;
    CHECK(parseWav(makeWavBytes(mono, 8000, 50), w, nullptr));
    CHECK_EQ(w.sampleRate, 8000);
    CHECK_EQ(w.samples.size(), mono.size());
    for (size_t i = 0; i < w.samples.size() && i < mono.size(); ++i) CHECK(std::fabs(w.samples[i] - mono[i] * 0.5) <= 1e-3);
}

TEST(sound_wav_volume_zero_is_silent) {
    std::vector<float> mono = {0.8f, -0.8f};
    WavData w;
    CHECK(parseWav(makeWavBytes(mono, 22050, 0), w, nullptr));
    for (float x : w.samples) CHECK(std::fabs(x) <= 1e-3);
}

TEST(sound_wav_volume_is_clamped_to_0_100) {
    std::vector<float> mono = {0.5f, -0.5f};
    WavData hi, lo;
    CHECK(parseWav(makeWavBytes(mono, 22050, 250), hi, nullptr));
    CHECK(parseWav(makeWavBytes(mono, 22050, -30), lo, nullptr));
    CHECK_EQ(hi.samples.size(), 2u);
    CHECK_EQ(lo.samples.size(), 2u);
    if (hi.samples.size() == 2) CHECK(std::fabs(hi.samples[0] - 0.5) <= 1e-3);
    for (float x : lo.samples) CHECK(std::fabs(x) <= 1e-3);
}

TEST(sound_wav_out_of_range_samples_are_clipped) {
    std::vector<float> mono = {2.0f, -2.0f};
    WavData w;
    CHECK(parseWav(makeWavBytes(mono, 22050, 100), w, nullptr));
    CHECK_EQ(w.samples.size(), 2u);
    for (float x : w.samples) CHECK(std::fabs(x) <= 1.0 + 1e-3);
}

TEST(sound_wav_synth_roundtrip) {
    std::vector<float> v = synthesizeSound(SoundId::Hit, 22050);
    WavData w;
    CHECK(parseWav(makeWavBytes(v, 22050, 100), w, nullptr));
    CHECK_EQ(w.samples.size(), v.size());
    for (size_t i = 0; i < w.samples.size() && i < v.size(); ++i) CHECK(std::fabs(w.samples[i] - v[i]) <= 1e-3);
}

TEST(sound_wav_empty_input_has_header_only) {
    std::vector<unsigned char> bytes = makeWavBytes({}, 22050, 100);
    CHECK_EQ(bytes.size(), 44u);
}

// 効果音を重ねて鳴らす枠の選び方（段階 63）。
TEST(sound_voice_prefers_a_free_one) {
    CHECK_EQ(chooseVoice({{true, 4, 1}, {false, 0, 0}, {true, 1, 2}}, 1), 1);
}

TEST(sound_voice_steals_lowest_priority_then_oldest) {
    CHECK_EQ(chooseVoice({{true, 4, 1}, {true, 1, 5}, {true, 1, 3}, {true, 2, 2}}, 3), 2);
    CHECK_EQ(chooseVoice({{true, 2, 7}, {true, 2, 4}}, 2), 1);  // 同じ優先度なら古い方
}

TEST(sound_voice_never_cuts_a_more_important_sound) {
    CHECK_EQ(chooseVoice({{true, 4, 1}, {true, 3, 2}}, 1), -1);
    CHECK_EQ(chooseVoice({}, 4), -1);
}

// 段階 67: レーザーが当たっている間に繰り返す、焼ける音。
TEST(sound_beam_loop_is_audible_deterministic_and_seamless) {
    const std::vector<float> v = synthesizeSound(SoundId::CannonFired, 22050);
    CHECK_EQ(v.size(), static_cast<size_t>(11025));  // 0.5 秒
    CHECK(peak(v) >= 0.2 && peak(v) <= 1.0);
    CHECK(v == synthesizeSound(SoundId::CannonFired, 22050));
    if (!v.empty()) CHECK(std::fabs(v.front()) <= 0.02 && std::fabs(v.back()) <= 0.02);  // 継ぎ目で鳴らない
    CHECK(synthesizeSound(SoundId::CannonFired, 0).empty());
    CHECK(soundForEvent(ev(BattleEventType::CannonFired)) == SoundId::CannonFired);
}
