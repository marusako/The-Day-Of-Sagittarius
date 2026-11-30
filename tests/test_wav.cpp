#include "core/wav.h"
#include "test_main.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace tdos;

namespace {

using Bytes = std::vector<unsigned char>;

const double kPi = 3.14159265358979323846;

void put16(Bytes& b, uint32_t v) {
    b.push_back(v & 0xFF);
    b.push_back((v >> 8) & 0xFF);
}
void put32(Bytes& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back((v >> (8 * i)) & 0xFF);
}
void putTag(Bytes& b, const char* t) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<unsigned char>(t[i]));
}

// チャンク 1 つ（奇数サイズなら詰め物 1 バイト付き）。sizeOverride >= 0 なら宣言サイズだけ書き換える。
Bytes chunk(const char* id, const Bytes& body, long sizeOverride = -1) {
    Bytes c;
    putTag(c, id);
    put32(c, sizeOverride >= 0 ? static_cast<uint32_t>(sizeOverride) : static_cast<uint32_t>(body.size()));
    c.insert(c.end(), body.begin(), body.end());
    if (body.size() % 2 == 1) c.push_back(0);
    return c;
}

Bytes fmtBody(int tag, int ch, int rate, int bits, bool extensible = false, int subTag = 0) {
    Bytes f;
    put16(f, extensible ? 0xFFFE : tag);
    put16(f, ch);
    put32(f, rate);
    put32(f, rate * ch * bits / 8);
    put16(f, ch * bits / 8);
    put16(f, bits);
    if (extensible) {
        put16(f, 22);
        put16(f, bits);
        put32(f, ch == 2 ? 3 : 4);
        // SubFormat GUID: 先頭 2 バイトが形式、残りは固定
        put16(f, subTag);
        const unsigned char rest[14] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};
        f.insert(f.end(), rest, rest + 14);
    }
    return f;
}

Bytes riff(const std::vector<Bytes>& chunks) {
    Bytes body;
    putTag(body, "WAVE");
    for (const auto& c : chunks) body.insert(body.end(), c.begin(), c.end());
    Bytes r;
    putTag(r, "RIFF");
    put32(r, static_cast<uint32_t>(body.size()));
    r.insert(r.end(), body.begin(), body.end());
    return r;
}

Bytes pcm16Data(const std::vector<int>& v) {
    Bytes d;
    for (int x : v) put16(d, static_cast<uint16_t>(static_cast<int16_t>(x)));
    return d;
}
Bytes pcm24Data(const std::vector<int>& v) {
    Bytes d;
    for (int x : v) {
        uint32_t u = static_cast<uint32_t>(x) & 0xFFFFFF;
        d.push_back(u & 0xFF);
        d.push_back((u >> 8) & 0xFF);
        d.push_back((u >> 16) & 0xFF);
    }
    return d;
}
Bytes pcm32Data(const std::vector<int32_t>& v) {
    Bytes d;
    for (int32_t x : v) put32(d, static_cast<uint32_t>(x));
    return d;
}
Bytes f32Data(const std::vector<float>& v) {
    Bytes d;
    for (float x : v) {
        uint32_t u;
        std::memcpy(&u, &x, 4);
        put32(d, u);
    }
    return d;
}

Bytes simple16(int ch, int rate, const std::vector<int>& v) {
    return riff({chunk("fmt ", fmtBody(1, ch, rate, 16)), chunk("data", pcm16Data(v))});
}

WavData mk(int rate, int ch, std::vector<float> s) {
    WavData w;
    w.sampleRate = rate;
    w.channels = ch;
    w.samples = std::move(s);
    return w;
}

bool near(double a, double b, double tol = 1e-3) { return std::fabs(a - b) <= tol; }

