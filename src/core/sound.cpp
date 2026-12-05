#include "core/sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tdos {

namespace {

const double kPi = 3.14159265358979323846;

void put16(std::vector<unsigned char>& b, unsigned v) {
    b.push_back(static_cast<unsigned char>(v & 0xff));
    b.push_back(static_cast<unsigned char>((v >> 8) & 0xff));
}
void put32(std::vector<unsigned char>& b, unsigned long v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<unsigned char>((v >> (8 * i)) & 0xff));
}

}  // namespace

SoundId soundForEvent(const BattleEvent& e) {
    switch (e.type) {
        case BattleEventType::MissileFired: return SoundId::MissileFired;
        case BattleEventType::CannonFired: return SoundId::CannonFired;
        case BattleEventType::Hit: return SoundId::Hit;
        case BattleEventType::Destroyed: return SoundId::Destroyed;
        case BattleEventType::BeamLost: return SoundId::None;
    }
    return SoundId::None;
}

int soundPriority(SoundId s) {
    switch (s) {
        case SoundId::None: return 0;
        case SoundId::MissileFired: return 1;
        case SoundId::CannonFired: return 2;
        case SoundId::Hit: return 3;
        case SoundId::Destroyed: return 4;
    }
    return 0;
}

int chooseVoice(const std::vector<VoiceState>& voices, int priority) {
    int best = -1;
    for (size_t i = 0; i < voices.size(); ++i) {
        const VoiceState& v = voices[i];
        if (!v.busy) return static_cast<int>(i);
        if (v.priority > priority) continue;
        const VoiceState* b = best < 0 ? nullptr : &voices[static_cast<size_t>(best)];
        if (!b || v.priority < b->priority || (v.priority == b->priority && v.order < b->order)) best = static_cast<int>(i);
    }
    return best;
}

namespace {

// ベースの案 1 つ分の作り方。音は「下がる（上がる）音」＋「雑音」を、一定の速さで刻んで、減衰させる。
struct Recipe {
    const char* name;
    double seconds;
    double f0, f1;    // 音の高さ（Hz）。f0 から f1 へ
    double glide;     // f1 へ近づく速さ
    double square;    // 0 = 正弦波、1 = 角張った波
    double tone;      // 音の大きさ
    double noise;     // 雑音の大きさ
    double cutoff;    // 雑音のこもり具合（Hz。大きいほど明るい）
    double bright;    // 1 なら雑音の高い成分だけ（火花）
    double modHz;     // 刻みの速さ
    double modDepth;  // 刻みの深さ（0〜1）
    double jitter;    // 約 8ms ごとの高さの乱れ（0〜1）
    double decay;     // 減衰の速さ（0 = 減衰しない）
};

// [音][案]。順は ミサイル・レーザー・命中・撃破。
const Recipe kRecipes[kSoundKinds][kSoundVariants] = {
    {{"噴射", 0.28, 900, 300, 6, 0.0, 0.2, 1.1, 2500, 0, 30, 0.2, 0.0, 6},
     {"電子音", 0.18, 2200, 500, 14, 0.6, 0.55, 0.08, 4000, 0, 40, 0.3, 0.0, 12},
     {"発射管", 0.22, 220, 60, 18, 0.0, 0.8, 0.6, 700, 0, 25, 0.2, 0.0, 14}},
    {{"放電", 0.5, 1100, 1100, 0, 1.0, 0.18, 0.7, 2500, 1, 120, 0.75, 0.6, 0},
     {"ビーム", 0.5, 880, 880, 0, 0.2, 0.4, 0.06, 5000, 0, 24, 0.35, 0.02, 0},
     {"溶接", 0.5, 130, 130, 0, 0.7, 0.15, 0.9, 3500, 0, 48, 0.8, 0.15, 0}},
    {{"打撃", 0.18, 195, 55, 25, 0.0, 0.8, 0.5, 2500, 0, 30, 0.2, 0.0, 18},
     {"金属", 0.25, 740, 700, 3, 0.3, 0.5, 0.2, 6000, 1, 180, 0.6, 0.0, 14},
     {"電子", 0.15, 320, 180, 10, 1.0, 0.4, 0.1, 3000, 0, 55, 0.5, 0.0, 16}},
    {{"爆発", 0.75, 128, 38, 6, 0.0, 0.5, 1.4, 1200, 0, 14, 0.3, 0.0, 4},
     {"崩壊", 0.7, 600, 50, 5, 0.3, 0.25, 0.9, 2000, 0, 35, 0.6, 0.3, 4},
     {"レトロ", 0.6, 300, 60, 4, 1.0, 0.45, 0.3, 900, 0, 18, 0.9, 0.5, 3}},
};

const Recipe* recipeOf(SoundId s, int variant) {
    if (s == SoundId::None || variant < 0 || variant >= kSoundVariants) return nullptr;
    return &kRecipes[static_cast<int>(s) - 1][variant];
}

}  // namespace

