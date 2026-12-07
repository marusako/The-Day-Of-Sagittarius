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
        case BattleEventType::Hit: return SoundId::None;
        case BattleEventType::Destroyed: return e.squad ? SoundId::Destroyed : SoundId::FleetDestroyed;
        case BattleEventType::BeamLost: return SoundId::None;
        case BattleEventType::MissileIntercepted: return SoundId::Destroyed;  // 迎撃されたミサイルの音は分隊の撃破と同じ（段階 139c）
    }
    return SoundId::None;
}

int soundPriority(SoundId s) {
    switch (s) {
        case SoundId::None: return 0;
        case SoundId::MissileFired: return 1;
        case SoundId::CannonFired: return 2;
        case SoundId::Destroyed: return 3;
        case SoundId::FleetDestroyed: return 4;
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
    SoundTune t;
    // 開発画面で調整した値
    if (s == SoundId::MissileFired || s == SoundId::Destroyed) t.volume = 50;  // 分隊撃破の振幅は 50（段階 126）
    if (s == SoundId::CannonFired) {
        t.wavelength = 90;
        t.volume = 60;
    }
    return t;
}

WavData synthSound(SoundId s) {
    if (s == SoundId::None) return WavData{};
    const double pi = 3.14159265358979323846;
    WavData w;
    w.sampleRate = 44100;
    w.channels = 1;
    const double rate = w.sampleRate;
    std::uint32_t seed = 1;  // 固定の種の雑音（毎回同じ音になる）
    auto noise = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) / 8388608.0 - 1.0;
    };
    // 1 次の低域通過（耳に痛い高い成分を丸める）
    auto lowpass = [rate, pi](std::vector<float>& v, double hz) {
        const double a = 1.0 - std::exp(-2.0 * pi * hz / rate);
        double y = 0.0;
        for (float& x : v) {
            y += a * (x - y);
            x = static_cast<float>(y);
        }
    };
    auto normalize = [](std::vector<float>& v, double peak) {
        float m = 0.0f;
        for (float x : v) m = std::max(m, std::fabs(x));
        if (m > 0.0f)
            for (float& x : v) x = static_cast<float>(x * peak / m);
    };
    // 高さが from から to へ下がりながら消えていく正弦波に、雑音を混ぜる
    auto thud = [&](double from, double to, double glide, double seconds, double decay, double noiseMix, double cut) {
        const size_t n = static_cast<size_t>(rate * seconds);
        std::vector<float> hiss(n);
        for (float& x : hiss) x = static_cast<float>(noise());
        lowpass(hiss, cut);
        lowpass(hiss, cut);
        normalize(hiss, 1.0);
        w.samples.resize(n);
        double phase = 0.0;
        for (size_t i = 0; i < n; ++i) {
            const double t = i / rate;
            phase += (to + (from - to) * std::exp(-t / glide)) / rate;
            const double v = std::sin(2.0 * pi * phase) * std::exp(-t / decay) +
                             noiseMix * hiss[i] * std::exp(-t / (decay * 0.7));
            // 始めと終わりはなめらかにする
            w.samples[i] = static_cast<float>(v * std::min(1.0, std::min(i, n - 1 - i) / 200.0));
        }
    };
    if (s == SoundId::CannonFired) {  // 「ジー」。120Hz の周期がちょうど収まる長さで、繰り返しても切れ目が目立たない
        w.samples.resize(static_cast<size_t>(rate * 1.5));
        for (size_t i = 0; i < w.samples.size(); ++i) {
            const double p = std::fmod(120.0 * i / rate, 1.0);
            w.samples[i] = static_cast<float>((2.0 * p - 1.0) * 0.8 + noise() * (p < 0.3 ? 1.0 : 0.4));
        }
        lowpass(w.samples, 5000.0);
        normalize(w.samples, 0.4);
    } else if (s == SoundId::MissileFired) {  // コルク栓を抜くような、響かない低い「ポン」
        w.samples.resize(static_cast<size_t>(rate * 0.14));
        const size_t n = w.samples.size();
        double phase = 0.0, click = 0.0;
        for (size_t i = 0; i < n; ++i) {
            const double t = i / rate;
            phase += 280.0 * (1.0 + 0.35 * std::exp(-t / 0.006)) / rate;
            click += 0.45 * (noise() - click);  // 抜けた瞬間の短い破裂
            const double v = std::sin(2.0 * pi * phase) * std::exp(-t / 0.022) + click * std::exp(-t / 0.0025);
            w.samples[i] = static_cast<float>(v * std::min(1.0, std::min(i / 20.0, (n - 1 - i) / 200.0)));
        }
        normalize(w.samples, 1.0);
        // 短い音は小さく聞こえるので、山をつぶし気味にして音量感を上げる
        for (float& x : w.samples) x = static_cast<float>(0.95 * std::tanh(2.5 * x) / std::tanh(2.5));
    } else if (s == SoundId::FleetDestroyed) {  // 重い「ボン」
        thud(130.0, 40.0, 0.06, 1.0, 0.28, 1.0, 500.0);
        normalize(w.samples, 0.8);
    } else {  // 短い「ボン」
        thud(180.0, 55.0, 0.06, 0.5, 0.12, 0.6, 900.0);
        normalize(w.samples, 0.8);
    }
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
