#include "filter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tdos {
namespace win {

namespace {

double hash01(int x, int y) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393u + static_cast<unsigned int>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFFu) / 16777216.0;
}

int clamp255(double v) { return v < 0 ? 0 : (v > 255 ? 255 : static_cast<int>(v + 0.5)); }

inline int ch(unsigned int v, int c) { return static_cast<int>((v >> (16 - 8 * c)) & 255u); }

inline unsigned int pack(int r, int g, int b) {
    return (static_cast<unsigned int>(r) << 16) | (static_cast<unsigned int>(g) << 8) | static_cast<unsigned int>(b);
}

// 強さ（0..100）を 0..1 にする。
double amount(int v) { return std::max(0, std::min(100, v)) / 100.0; }

// 色の段差の幅。強いほど荒い。
int quantStep(double a) { return std::max(2, static_cast<int>(256.0 / (8 + (1 - a) * 56) + 0.5)); }

// 汚れ（茶色のシミ 5 つとほこり）。blend(x, y, r, g, b, alpha) をシミ・ほこりの 1 画素ごとに呼ぶ。
// 乱数は固定シードで、毎回同じ位置になる。範囲外の座標も渡すので、blend 側で弾く。
template <typename Blend>
void generateDirt(int W, int H, double a, Blend blend) {
    unsigned int seed = 9u;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) / 16777216.0;
    };
    for (int k = 0; k < 5; ++k) {
        const double cx = rnd() * W, cy = rnd() * H, rad = 50 + rnd() * 100;
        for (int y = static_cast<int>(cy - rad); y <= static_cast<int>(cy + rad); ++y)
            for (int x = static_cast<int>(cx - rad); x <= static_cast<int>(cx + rad); ++x) {
                const double d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
                if (d < rad) blend(x, y, 120, 90, 50, 0.18 * a * (1 - d / rad));
            }
    }
    const int dust = static_cast<int>(120 * a + 0.5);
    for (int k = 0; k < dust; ++k) {
        const bool light = rnd() < 0.6;
        const int x0 = static_cast<int>(rnd() * W), y0 = static_cast<int>(rnd() * H);
        const double s = 1 + rnd() * 2;
        const int sw = std::max(1, static_cast<int>(s)), shh = std::max(1, static_cast<int>(s * (0.5 + rnd())));
        for (int y = 0; y < shh; ++y)
            for (int x = 0; x < sw; ++x) {
                if (light) blend(x0 + x, y0 + y, 235, 235, 225, 0.6);
                else blend(x0 + x, y0 + y, 5, 5, 5, 0.6);
            }
    }
}

// 走査線（3 行に 1 行）と四隅の暗がりを合わせた「暗くする割合」（0..1）。
double darkAt(int x, int y, int W, int H, double scan, double vig) {
    double dark = 0;
    if (y % 3 == 0) dark = 0.10 * scan;
    const double d = std::sqrt((x - W / 2.0) * (x - W / 2.0) + (y - H / 2.0) * (y - H / 2.0));
    const double t = std::max(0.0, std::min(1.0, (d - 0.38 * H) / (0.52 * H)));
    return 1 - (1 - dark) * (1 - 0.6 * vig * t);
}

// ---- 戦闘画面用の使い回し層 ----

struct BattleCache {
    int w = 0, h = 0;
    int grain = -1, dirt = -1, scan = -1, vignette = -1;
    bool layerOn = false;                // 掛ける量・足す量の層を使うか
    bool quantOn = false;                // 色の段差をかけるか
    std::vector<uint16_t> mul;           // 画素ごとの掛ける量（256 が 1.0 倍）
    std::vector<int16_t> add;            // 画素ごとの足す量（R, G, B の順、8 分の 1 単位）
    unsigned char quant[256] = {};       // 色の段差の変換表
    std::vector<unsigned int> rowBuf;    // 1 行ぶんの作業用
};

