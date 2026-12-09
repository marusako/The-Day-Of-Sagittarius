#include "core/chat_filter.h"

#include <vector>

namespace tdos {

namespace {

// 強い言葉だけ。
const char* const kBadWords[] = {
    "fuck", "shit", "bitch", "asshole", "bastard", "cunt",
    "しね", "死ね", "殺す", "ころす", "くたばれ",
};

constexpr unsigned kInvalid = 0xFFFFFFFFu;

struct Ch {
    unsigned key;   // 照合用（英字は小文字、カタカナはひらがな）。不正バイトは kInvalid
    size_t begin;   // バイト位置
    size_t len;     // バイト長
};

unsigned fold(unsigned cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + 0x20;
    if (cp >= 0x30A1 && cp <= 0x30F6) return cp - 0x60;
    return cp;
}

int decodeLen(const std::string& s, size_t i, unsigned& cp) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    int len;
    if (c < 0x80) { cp = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF) { len = 2; cp = c & 0x1F; }
    else if (c >= 0xE0 && c <= 0xEF) { len = 3; cp = c & 0x0F; }
    else if (c >= 0xF0 && c <= 0xF4) { len = 4; cp = c & 0x07; }
    else return 0;
    if (i + static_cast<size_t>(len) > s.size()) return 0;
    for (int k = 1; k < len; ++k) {
        const unsigned char d = static_cast<unsigned char>(s[i + static_cast<size_t>(k)]);
        if ((d & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (d & 0x3F);
    }
    if (len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) return 0;
    if (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return 0;
    return len;
}

std::vector<unsigned> foldedKeys(const std::string& s) {
    std::vector<unsigned> r;
    for (size_t i = 0; i < s.size();) {
        unsigned cp = 0;
        const int len = decodeLen(s, i, cp);
        r.push_back(len ? fold(cp) : kInvalid);
        i += len ? static_cast<size_t>(len) : 1;
    }
    return r;
}

const std::vector<std::vector<unsigned>>& badKeys() {
    static const std::vector<std::vector<unsigned>> k = [] {
        std::vector<std::vector<unsigned>> v;
        for (const char* w : kBadWords) v.push_back(foldedKeys(w));
        return v;
    }();
    return k;
}

}  // namespace

std::string maskBadWords(const std::string& utf8) {
    std::vector<Ch> chars;
    for (size_t i = 0; i < utf8.size();) {
        unsigned cp = 0;
        const int len = decodeLen(utf8, i, cp);
        const size_t n = len ? static_cast<size_t>(len) : 1;
        chars.push_back({len ? fold(cp) : kInvalid, i, n});
        i += n;
    }
    std::vector<bool> hide(chars.size(), false);
    for (size_t i = 0; i < chars.size();) {
        size_t best = 0;  // この位置で一番長く合う語の長さ
        for (const auto& w : badKeys()) {
            if (w.size() <= best || i + w.size() > chars.size()) continue;
            bool ok = true;
            for (size_t k = 0; k < w.size() && ok; ++k) ok = chars[i + k].key == w[k];
            if (ok) best = w.size();
        }
        if (best == 0) { ++i; continue; }
        for (size_t k = 0; k < best; ++k) hide[i + k] = true;
        i += best;
    }
    std::string r;
    for (size_t i = 0; i < chars.size(); ++i) {
        if (hide[i]) r += '*';
        else r += utf8.substr(chars[i].begin, chars[i].len);
    }
    return r;
}

}  // namespace tdos