// 壊れた入力は false・out 不変・error 非空になること。
void expectRejected(const Bytes& b) {
    WavData out = mk(12345, 2, {0.25f, -0.5f, 0.75f});
    std::string err;
    CHECK(!parseWav(b, out, &err));
    CHECK(!err.empty());
    CHECK_EQ(out.sampleRate, 12345);
    CHECK_EQ(out.channels, 2);
    CHECK_EQ(out.samples.size(), static_cast<size_t>(3));
    if (out.samples.size() == 3) {
        CHECK(out.samples[0] == 0.25f);
        CHECK(out.samples[1] == -0.5f);
        CHECK(out.samples[2] == 0.75f);
    }
}

std::vector<float> sine(int n, double cycles) {
    std::vector<float> s(n);
    for (int i = 0; i < n; ++i) s[i] = static_cast<float>(0.8 * std::sin(2 * kPi * cycles * i / n));
    return s;
}

double maxStep(const std::vector<float>& s) {
    double m = 0;
    for (size_t i = 1; i < s.size(); ++i) m = std::max(m, static_cast<double>(std::fabs(s[i] - s[i - 1])));
    return m;
}

}  // namespace

// ---------------- parseWav ----------------

TEST(wav_parse_pcm16_mono) {
    WavData w;
    std::string err;
    CHECK(parseWav(simple16(1, 44100, {0, 32767, -32768, 16384}), w, &err));
    CHECK_EQ(w.sampleRate, 44100);
    CHECK_EQ(w.channels, 1);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    if (w.samples.size() == 4) {
        CHECK(near(w.samples[0], 0.0));
        CHECK(near(w.samples[1], 1.0));
        CHECK(near(w.samples[2], -1.0));
        CHECK(near(w.samples[3], 0.5));
    }
}

TEST(wav_parse_pcm16_stereo_interleaved) {
    WavData w;
    std::string err;
    CHECK(parseWav(simple16(2, 48000, {32767, -32768, 0, 16384}), w, &err));
    CHECK_EQ(w.sampleRate, 48000);
    CHECK_EQ(w.channels, 2);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    if (w.samples.size() == 4) {
        CHECK(near(w.samples[0], 1.0));
        CHECK(near(w.samples[1], -1.0));
        CHECK(near(w.samples[2], 0.0));
        CHECK(near(w.samples[3], 0.5));
    }
}

TEST(wav_parse_pcm24) {
    WavData w;
    std::string err;
    Bytes b = riff({chunk("fmt ", fmtBody(1, 1, 44100, 24)),
                    chunk("data", pcm24Data({0, 8388607, -8388608, 4194304, -4194304}))});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.channels, 1);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(5));
    if (w.samples.size() == 5) {
        CHECK(near(w.samples[0], 0.0));
        CHECK(near(w.samples[1], 1.0));
        CHECK(near(w.samples[2], -1.0));
        CHECK(near(w.samples[3], 0.5));
        CHECK(near(w.samples[4], -0.5));
    }
}

TEST(wav_parse_pcm32) {
    WavData w;
    std::string err;
    Bytes b = riff({chunk("fmt ", fmtBody(1, 2, 44100, 32)),
                    chunk("data", pcm32Data({0, 2147483647, INT32_MIN, 1073741824}))});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.channels, 2);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    if (w.samples.size() == 4) {
        CHECK(near(w.samples[0], 0.0));
        CHECK(near(w.samples[1], 1.0));
        CHECK(near(w.samples[2], -1.0));
        CHECK(near(w.samples[3], 0.5));
    }
}

TEST(wav_parse_float32) {
    WavData w;
    std::string err;
    Bytes b = riff({chunk("fmt ", fmtBody(3, 1, 22050, 32)), chunk("data", f32Data({0.0f, 0.25f, -0.75f, 1.0f}))});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.sampleRate, 22050);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    if (w.samples.size() == 4) {
        CHECK(near(w.samples[0], 0.0, 1e-6));
        CHECK(near(w.samples[1], 0.25, 1e-6));
        CHECK(near(w.samples[2], -0.75, 1e-6));
        CHECK(near(w.samples[3], 1.0, 1e-6));
    }
}