// 各項目に全体（master）を掛けた実効の強さの組。
FilterSet effectiveSet(const FilterSet& s) {
    FilterSet e = s;
    e.blur = effectiveFilterStrength(s.blur, s.master);
    e.shift = effectiveFilterStrength(s.shift, s.master);
    e.block = effectiveFilterStrength(s.block, s.master);
    e.grain = effectiveFilterStrength(s.grain, s.master);
    e.dirt = effectiveFilterStrength(s.dirt, s.master);
    e.scan = effectiveFilterStrength(s.scan, s.master);
    e.vignette = effectiveFilterStrength(s.vignette, s.master);
    e.highlight = effectiveFilterStrength(s.highlight, s.master);
    return e;
}

void buildLayers(BattleCache& c, int W, int H, const FilterSet& f) {
    const size_t n = static_cast<size_t>(W) * H;
    const double ag = amount(f.grain), ad = amount(f.dirt), as = amount(f.scan), av = amount(f.vignette);
    c.quantOn = f.grain > 0;
    c.layerOn = f.grain > 0 || f.dirt > 0 || f.scan > 0 || f.vignette > 0;
    c.mul.assign(n, 256);
    c.add.assign(n * 3, 0);
    if (c.quantOn) {
        const int q = quantStep(ag);
        for (int v = 0; v < 256; ++v) c.quant[v] = static_cast<unsigned char>(std::min(255, (2 * v + q) / (2 * q) * q));
    }
    if (!c.layerOn) return;

    std::vector<float> m(n, 1.0f), a(n * 3, 0.0f);
    if (f.grain > 0) {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const size_t i = static_cast<size_t>(y) * W + x;
                const float nz = static_cast<float>((hash01(x, y) - 0.5) * 30 * ag);
                a[i * 3] = nz;
                a[i * 3 + 1] = nz;
                a[i * 3 + 2] = nz * 0.9f;
            }
    }
    if (f.dirt > 0) {
        generateDirt(W, H, ad, [&](int x, int y, int r, int g, int b, double al) {
            if (x < 0 || y < 0 || x >= W || y >= H) return;
            const size_t i = static_cast<size_t>(y) * W + x;
            const float k = static_cast<float>(1 - al);
            m[i] *= k;
            a[i * 3] = a[i * 3] * k + static_cast<float>(r * al);
            a[i * 3 + 1] = a[i * 3 + 1] * k + static_cast<float>(g * al);
            a[i * 3 + 2] = a[i * 3 + 2] * k + static_cast<float>(b * al);
        });
    }
    if (f.scan > 0 || f.vignette > 0) {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double dark = darkAt(x, y, W, H, as, av);
                if (dark <= 0) continue;
                const size_t i = static_cast<size_t>(y) * W + x;
                const float k = static_cast<float>(1 - dark);
                m[i] *= k;
                a[i * 3] *= k;
                a[i * 3 + 1] *= k;
                a[i * 3 + 2] *= k;
            }
    }
    for (size_t i = 0; i < n; ++i) {
        c.mul[i] = static_cast<uint16_t>(std::max(0, std::min(256, static_cast<int>(std::lround(m[i] * 256.0f)))));
        for (int k = 0; k < 3; ++k)
            c.add[i * 3 + k] = static_cast<int16_t>(std::max(-8000, std::min(8000, static_cast<int>(std::lround(a[i * 3 + k] * 8.0f)))));
    }
}

}  // namespace

HBITMAP createDibSection32(HDC ref, int w, int h, void** bits) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(ref, &bi, DIB_RGB_COLORS, bits, nullptr, 0);
    if (bmp && !*bits) {
        DeleteObject(bmp);
        return nullptr;
    }
    return bmp;
}

