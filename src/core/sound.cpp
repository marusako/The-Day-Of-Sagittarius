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

std::vector<float> synthesizeSound(SoundId s, int sampleRate) {
    if (sampleRate <= 0 || s == SoundId::None) return {};
    double seconds = 0.0;
    switch (s) {
        case SoundId::None: break;  // 上で返している
        case SoundId::MissileFired: seconds = 0.3; break;
        case SoundId::CannonFired: seconds = 0.28; break;
        case SoundId::Hit: seconds = 0.2; break;
        case SoundId::Destroyed: seconds = 0.8; break;
    }
    const size_t n = static_cast<size_t>(std::lround(seconds * sampleRate));
    const size_t fade = std::max<size_t>(1, static_cast<size_t>(0.005 * sampleRate));
    std::vector<float> out(n);
    uint32_t rng = 12345u;  // 固定シードのノイズ（同じ入力から同じ列）
    double phase = 0.0, phase2 = 0.0, low = 0.0;
    // 周波数 f の正弦波の位相を 1 サンプル進める。
    auto advance = [sampleRate](double& p, double f) { p += 2.0 * kPi * f / sampleRate; };
    // ノイズを cutoff より低い成分だけにする（1 次のローパス）。
    auto lowpass = [&low, sampleRate](double x, double cutoff) {
        low += (1.0 - std::exp(-2.0 * kPi * cutoff / sampleRate)) * (x - low);
        return low;
    };
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double k = static_cast<double>(i) / static_cast<double>(n);
        rng = rng * 1664525u + 1013904223u;
        const double noise = static_cast<double>(rng >> 8) / 8388608.0 - 1.0;
        double v = 0.0;
        switch (s) {
            case SoundId::None: break;
            case SoundId::MissileFired: {  // 噴射の「シュッ」: 明るさが上がって下がるノイズと、下がる笛の音
                const double swell = std::sin(kPi * std::min(1.0, k * 1.2));
                advance(phase, 1300.0 - 900.0 * k);
                v = (1.25 * lowpass(noise, 500.0 + 4500.0 * swell) + 0.25 * std::sin(phase)) * std::exp(-5.0 * t);
                break;
            }
            case SoundId::CannonFired: {  // レーザーの「ピューン」: 急に下がる 2 本の音を少しずらして重ねる
                const double f = 220.0 + 1700.0 * std::exp(-14.0 * t);
                advance(phase, f);
                advance(phase2, f * 1.012);
                auto soft = [](double p) { return std::tanh(3.0 * std::sin(p)); };
                v = 0.45 * (soft(phase) + soft(phase2)) * std::exp(-9.0 * t);
                break;
            }
            case SoundId::Hit: {  // 命中の「ドッ」: 低い打撃音と、一瞬の破片のノイズ
                advance(phase, 55.0 + 140.0 * std::exp(-25.0 * t));
                v = std::sin(phase) * std::exp(-16.0 * t) + 0.8 * lowpass(noise, 3000.0) * std::exp(-45.0 * t);
                break;
            }
            case SoundId::Destroyed: {  // 爆発の「ドゴォン」: だんだんこもるノイズと、沈む重低音
                advance(phase, 38.0 + 90.0 * std::exp(-6.0 * t));
                const double rumble = lowpass(noise, 150.0 + 2500.0 * std::exp(-7.0 * t));
                v = std::tanh(2.2 * (1.8 * rumble + 0.7 * std::sin(phase))) * std::exp(-3.5 * t);
                break;
            }
        }
        double edge = 1.0;
        if (i < fade) edge = static_cast<double>(i) / fade;
        if (n - 1 - i < fade) edge = std::min(edge, static_cast<double>(n - 1 - i) / fade);
        v *= edge * 0.8;
        out[i] = static_cast<float>(std::max(-1.0, std::min(1.0, v)));
    }
    return out;
}

std::vector<float> synthesizeBeamLoop(int sampleRate) {
    if (sampleRate <= 0) return {};
    const size_t n = static_cast<size_t>(sampleRate / 2);
    const size_t fade = std::max<size_t>(1, static_cast<size_t>(0.005 * sampleRate));
    std::vector<float> out(n);
    uint32_t rng = 54321u;
    auto next = [&rng]() {
        rng = rng * 1664525u + 1013904223u;
        return static_cast<double>(rng >> 8) / 8388608.0 - 1.0;
    };
    // 電気のビリビリ: 約 8ms ごとに高さと強さが変わる矩形波に、火花のノイズを混ぜる
    const size_t grain = std::max<size_t>(1, static_cast<size_t>(0.008 * sampleRate));
    double phase = 0.0, freq = 900.0, level = 1.0, prev = 0.0;
    for (size_t i = 0; i < n; ++i) {
        if (i % grain == 0) {
            freq = 1100.0 + 600.0 * next();
            level = 0.35 + 0.65 * std::fabs(next());
        }
        const double t = static_cast<double>(i) / sampleRate;
        phase += 2.0 * kPi * freq / sampleRate;
        const double square = std::sin(phase) >= 0.0 ? 1.0 : -1.0;
        const double buzz = std::sin(2.0 * kPi * 120.0 * t) >= -0.2 ? 1.0 : 0.25;  // 電源のうなりの刻み
        const double noise = next();
        const double spark = std::fabs(noise) > 0.9 ? noise - prev : 0.15 * (noise - prev);  // 高い成分の火花
        prev = noise;
        double edge = 1.0;
        if (i < fade) edge = static_cast<double>(i) / fade;
        if (n - 1 - i < fade) edge = std::min(edge, static_cast<double>(n - 1 - i) / fade);
        const double v = edge * (0.3 * square * level * buzz + 0.25 * spark);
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