TEST(wav_parse_extensible_pcm16) {
    WavData w;
    std::string err;
    Bytes b = riff({chunk("fmt ", fmtBody(1, 2, 44100, 16, true, 1)), chunk("data", pcm16Data({32767, -32768, 0, 0}))});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.channels, 2);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    if (w.samples.size() == 4) {
        CHECK(near(w.samples[0], 1.0));
        CHECK(near(w.samples[1], -1.0));
    }
}

TEST(wav_parse_extensible_float32) {
    WavData w;
    std::string err;
    Bytes b = riff({chunk("fmt ", fmtBody(3, 1, 44100, 32, true, 3)), chunk("data", f32Data({0.5f, -0.5f}))});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.samples.size(), static_cast<size_t>(2));
    if (w.samples.size() == 2) {
        CHECK(near(w.samples[0], 0.5, 1e-6));
        CHECK(near(w.samples[1], -0.5, 1e-6));
    }
}

TEST(wav_parse_skips_other_chunks_with_odd_padding) {
    WavData w;
    std::string err;
    Bytes odd = {'a', 'b', 'c'};  // 奇数サイズ → 詰め物 1 バイトが入る
    Bytes b = riff({chunk("LIST", odd), chunk("fmt ", fmtBody(1, 1, 44100, 16)), chunk("junk", Bytes{1, 2, 3, 4, 5}),
                    chunk("data", pcm16Data({100, -100})), chunk("LIST", odd)});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.samples.size(), static_cast<size_t>(2));
    if (w.samples.size() == 2) {
        CHECK(near(w.samples[0], 100.0 / 32768.0, 1e-4));
        CHECK(near(w.samples[1], -100.0 / 32768.0, 1e-4));
    }
}

TEST(wav_parse_accepts_null_error_pointer) {
    // error に nullptr を渡しても成功・失敗ともに落ちない
    WavData w;
    CHECK(parseWav(simple16(1, 44100, {1, 2}), w, nullptr));
    WavData keep = mk(1, 1, {0.5f});
    CHECK(!parseWav(Bytes{'x', 'y'}, keep, nullptr));
}

TEST(wav_parse_drops_partial_frame) {
    WavData w;
    std::string err;
    // ステレオ 16bit: 1 フレーム 4 バイト。データ 10 バイト → 2 フレーム（8 バイト）、端数 2 バイトを捨てる
    Bytes d = pcm16Data({1000, 2000, 3000, 4000, 5000});
    Bytes b = riff({chunk("fmt ", fmtBody(1, 2, 44100, 16)), chunk("data", d)});
    CHECK(parseWav(b, w, &err));
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    // 24bit モノ: 1 フレーム 3 バイト。データ 7 バイト → 2 フレーム
    Bytes d24 = pcm24Data({1, 2});
    d24.push_back(0x7F);
    WavData w2;
    Bytes b2 = riff({chunk("fmt ", fmtBody(1, 1, 44100, 24)), chunk("data", d24)});
    CHECK(parseWav(b2, w2, &err));
    CHECK_EQ(w2.samples.size(), static_cast<size_t>(2));
}

TEST(wav_reject_not_riff) {
    Bytes b = simple16(1, 44100, {1, 2, 3, 4});
    b[0] = 'X';
    expectRejected(b);
    expectRejected(Bytes{});
    expectRejected(Bytes{'R', 'I', 'F', 'F'});
}

TEST(wav_reject_not_wave) {
    Bytes b = simple16(1, 44100, {1, 2, 3, 4});
    b[8] = 'A';
    expectRejected(b);
}

TEST(wav_reject_no_data_chunk) {
    expectRejected(riff({chunk("fmt ", fmtBody(1, 1, 44100, 16))}));
}

TEST(wav_reject_no_fmt_chunk) {
    expectRejected(riff({chunk("data", pcm16Data({1, 2, 3, 4}))}));
}

TEST(wav_reject_truncated_data) {
    // data の宣言サイズが実際のファイルより長い
    Bytes b = riff({chunk("fmt ", fmtBody(1, 1, 44100, 16)), chunk("data", pcm16Data({1, 2, 3, 4}), 1000)});
    expectRejected(b);
}