void applyTitleFilter(unsigned int* px, int W, int H, const FilterSet& set) {
    if (!set.enabled) return;
    const FilterSet f = effectiveSet(set);
    const size_t n = static_cast<size_t>(W) * H;
    std::vector<unsigned int> tmp;
    // 横方向のぼかし
    if (f.blur > 0) {
        tmp.assign(px, px + n);
        const double wx = 0.35 * amount(f.blur);
        for (int y = 1; y < H - 1; ++y)
            for (int x = 1; x < W - 1; ++x) {
                const size_t i = static_cast<size_t>(y) * W + x;
                int c[3];
                for (int k = 0; k < 3; ++k) c[k] = clamp255(ch(tmp[i], k) * (1 - 2 * wx) + (ch(tmp[i - 1], k) + ch(tmp[i + 1], k)) * wx);
                px[i] = pack(c[0], c[1], c[2]);
            }
    }
    // 赤を右へ、青を左へずらす
    if (f.shift > 0) {
        tmp.assign(px, px + n);
        const int sh = static_cast<int>(1 + amount(f.shift) * 1.5 + 0.5);
        for (int y = 0; y < H; ++y)
            for (int x = sh; x < W - sh; ++x) {
                const size_t i = static_cast<size_t>(y) * W + x;
                px[i] = pack(ch(tmp[i - sh], 0), ch(tmp[i], 1), ch(tmp[i + sh], 2));
            }
    }
    // 8×8 のブロック状の劣化
    if (f.block > 0) {
        const double bk = 0.18 * amount(f.block);
        for (int by = 0; by + 8 <= H; by += 8)
            for (int bx = 0; bx + 8 <= W; bx += 8) {
                double s[3] = {0, 0, 0};
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        for (int k = 0; k < 3; ++k) s[k] += ch(px[static_cast<size_t>(by + y) * W + bx + x], k);
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x) {
                        unsigned int& v = px[static_cast<size_t>(by + y) * W + bx + x];
                        int c[3];
                        for (int k = 0; k < 3; ++k) c[k] = clamp255(ch(v, k) * (1 - bk) + s[k] / 64.0 * bk);
                        v = pack(c[0], c[1], c[2]);
                    }
            }
    }
    // ざらつきと色の段差
    if (f.grain > 0) {
        const double a = amount(f.grain);
        const int q = quantStep(a);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                unsigned int& v = px[static_cast<size_t>(y) * W + x];
                const double nz = (hash01(x, y) - 0.5) * 30 * a;
                int c[3] = {clamp255(ch(v, 0) + nz), clamp255(ch(v, 1) + nz), clamp255(ch(v, 2) + nz * 0.9)};
                for (int k = 0; k < 3; ++k) c[k] = clamp255(static_cast<int>(c[k] / static_cast<double>(q) + 0.5) * q);
                v = pack(c[0], c[1], c[2]);
            }
    }
    // 汚れ: 茶色のシミとほこり
    if (f.dirt > 0) {
        generateDirt(W, H, amount(f.dirt), [&](int x, int y, int r, int g, int b, double al) {
            if (x < 0 || y < 0 || x >= W || y >= H) return;
            unsigned int& v = px[static_cast<size_t>(y) * W + x];
            v = pack(clamp255(ch(v, 0) * (1 - al) + r * al), clamp255(ch(v, 1) * (1 - al) + g * al),
                     clamp255(ch(v, 2) * (1 - al) + b * al));
        });
    }
    // 走査線と四隅の暗がり
    if (f.scan > 0 || f.vignette > 0) {
        const double as = amount(f.scan), av = amount(f.vignette);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double dark = darkAt(x, y, W, H, as, av);
                if (dark <= 0) continue;
                unsigned int& v = px[static_cast<size_t>(y) * W + x];
                v = pack(clamp255(ch(v, 0) * (1 - dark)), clamp255(ch(v, 1) * (1 - dark)), clamp255(ch(v, 2) * (1 - dark)));
            }
    }
}

