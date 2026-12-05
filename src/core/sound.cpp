#include "core/sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "core/wav.h"

namespace tdos {

namespace {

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
        case BattleEventType::Hit: return e.hiddenMissileHit ? SoundId::Hit : SoundId::None;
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

SoundTune clampSoundTune(const SoundTune& t) {
    auto c = [](int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); };
    return SoundTune{c(t.pitch, 50, 200), c(t.length, 10, 100), c(t.volume, 0, 200)};
}

SoundTune defaultSoundTune(SoundId s) {
    SoundTune t;  // 元の素材のまま
    if (s == SoundId::Hit) t.volume = 40;  // 撃破の素材を小さく
    return t;
}

std::vector<unsigned char> unscrambleAudio(const std::vector<unsigned char>& bytes) {
    std::vector<unsigned char> out(bytes);
    for (unsigned char& b : out) b ^= 0x5A;
    return out;
}

WavData decodeSample(const std::vector<unsigned char>& hidden) {
    WavData w;
    if (!parseWav(unscrambleAudio(hidden), w, nullptr)) return WavData{};
    return w;
}

WavData shapeSample(const WavData& source, const SoundTune& tune) {
    if (source.samples.empty() || source.channels < 1) return WavData{};
    const SoundTune t = clampSoundTune(tune);
    const size_t channels = static_cast<size_t>(source.channels);
    const size_t frames = source.samples.size() / channels;
    const double step = t.pitch / 100.0;  // 読み出しの速さ（遅いほど低くて長い）
    const size_t n = static_cast<size_t>(frames / step) * static_cast<size_t>(t.length) / 100;
    const size_t fade = std::max<size_t>(1, std::min<size_t>(n / 4, static_cast<size_t>(source.sampleRate / 20)));
    WavData out;
    out.sampleRate = source.sampleRate;
    out.channels = source.channels;
    out.samples.resize(n * channels);
    for (size_t i = 0; i < n; ++i) {
        const double pos = i * step;
        const size_t k = std::min(static_cast<size_t>(pos), frames - 1);
        const size_t k2 = std::min(k + 1, frames - 1);
        double gain = t.volume / 100.0;
        if (t.length < 100 && n - 1 - i < fade) gain *= static_cast<double>(n - 1 - i) / fade;  // 切り口で鳴らさない
        for (size_t c = 0; c < channels; ++c) {
            const double now = source.samples[k * channels + c];
            const double v = (now + (source.samples[k2 * channels + c] - now) * (pos - k)) * gain;
            out.samples[i * channels + c] = static_cast<float>(std::max(-1.0, std::min(1.0, v)));
        }
    }
    return out;
}

std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent, int channels) {
    const unsigned ch = static_cast<unsigned>(std::max(1, channels));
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
    put16(b, ch);
    put32(b, rate);
    put32(b, rate * 2ul * ch);
    put16(b, 2 * ch);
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