TEST(wav_reject_three_channels) {
    Bytes b = riff({chunk("fmt ", fmtBody(1, 3, 44100, 16)), chunk("data", pcm16Data({1, 2, 3, 4, 5, 6}))});
    expectRejected(b);
}

TEST(wav_reject_zero_channels) {
    Bytes b = riff({chunk("fmt ", fmtBody(1, 0, 44100, 16)), chunk("data", pcm16Data({1, 2, 3, 4}))});
    expectRejected(b);
}

TEST(wav_reject_unsupported_format_tag) {
    // format 2 (ADPCM) など
    Bytes b = riff({chunk("fmt ", fmtBody(2, 1, 44100, 4)), chunk("data", Bytes{1, 2, 3, 4})});
    expectRejected(b);
}

TEST(wav_reject_unsupported_bit_depth) {
    Bytes b = riff({chunk("fmt ", fmtBody(1, 1, 44100, 8)), chunk("data", Bytes{1, 2, 3, 4})});
    expectRejected(b);
    // float 64bit
    Bytes b2 = riff({chunk("fmt ", fmtBody(3, 1, 44100, 64)), chunk("data", Bytes(16, 0))});
    expectRejected(b2);
}

TEST(wav_reject_extensible_with_unsupported_subformat) {
    Bytes b = riff({chunk("fmt ", fmtBody(1, 1, 44100, 16, true, 2)), chunk("data", pcm16Data({1, 2}))});
    expectRejected(b);
}

// ---------------- trimSilence ----------------

TEST(wav_trim_cuts_leading_and_trailing_silence_mono) {
    WavData w = mk(44100, 1, {0, 0, 0.001f, 0.5f, -1.0f, 0.3f, 0.001f, 0, 0, 0});
    trimSilence(w, 0.01);  // 閾値 = 1.0 * 0.01
    CHECK_EQ(w.samples.size(), static_cast<size_t>(3));
    if (w.samples.size() == 3) {
        CHECK(near(w.samples[0], 0.5, 1e-6));
        CHECK(near(w.samples[1], -1.0, 1e-6));
        CHECK(near(w.samples[2], 0.3, 1e-6));
    }
    CHECK_EQ(w.sampleRate, 44100);
    CHECK_EQ(w.channels, 1);
}

TEST(wav_trim_keeps_inner_silence) {
    WavData w = mk(44100, 1, {0, 0.5f, 0, 0, 0, -1.0f, 0});
    trimSilence(w, 0.01);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(5));
}

TEST(wav_trim_all_silent_does_nothing) {
    WavData w = mk(44100, 1, {0, 0, 0, 0});
    trimSilence(w, 0.01);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    WavData e = mk(44100, 1, {});
    trimSilence(e, 0.01);
    CHECK_EQ(e.samples.size(), static_cast<size_t>(0));
}

TEST(wav_trim_no_silence_unchanged) {
    WavData w = mk(44100, 1, {0.5f, -0.5f, 1.0f});
    trimSilence(w, 0.01);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(3));
}

TEST(wav_trim_stereo_keeps_frames_aligned) {
    // フレーム: (0,0) (0,0.002) (0.5,0) (0,-1.0) (0.003,0) (0,0)
    // 閾値 0.01。全チャンネルが閾値未満のフレームだけが無音。
    WavData w = mk(44100, 2, {0, 0, 0, 0.002f, 0.5f, 0, 0, -1.0f, 0.003f, 0, 0, 0});
    trimSilence(w, 0.01);
    CHECK_EQ(w.channels, 2);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(4));
    if (w.samples.size() == 4) {
        CHECK(near(w.samples[0], 0.5, 1e-6));
        CHECK(near(w.samples[1], 0.0, 1e-6));
        CHECK(near(w.samples[2], 0.0, 1e-6));
        CHECK(near(w.samples[3], -1.0, 1e-6));
    }
}