void applyBattleFilter(unsigned int* px, int W, int H, const FilterSet& set) {
    if (!px || W <= 0 || H <= 0 || !set.enabled) return;
    const FilterSet f = effectiveSet(set);
    static BattleCache c;
    if (c.w != W || c.h != H || c.grain != f.grain || c.dirt != f.dirt || c.scan != f.scan ||
        c.vignette != f.vignette) {
        buildLayers(c, W, H, f);
        c.w = W;
        c.h = H;
        c.grain = f.grain;
        c.dirt = f.dirt;
        c.scan = f.scan;
        c.vignette = f.vignette;
    }
    c.rowBuf.resize(static_cast<size_t>(W));
    unsigned int* blr = c.rowBuf.data();

    const int wq = f.blur > 0 ? static_cast<int>(0.35 * amount(f.blur) * 256 + 0.5) : 0;  // 隣の画素 1 つの重み（256 が 1.0）
    const int sh = f.shift > 0 ? static_cast<int>(1 + amount(f.shift) * 1.5 + 0.5) : 0;
    const int bq = f.block > 0 ? static_cast<int>(0.18 * amount(f.block) * 256 + 0.5) : 0;

    // 8 行ずつ、ぼかし → 色ずれ → ブロック劣化 → 層の適用 → 色の段差 を続けて行う（キャッシュに収まる）。
    for (int by = 0; by < H; by += 8) {
        const int rows = std::min(8, H - by);
        for (int r = 0; r < rows; ++r) {
            unsigned int* row = px + static_cast<size_t>(by + r) * W;
            if (wq > 0 && W >= 3) {
                blr[0] = row[0];
                blr[W - 1] = row[W - 1];
                for (int x = 1; x < W - 1; ++x) {
                    const unsigned int l = row[x - 1], m = row[x], rr = row[x + 1];
                    int o[3];
                    for (int k = 0; k < 3; ++k) o[k] = (ch(m, k) * (256 - 2 * wq) + (ch(l, k) + ch(rr, k)) * wq + 128) >> 8;
                    blr[x] = pack(o[0], o[1], o[2]);
                }
            } else if (sh > 0) {
                std::memcpy(blr, row, sizeof(unsigned int) * static_cast<size_t>(W));
            }
            if (sh > 0) {
                const bool blurred = wq > 0 && W >= 3;
                if (blurred) std::memcpy(row, blr, sizeof(unsigned int) * static_cast<size_t>(W));
                for (int x = sh; x < W - sh; ++x) row[x] = pack(ch(blr[x - sh], 0), ch(blr[x], 1), ch(blr[x + sh], 2));
            } else if (wq > 0 && W >= 3) {
                std::memcpy(row, blr, sizeof(unsigned int) * static_cast<size_t>(W));
            }
        }
        // ブロック劣化（8×8 の平均へ寄せる。端の足りないブロックは何もしない）
        if (bq > 0 && rows == 8) {
            for (int bx = 0; bx + 8 <= W; bx += 8) {
                int s[3] = {0, 0, 0};
                for (int r = 0; r < 8; ++r) {
                    const unsigned int* p = px + static_cast<size_t>(by + r) * W + bx;
                    for (int x = 0; x < 8; ++x)
                        for (int k = 0; k < 3; ++k) s[k] += ch(p[x], k);
                }
                const int avg[3] = {(s[0] + 32) >> 6, (s[1] + 32) >> 6, (s[2] + 32) >> 6};
                for (int r = 0; r < 8; ++r) {
                    unsigned int* p = px + static_cast<size_t>(by + r) * W + bx;
                    for (int x = 0; x < 8; ++x) {
                        int o[3];
                        for (int k = 0; k < 3; ++k) o[k] = (ch(p[x], k) * (256 - bq) + avg[k] * bq + 128) >> 8;
                        p[x] = pack(o[0], o[1], o[2]);
                    }
                }
            }
        }
        // 使い回し層の適用と色の段差
        if (c.layerOn) {
            for (int r = 0; r < rows; ++r) {
                const size_t base = static_cast<size_t>(by + r) * W;
                unsigned int* row = px + base;
                const uint16_t* mu = c.mul.data() + base;
                const int16_t* ad = c.add.data() + base * 3;
                for (int x = 0; x < W; ++x) {
                    const unsigned int v = row[x];
                    int o[3];
                    for (int k = 0; k < 3; ++k) {
                        int t = ((ch(v, k) * static_cast<int>(mu[x])) >> 5) + ad[x * 3 + k];  // 8 分の 1 単位
                        t = (t + 4) >> 3;
                        o[k] = t < 0 ? 0 : (t > 255 ? 255 : t);
                        if (c.quantOn) o[k] = c.quant[o[k]];
                    }
                    row[x] = pack(o[0], o[1], o[2]);
                }
            }
        }
    }
}

}  // namespace win
}  // namespace tdos
