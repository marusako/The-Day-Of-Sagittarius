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

// 2 次のバターワースフィルター（RBJ の式）を 1 チャンネルにかける。
void filterChannel(std::vector<float>& s, size_t channels, size_t c, double cutoffHz, int sampleRate, bool highPass) {
    const double w = 2.0 * 3.14159265358979323846 * std::min(cutoffHz, sampleRate * 0.45) / sampleRate;
    const double alpha = std::sin(w) / std::sqrt(2.0);
    const double cw = std::cos(w);
    const double a0 = 1.0 + alpha;
    const double b1 = (highPass ? -(1.0 + cw) : 1.0 - cw) / a0;
    const double b0 = std::fabs(b1) / 2.0;
    const double a1 = -2.0 * cw / a0;
    const double a2 = (1.0 - alpha) / a0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    for (size_t i = c; i < s.size(); i += channels) {
        const double x = s[i];
        const double y = b0 * x + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        s[i] = static_cast<float>(y);
    }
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

bool operator==(const SoundTune& a, const SoundTune& b) {
    return a.wavelength == b.wavelength && a.volume == b.volume && a.start == b.start && a.end == b.end &&
           a.lowCut == b.lowCut && a.highCut == b.highCut && a.wobbleRate == b.wobbleRate &&
           a.wobbleDepth == b.wobbleDepth;
}

SoundTune clampSoundTune(const SoundTune& t) {
    auto c = [](int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); };
    const int start = c(t.start, 0, 99);
    return SoundTune{c(t.wavelength, 50, 200), c(t.volume, 0, 200),       start,
                     c(t.end, start + 1, 100), c(t.lowCut, 0, 2000),      c(t.highCut, 200, 20000),
                     c(t.wobbleRate, 0, 30),   c(t.wobbleDepth, 0, 100)};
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
    const size_t first = frames * static_cast<size_t>(t.start) / 100;
    const size_t last = frames * static_cast<size_t>(t.end) / 100;  // この手前まで
    const double step = 100.0 / t.wavelength;  // 読み出しの速さ（遅いほど波長が延びる）
    const size_t n = static_cast<size_t>((last - first) / step);
    WavData out;
    out.sampleRate = source.sampleRate;
    out.channels = source.channels;
    out.samples.resize(n * channels);
    for (size_t i = 0; i < n; ++i) {
        const double pos = first + i * step;
        const size_t k = std::min(static_cast<size_t>(pos), last - 1);
        const size_t k2 = std::min(k + 1, last - 1);
        for (size_t c = 0; c < channels; ++c) {
            const double now = source.samples[k * channels + c];
            out.samples[i * channels + c] =
                static_cast<float>(now + (source.samples[k2 * channels + c] - now) * (pos - k));
        }
    }
    for (size_t c = 0; c < channels; ++c) {
        if (t.lowCut > 0) filterChannel(out.samples, channels, c, t.lowCut, out.sampleRate, true);
        if (t.highCut < 20000) filterChannel(out.samples, channels, c, t.highCut, out.sampleRate, false);
    }
    const size_t fade = std::max<size_t>(1, std::min<size_t>(n / 4, static_cast<size_t>(source.sampleRate / 100)));
    const bool wobble = t.wobbleRate > 0 && t.wobbleDepth > 0;
    for (size_t i = 0; i < n; ++i) {
        double gain = t.volume / 100.0;
        // 途中で切った側は、切り口で鳴らないようになめらかにする
        if (t.start > 0 && i < fade) gain *= static_cast<double>(i) / fade;
        if (t.end < 100 && n - 1 - i < fade) gain *= static_cast<double>(n - 1 - i) / fade;
        if (wobble) {
            const double phase = 2.0 * 3.14159265358979323846 * t.wobbleRate * i / out.sampleRate;
            gain *= 1.0 - t.wobbleDepth / 100.0 * (0.5 - 0.5 * std::cos(phase));
        }
        for (size_t c = 0; c < channels; ++c) {
            float& v = out.samples[i * channels + c];
            v = static_cast<float>(std::max(-1.0, std::min(1.0, v * gain)));
        }
    }
    return out;
}

std::vector<WavePeak> waveformPeaks(const WavData& w, int columns, size_t totalFrames) {
    std::vector<WavePeak> out(static_cast<size_t>(std::max(0, columns)), WavePeak{0.0f, 0.0f});
    const size_t channels = static_cast<size_t>(std::max(1, w.channels));
    const size_t frames = w.samples.size() / channels;
    for (size_t x = 0; x < out.size(); ++x) {
        const size_t from = x * totalFrames / out.size();
        const size_t to = std::min(frames, std::max(from + 1, (x + 1) * totalFrames / out.size()));
        for (size_t i = from * channels; from < to && i < to * channels; ++i) {
            if (i == from * channels) out[x] = WavePeak{w.samples[i], w.samples[i]};
            out[x].lo = std::min(out[x].lo, w.samples[i]);
            out[x].hi = std::max(out[x].hi, w.samples[i]);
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