TEST(wav_trim_stereo_one_loud_channel_keeps_frame) {
    // 先頭フレームは右だけ大きい → 無音ではない
    WavData w = mk(44100, 2, {0, 0.9f, 0, 0, 0, 0});
    trimSilence(w, 0.01);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(2));
    if (w.samples.size() == 2) CHECK(near(w.samples[1], 0.9, 1e-6));
}

// ---------------- peakGain ----------------

TEST(wav_peak_gain_normal) {
    WavData w = mk(44100, 1, {0.1f, -0.25f, 0.2f});
    CHECK(near(peakGain(w, 0.5), 2.0, 1e-6));
    CHECK(near(peakGain(w, 0.25), 1.0, 1e-6));
    WavData s = mk(44100, 2, {0.1f, -0.5f, 0.2f, 0.4f});
    CHECK(near(peakGain(s, 1.0), 2.0, 1e-6));
}

TEST(wav_peak_gain_silent_or_empty_is_one) {
    CHECK(near(peakGain(mk(44100, 1, {0, 0, 0}), 0.7), 1.0, 1e-12));
    CHECK(near(peakGain(mk(44100, 1, {}), 0.7), 1.0, 1e-12));
}

// ---------------- makeLoopable ----------------

TEST(wav_loop_too_short_does_nothing) {
    // frames = round(0.01 * 1000) = 10。長さ 19 < 20 なら何もしない
    std::vector<float> s = sine(19, 2);
    WavData w = mk(1000, 1, s);
    makeLoopable(w, 0.01);
    CHECK(w.samples == s);
}

TEST(wav_loop_exactly_twice_shrinks_by_frames) {
    std::vector<float> s = sine(20, 2);
    WavData w = mk(1000, 1, s);
    makeLoopable(w, 0.01);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(10));
}

TEST(wav_loop_zero_frames_does_nothing) {
    std::vector<float> s = sine(100, 3);
    WavData w = mk(1000, 1, s);
    makeLoopable(w, 0.0);
    CHECK(w.samples == s);
}

TEST(wav_loop_length_reduced_by_frames_mono_and_stereo) {
    WavData m = mk(1000, 1, sine(500, 5));
    makeLoopable(m, 0.1);  // frames = 100
    CHECK_EQ(m.samples.size(), static_cast<size_t>(400));
    CHECK_EQ(m.channels, 1);
    CHECK_EQ(m.sampleRate, 1000);

    std::vector<float> st(2 * 500);
    for (int i = 0; i < 500; ++i) {
        st[2 * i] = static_cast<float>(0.8 * std::sin(2 * kPi * 5 * i / 500));
        st[2 * i + 1] = static_cast<float>(0.8 * std::cos(2 * kPi * 3 * i / 500));
    }
    WavData s = mk(1000, 2, st);
    makeLoopable(s, 0.1);
    CHECK_EQ(s.samples.size(), static_cast<size_t>(2 * 400));
    CHECK_EQ(s.channels, 2);
}

TEST(wav_loop_seam_is_smooth_for_synthetic_music) {
    // 周期がずれて元の曲の端が繋がらない合成曲（2 つの正弦波の和、端の位相が不連続）
    const int n = 4000;
    std::vector<float> s(n);
    for (int i = 0; i < n; ++i)
        s[i] = static_cast<float>(0.4 * std::sin(2 * kPi * 3.3 * i / n + 1.0) + 0.4 * std::sin(2 * kPi * 11.7 * i / n));
    // 元のままループすると継ぎ目に大きな段差があることを前提確認
    CHECK(std::fabs(s[n - 1] - s[0]) > 2 * maxStep(s));

    WavData w = mk(1000, 1, s);
    const double origMax = maxStep(s);
    makeLoopable(w, 0.5);  // frames = 500
    CHECK_EQ(w.samples.size(), static_cast<size_t>(n - 500));
    if (!w.samples.empty()) {
        double seam = std::fabs(w.samples.back() - w.samples.front());
        CHECK(seam <= 2 * origMax);
    }
}

