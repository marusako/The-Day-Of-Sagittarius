#include "core/connect_code.h"

#include <cstdint>

namespace tdos {

namespace {

constexpr char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr unsigned char kVersion = 1;
constexpr size_t kMaxCandidates = 8;

uint16_t crc16(const std::vector<unsigned char>& v, size_t n) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < n; ++i) {
        crc ^= static_cast<uint16_t>(v[i] << 8);
        for (int b = 0; b < 8; ++b) crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
    }
    return crc;
}

bool parseV4(const std::string& s, unsigned char out[4]) {
    size_t pos = 0;
    for (int i = 0; i < 4; ++i) {
        size_t start = pos;
        int v = 0;
        while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9' && pos - start < 3) v = v * 10 + (s[pos++] - '0');
        if (pos == start || v > 255) return false;
        out[i] = static_cast<unsigned char>(v);
        if (i < 3) {
            if (pos >= s.size() || s[pos] != '.') return false;
            ++pos;
        }
    }
    return pos == s.size();
}

// コロン区切りのグループ列を読む。空文字は 0 個。
bool parseGroups(const std::string& s, std::vector<unsigned>& g) {
    if (s.empty()) return true;
    size_t pos = 0;
    while (true) {
        size_t start = pos;
        unsigned v = 0;
        while (pos < s.size() && s[pos] != ':') {
            char ch = s[pos];
            unsigned d;
            if (ch >= '0' && ch <= '9') d = static_cast<unsigned>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') d = static_cast<unsigned>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') d = static_cast<unsigned>(ch - 'A' + 10);
            else return false;
            if (pos - start >= 4) return false;
            v = v * 16 + d;
            ++pos;
        }
        if (pos == start) return false;
        g.push_back(v);
        if (pos >= s.size()) return true;
        ++pos;  // ':'
    }
}

bool parseV6(const std::string& s, unsigned short out[8]) {
    std::vector<unsigned> g;
    const size_t dc = s.find("::");
    if (dc == std::string::npos) {
        if (!parseGroups(s, g) || g.size() != 8) return false;
    } else {
        if (s.find("::", dc + 1) != std::string::npos) return false;
        std::vector<unsigned> l, r;
        if (!parseGroups(s.substr(0, dc), l) || !parseGroups(s.substr(dc + 2), r)) return false;
        if (l.size() + r.size() > 7) return false;
        g = l;
        g.insert(g.end(), 8 - l.size() - r.size(), 0u);
        g.insert(g.end(), r.begin(), r.end());
    }
    for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned short>(g[static_cast<size_t>(i)]);
    return true;
}

std::string formatV6(const unsigned short g[8]) {
    int bestStart = -1, bestLen = 0;
    for (int i = 0; i < 8;) {
        if (g[i] != 0) { ++i; continue; }
        int j = i;
        while (j < 8 && g[j] == 0) ++j;
        if (j - i > bestLen) { bestStart = i; bestLen = j - i; }
        i = j;
    }
    if (bestLen < 2) bestStart = -1;
    static const char hex[] = "0123456789abcdef";
    std::string r;
    for (int i = 0; i < 8; ++i) {
        if (i == bestStart) {
            r += "::";
            i += bestLen - 1;
            continue;
        }
        if (!r.empty() && r.back() != ':') r += ':';
        bool lead = true;
        for (int sh = 12; sh >= 0; sh -= 4) {
            unsigned d = (g[i] >> sh) & 0xF;
            if (d == 0 && lead && sh != 0) continue;
            lead = false;
            r += hex[d];
        }
    }
    return r;
}

}  // namespace

std::string encodeConnectCode(const ConnectCode& c) {
    if (c.candidates.size() > kMaxCandidates || c.ufrag.size() > 255 || c.pwd.size() > 255) return "";
    std::vector<unsigned char> b;
    b.push_back(kVersion);
    b.push_back(static_cast<unsigned char>(c.ufrag.size()));
    b.insert(b.end(), c.ufrag.begin(), c.ufrag.end());
    b.push_back(static_cast<unsigned char>(c.pwd.size()));
    b.insert(b.end(), c.pwd.begin(), c.pwd.end());
    b.push_back(static_cast<unsigned char>(c.candidates.size()));
    for (const IceCandidate& k : c.candidates) {
        if (k.port < 0 || k.port > 65535 || k.type < 0 || k.type > 3) return "";
        unsigned char v4[4];
        unsigned short v6[8];
        std::vector<unsigned char> ip;
        bool is6 = false;
        if (parseV4(k.ip, v4)) {
            ip.assign(v4, v4 + 4);
        } else if (parseV6(k.ip, v6)) {
            is6 = true;
            for (int i = 0; i < 8; ++i) {
                ip.push_back(static_cast<unsigned char>(v6[i] >> 8));
                ip.push_back(static_cast<unsigned char>(v6[i] & 0xFF));
            }
        } else {
            return "";
        }
        b.push_back(static_cast<unsigned char>(k.type | (is6 ? 0x80 : 0)));
        b.insert(b.end(), ip.begin(), ip.end());
        b.push_back(static_cast<unsigned char>(k.port >> 8));
        b.push_back(static_cast<unsigned char>(k.port & 0xFF));
        for (int sh = 24; sh >= 0; sh -= 8) b.push_back(static_cast<unsigned char>(k.priority >> sh));
    }
    const uint16_t crc = crc16(b, b.size());
    b.push_back(static_cast<unsigned char>(crc >> 8));
    b.push_back(static_cast<unsigned char>(crc & 0xFF));

    std::string chars;
    unsigned acc = 0;
    int nb = 0;
    for (unsigned char byte : b) {
        acc = (acc << 8) | byte;
        nb += 8;
        while (nb >= 5) {
            chars += kAlphabet[(acc >> (nb - 5)) & 31];
            nb -= 5;
        }
        acc &= (1u << nb) - 1;
    }
    if (nb > 0) chars += kAlphabet[(acc << (5 - nb)) & 31];
    std::string r;
    for (size_t i = 0; i < chars.size(); ++i) {
        if (i > 0 && i % 4 == 0) r += '-';
        r += chars[i];
    }
    return r;
}