SoundTune clampSoundTune(const SoundTune& t) {
    auto c = [](int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); };
    return SoundTune{c(t.variant, 0, kSoundVariants - 1), c(t.pitch, 50, 200), c(t.length, 50, 200),
                     c(t.noise, 0, 200), c(t.rate, 50, 200), c(t.volume, 0, 200)};
}

const char* soundVariantName(SoundId s, int variant) {
    const Recipe* r = recipeOf(s, variant);
    return r ? r->name : "";
}

std::vector<float> synthesizeSound(SoundId s, int sampleRate, const SoundTune& tune) {
    const SoundTune t = clampSoundTune(tune);
    const Recipe* r = recipeOf(s, t.variant);
    if (sampleRate <= 0 || !r) return {};
    const double pitch = t.pitch / 100.0;
    const size_t n = static_cast<size_t>(std::lround(r->seconds * t.length / 100.0 * sampleRate));
    const size_t fade = std::max<size_t>(1, static_cast<size_t>(0.005 * sampleRate));
    const size_t grain = std::max<size_t>(1, static_cast<size_t>(0.008 * sampleRate));
    std::vector<float> out(n);
    uint32_t rng = 12345u;  // 固定の種（同じ入力から同じ音）
    auto next = [&rng]() {
        rng = rng * 1664525u + 1013904223u;
        return static_cast<double>(rng >> 8) / 8388608.0 - 1.0;
    };
    const double a = 1.0 - std::exp(-2.0 * kPi * std::min(r->cutoff * pitch, 0.45 * sampleRate) / sampleRate);
    double phase = 0.0, low = 0.0, wobble = 1.0;
    for (size_t i = 0; i < n; ++i) {
        const double time = static_cast<double>(i) / sampleRate;
        if (i % grain == 0) wobble = 1.0 + r->jitter * next();
        const double f = (r->f1 + (r->f0 - r->f1) * std::exp(-r->glide * time)) * pitch * wobble;
        phase += 2.0 * kPi * f / sampleRate;
        const double sine = std::sin(phase);
        const double tone = (1.0 - r->square) * sine + r->square * (sine >= 0.0 ? 1.0 : -1.0);
        const double white = next();
        low += a * (white - low);
        const double hiss = r->bright > 0.0 ? white - low : low;
        const double mod = 1.0 - r->modDepth * (0.5 + 0.5 * std::sin(2.0 * kPi * r->modHz * t.rate / 100.0 * time));
        double v = (r->tone * tone + r->noise * t.noise / 100.0 * hiss) * mod * std::exp(-r->decay * time);
        double edge = 1.0;
        if (i < fade) edge = static_cast<double>(i) / fade;
        if (n - 1 - i < fade) edge = std::min(edge, static_cast<double>(n - 1 - i) / fade);
        v *= edge * 0.7 * t.volume / 100.0;
        out[i] = static_cast<float>(std::max(-1.0, std::min(1.0, v)));
    }
    return out;
}

std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent) {
    const double vol = std::max(0, std::min(100, volumePercent)) / 100.0;
    const unsigned long dataBytes = static_cast<unsigned long>(mono.size()) * 2ul;
    const unsigned long rate = static_cast<unsigned long>(std::max(0, sampleRate));
    std::vector<unsigned char> b;
    b.reserve(44 + mono.size() * 2);
    const char* riff = "RIFF";
    const char* wave = "WAVEfmt ";
    b.insert(b.end(), riff, riff + 4);
    put32(b, 36ul + dataBytes);
    b.insert(b.end(), wave, wave + 8);
    put32(b, 16);
    put16(b, 1);  // PCM
    put16(b, 1);  // モノラル
    put32(b, rate);
    put32(b, rate * 2ul);
    put16(b, 2);
    put16(b, 16);
    const char* data = "data";
    b.insert(b.end(), data, data + 4);
    put32(b, dataBytes);
    for (float x : mono) {
        double v = std::max(-1.0, std::min(1.0, static_cast<double>(x) * vol));
        const int q = static_cast<int>(std::lround(v * 32767.0));
        put16(b, static_cast<unsigned>(static_cast<std::uint16_t>(static_cast<std::int16_t>(q))));
    }
    return b;
}

}  // namespace tdos