TEST(wav_loop_seam_is_smooth_stereo_each_channel) {
    const int n = 3000;
    std::vector<float> s(2 * n);
    for (int i = 0; i < n; ++i) {
        s[2 * i] = static_cast<float>(0.7 * std::sin(2 * kPi * 4.4 * i / n + 0.5));
        s[2 * i + 1] = static_cast<float>(0.7 * std::sin(2 * kPi * 7.9 * i / n));
    }
    double origMax = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = 1; i < n; ++i)
            origMax = std::max(origMax, static_cast<double>(std::fabs(s[2 * i + c] - s[2 * (i - 1) + c])));
    WavData w = mk(1000, 2, s);
    makeLoopable(w, 0.4);  // frames = 400
    CHECK_EQ(w.samples.size(), static_cast<size_t>(2 * (n - 400)));
    const size_t m = w.samples.size();
    if (m >= 2) {
        CHECK(std::fabs(w.samples[m - 2] - w.samples[0]) <= 2 * origMax);
        CHECK(std::fabs(w.samples[m - 1] - w.samples[1]) <= 2 * origMax);
    }
}

TEST(wav_loop_equal_power_crossfade_values) {
    // 長さ 20、frames = 10。先頭 H = s[0..9]、末尾 T = s[10..19]。
    // 位相は 0→π/2 に線形。端点の扱い（i/frames か i/(frames-1)）はプランに無いので、
    // 先頭は H そのもの寄り、末尾付近は T 寄りという形だけを確かめる。
    const int frames = 10;
    std::vector<float> s(20);
    for (int i = 0; i < 20; ++i) s[i] = static_cast<float>(0.1 * (i + 1));
    WavData w = mk(1000, 1, s);
    makeLoopable(w, 0.01);
    CHECK_EQ(w.samples.size(), static_cast<size_t>(10));
    if (w.samples.size() != 10) return;
    // 各 i について、結果は H[i]*sin(p) + T[i]*cos(p) となる p in [0, π/2] が存在する
    // （等パワー式の形）。さらに p は i とともに単調増加（線形）する。
    std::vector<double> phase(frames);
    for (int i = 0; i < frames; ++i) {
        double h = s[i], t = s[frames + i], r = w.samples[i];
        // r = A sin(p + d) 形で p を解く: r = h sin p + t cos p, p in [0, π/2]
        double best = 0, bestErr = 1e9;
        for (int k = 0; k <= 100000; ++k) {
            double p = (kPi / 2) * k / 100000.0;
            double e = std::fabs(h * std::sin(p) + t * std::cos(p) - r);
            if (e < bestErr) { bestErr = e; best = p; }
        }
        CHECK(bestErr < 1e-4);
        phase[i] = best;
    }
    // 線形: 隣り合う位相差が一定、全体で 0 付近から π/2 付近まで
    const double step = phase[1] - phase[0];
    CHECK(step > 0);
    for (int i = 2; i < frames; ++i) CHECK(near(phase[i] - phase[i - 1], step, 2e-3));
    CHECK(phase[0] < 0.2);
    CHECK(phase[frames - 1] > kPi / 2 - 0.2);
    // 端点の規約は 2 通り（i/frames か i/(frames-1)）のみ許す
    const bool conv1 = near(step, (kPi / 2) / frames, 2e-3);
    const bool conv2 = near(step, (kPi / 2) / (frames - 1), 2e-3);
    CHECK(conv1 || conv2);
}

TEST(wav_loop_keeps_body_after_crossfade_region) {
    // H より後ろ（中間部）は変更されない
    std::vector<float> s(30);
    for (int i = 0; i < 30; ++i) s[i] = static_cast<float>(0.03 * (i + 1));
    WavData w = mk(1000, 1, s);
    makeLoopable(w, 0.01);  // frames = 10、結果は 20 サンプル
    CHECK_EQ(w.samples.size(), static_cast<size_t>(20));
    if (w.samples.size() == 20)
        for (int i = 10; i < 20; ++i) CHECK(near(w.samples[i], s[i], 1e-6));
}
