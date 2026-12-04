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

std::vector<float> synthesizeSound(SoundId s, int sampleRate) {
    if (sampleRate <= 0 || s == SoundId::None) return {};
    double seconds = 0.2, f0 = 400.0, f1 = 400.0, noiseMix = 0.0, decay = 12.0;
    switch (s) {
        case SoundId::None: break;  // 上で返している
        case SoundId::MissileFired: seconds = 0.2; f0 = 900.0; f1 = 300.0; noiseMix = 0.2; decay = 8.0; break;
        case SoundId::CannonFired: seconds = 0.18; f0 = 160.0; f1 = 60.0; noiseMix = 0.4; decay = 14.0; break;
        case SoundId::Hit: seconds = 0.15; f0 = 220.0; f1 = 120.0; noiseMix = 0.6; decay = 18.0; break;
        case SoundId::Destroyed: seconds = 0.6; f0 = 140.0; f1 = 40.0; noiseMix = 0.7; decay = 6.0; break;
    }
    const size_t n = static_cast<size_t>(std::lround(seconds * sampleRate));
    const size_t fade = std::max<size_t>(1, static_cast<size_t>(0.005 * sampleRate));
    std::vector<float> out(n);
    uint32_t rng = 12345u;  // 固定シードのノイズ（同じ入力から同じ列）
    double phase = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double k = static_cast<double>(i) / static_cast<double>(n);
        phase += 2.0 * kPi * (f0 + (f1 - f0) * k) / sampleRate;
        rng = rng * 1664525u + 1013904223u;
        const double noise = static_cast<double>(rng >> 8) / 8388608.0 - 1.0;
        double v = (1.0 - noiseMix) * std::sin(phase) + noiseMix * noise;
        v *= std::exp(-decay * t);
        double edge = 1.0;
        if (i < fade) edge = static_cast<double>(i) / fade;
        if (n - 1 - i < fade) edge = std::min(edge, static_cast<double>(n - 1 - i) / fade);
        v *= edge * 0.8;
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