bool decodeConnectCode(const std::string& text, ConnectCode& out, std::string& error) {
    // 文字を読む（空白・改行・区切りは飛ばし、小文字・全角は直す）
    std::string chars;
    for (size_t i = 0; i < text.size();) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        char c = 0;
        size_t len = 1;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '-') {
            ++i;
            continue;
        } else if (ch < 0x80) {
            c = static_cast<char>(ch);
        } else if (ch == 0xE3 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80 &&
                   static_cast<unsigned char>(text[i + 2]) == 0x80) {
            i += 3;  // 全角空白
            continue;
        } else if (ch == 0xEF && i + 2 < text.size()) {
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]), b2 = static_cast<unsigned char>(text[i + 2]);
            const unsigned cp = 0xF000u | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
            len = 3;
            if (cp >= 0xFF21 && cp <= 0xFF3A) c = static_cast<char>('A' + (cp - 0xFF21));
            else if (cp >= 0xFF41 && cp <= 0xFF5A) c = static_cast<char>('A' + (cp - 0xFF41));
            else if (cp >= 0xFF10 && cp <= 0xFF19) c = static_cast<char>('0' + (cp - 0xFF10));
            else if (cp == 0xFF0D) {
                i += 3;  // 全角ハイフン
                continue;
            }
        }
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        bool ok = false;
        for (int k = 0; c && k < 32; ++k) ok = ok || kAlphabet[k] == c;
        if (!ok) {
            error = "接続コードに使えない文字が含まれています（0・1・I・O や記号は使えません）。コピーし直してください。";
            return false;
        }
        chars += c;
        i += len;
    }
    if (chars.empty()) {
        error = "接続コードが空です。";
        return false;
    }
    std::vector<unsigned char> b;
    unsigned acc = 0;
    int nb = 0;
    for (char c : chars) {
        unsigned v = 0;
        while (kAlphabet[v] != c) ++v;
        acc = (acc << 5) | v;
        nb += 5;
        if (nb >= 8) {
            b.push_back(static_cast<unsigned char>((acc >> (nb - 8)) & 0xFF));
            nb -= 8;
            acc &= (1u << nb) - 1;
        }
    }
    if (b.size() < 6) {
        error = "接続コードが短すぎます。最後までコピーできているか確認してください。";
        return false;
    }
    if (b[0] != kVersion) {
        error = "接続コードの版が違います。相手と同じ版のゲームを使ってください。";
        return false;
    }
    const size_t n = b.size() - 2;
    if (crc16(b, n) != ((b[n] << 8) | b[n + 1])) {
        error = "接続コードが壊れています（チェックが合いません）。コピーし直してください。";
        return false;
    }
    const char* bad = "接続コードの中身が正しくありません。";
    size_t p = 1;
    ConnectCode r;
    auto readStr = [&](std::string& s) {
        if (p >= n) return false;
        const size_t len = b[p++];
        if (p + len > n) return false;
        s.assign(b.begin() + static_cast<std::ptrdiff_t>(p), b.begin() + static_cast<std::ptrdiff_t>(p + len));
        p += len;
        return true;
    };
    if (!readStr(r.ufrag) || !readStr(r.pwd) || p >= n) {
        error = bad;
        return false;
    }
    const size_t count = b[p++];
    if (count > kMaxCandidates) {
        error = "接続コードの候補の数が多すぎます。";
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (p >= n) {
            error = bad;
            return false;
        }
        const unsigned char tb = b[p++];
        const bool is6 = (tb & 0x80) != 0;
        const size_t ipLen = is6 ? 16 : 4;
        if ((tb & 0x7C) != 0 || p + ipLen + 6 > n) {
            error = bad;
            return false;
        }
        IceCandidate k;
        k.type = tb & 3;
        if (is6) {
            unsigned short g[8];
            for (int j = 0; j < 8; ++j) g[j] = static_cast<unsigned short>((b[p + 2 * j] << 8) | b[p + 2 * j + 1]);
            k.ip = formatV6(g);
        } else {
            k.ip = std::to_string(b[p]) + "." + std::to_string(b[p + 1]) + "." + std::to_string(b[p + 2]) + "." + std::to_string(b[p + 3]);
        }
        p += ipLen;
        k.port = (b[p] << 8) | b[p + 1];
        k.priority = (unsigned(b[p + 2]) << 24) | (unsigned(b[p + 3]) << 16) | (unsigned(b[p + 4]) << 8) | unsigned(b[p + 5]);
        p += 6;
        r.candidates.push_back(k);
    }
    if (p != n) {
        error = bad;
        return false;
    }
    out = r;
    return true;
}

}  // namespace tdos
