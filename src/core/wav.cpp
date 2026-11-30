#include "core/wav.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace tdos {

namespace {

uint32_t rd16(const unsigned char* p) { return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8); }
uint32_t rd32(const unsigned char* p) { return rd16(p) | (rd16(p + 2) << 16); }

bool fail(std::string* error, const char* msg) {
    if (error) *error = msg;
    return false;
}

double peakOf(const WavData& w) {
    double peak = 0.0;
    for (float s : w.samples) peak = std::max(peak, static_cast<double>(std::fabs(s)));
    return peak;
}

}  // namespace

bool parseWav(const std::vector<unsigned char>& bytes, WavData& out, std::string* error) {
    const size_t size = bytes.size();
    const unsigned char* b = bytes.data();
    if (size < 12 || std::memcmp(b, "RIFF", 4) != 0) return fail(error, "RIFF 形式ではありません");
    if (std::memcmp(b + 8, "WAVE", 4) != 0) return fail(error, "WAVE 形式ではありません");

    bool haveFmt = false, haveData = false;
    uint32_t tag = 0, channels = 0, rate = 0, bits = 0;
    size_t dataPos = 0, dataLen = 0;

    size_t pos = 12;
    while (pos + 8 <= size && !(haveFmt && haveData)) {
        const unsigned char* id = b + pos;
        const size_t sz = rd32(b + pos + 4);
        const size_t body = pos + 8;
        if (body + sz > size) {
            if (std::memcmp(id, "data", 4) == 0) return fail(error, "データが途中で切れています");
            if (std::memcmp(id, "fmt ", 4) == 0) return fail(error, "fmt チャンクが途中で切れています");
            break;
        }
        if (std::memcmp(id, "fmt ", 4) == 0 && !haveFmt) {
            if (sz < 16) return fail(error, "fmt チャンクが短すぎます");
            tag = rd16(b + body);
            channels = rd16(b + body + 2);
            rate = rd32(b + body + 4);
            bits = rd16(b + body + 14);
            if (tag == 0xFFFE) {
                if (sz < 40) return fail(error, "fmt チャンクが短すぎます");
                tag = rd16(b + body + 24);  // SubFormat 先頭 2 バイト
            }
            haveFmt = true;
        } else if (std::memcmp(id, "data", 4) == 0 && !haveData) {
            dataPos = body;
            dataLen = sz;
            haveData = true;
        }
        pos = body + sz + (sz % 2);
    }
    if (!haveFmt) return fail(error, "fmt チャンクがありません");
    if (!haveData) return fail(error, "data チャンクがありません");
    if (channels < 1 || channels > 2) return fail(error, "チャンネル数は 1 か 2 のみ対応です");
    if (rate == 0) return fail(error, "サンプルレートが不正です");
    const bool isPcm = tag == 1 && (bits == 16 || bits == 24 || bits == 32);
    const bool isFloat = tag == 3 && bits == 32;
    if (!isPcm && !isFloat) return fail(error, "対応していない形式です");

    const size_t bytesPer = bits / 8;
    const size_t count = (dataLen / (bytesPer * channels)) * channels;
    std::vector<float> samples(count);
    const unsigned char* p = b + dataPos;
    for (size_t i = 0; i < count; ++i, p += bytesPer) {
        if (isFloat) {
            uint32_t u = rd32(p);
            float f;
            std::memcpy(&f, &u, 4);
            samples[i] = f;
        } else if (bits == 16) {
            samples[i] = static_cast<int16_t>(rd16(p)) / 32768.0f;
        } else if (bits == 24) {
            int32_t v = static_cast<int32_t>((rd16(p) | (static_cast<uint32_t>(p[2]) << 16)) << 8) >> 8;
            samples[i] = static_cast<float>(v / 8388608.0);
        } else {
            samples[i] = static_cast<float>(static_cast<int32_t>(rd32(p)) / 2147483648.0);
        }
    }
    out.sampleRate = static_cast<int>(rate);
    out.channels = static_cast<int>(channels);
    out.samples = std::move(samples);
    return true;
}

void trimSilence(WavData& w, double thresholdRelPeak) {
    if (w.channels < 1) return;
    const size_t ch = static_cast<size_t>(w.channels);
    const size_t frames = w.samples.size() / ch;
    const double peak = peakOf(w);
    if (frames == 0 || peak <= 0.0) return;
    const double thr = peak * thresholdRelPeak;
    auto silent = [&](size_t f) {
        for (size_t c = 0; c < ch; ++c)
            if (std::fabs(w.samples[f * ch + c]) >= thr) return false;
        return true;
    };
    size_t first = 0, last = frames;
    while (first < frames && silent(first)) ++first;
    if (first == frames) return;
    while (last > first && silent(last - 1)) --last;
    w.samples = std::vector<float>(w.samples.begin() + first * ch, w.samples.begin() + last * ch);
}

double peakGain(const WavData& w, double targetPeak) {
    const double peak = peakOf(w);
    return peak > 0.0 ? targetPeak / peak : 1.0;
}

void makeLoopable(WavData& w, double crossfadeSeconds) {
    if (w.channels < 1) return;
    const size_t ch = static_cast<size_t>(w.channels);
    const size_t total = w.samples.size() / ch;
    const double fr = std::round(crossfadeSeconds * w.sampleRate);
    if (fr < 1.0) return;
    const size_t frames = static_cast<size_t>(fr);
    if (total < frames * 2) return;
    const double halfPi = 1.57079632679489661923;
    const size_t tail = total - frames;
    for (size_t i = 0; i < frames; ++i) {
        const double p = halfPi * static_cast<double>(i) / static_cast<double>(frames);
        const double a = std::sin(p), c2 = std::cos(p);
        for (size_t c = 0; c < ch; ++c)
            w.samples[i * ch + c] = static_cast<float>(w.samples[i * ch + c] * a + w.samples[(tail + i) * ch + c] * c2);
    }
    w.samples.resize(tail * ch);
}

}  // namespace tdos
