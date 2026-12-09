// 段階 146: 接続コード（core/connect_code.h）。往復・形・不正入力の拒否・コピーで壊れた文字の許容を、公開の形だけで確かめる。
#include <string>
#include <vector>
#include "core/connect_code.h"
#include "test_main.h"

using namespace tdos;

namespace {

IceCandidate cand(const std::string& ip, int port, int type, unsigned prio) {
    IceCandidate c;
    c.ip = ip;
    c.port = port;
    c.type = type;
    c.priority = prio;
    return c;
}

bool same(const ConnectCode& a, const ConnectCode& b) {
    if (a.ufrag != b.ufrag || a.pwd != b.pwd || a.candidates.size() != b.candidates.size()) return false;
    for (size_t i = 0; i < a.candidates.size(); ++i) {
        const IceCandidate &x = a.candidates[i], &y = b.candidates[i];
        if (x.ip != y.ip || x.port != y.port || x.type != y.type || x.priority != y.priority) return false;
    }
    return true;
}

ConnectCode sample(size_t nCand) {
    static const IceCandidate pool[] = {
        cand("192.168.0.12", 50000, 0, 2130706431u), cand("203.0.113.7", 61234, 1, 1694498815u),
        cand("2001:db8:85a3::8a2e:370:7334", 4000, 0, 2113929471u), cand("198.51.100.200", 3478, 3, 16777215u),
        cand("::1", 1, 2, 0u), cand("10.0.0.1", 65535, 0, 4294967295u),
        cand("2001:db8::1", 40000, 1, 12345u), cand("255.255.255.255", 9, 3, 7u),
    };
    ConnectCode c;
    c.ufrag = "aB3d";
    c.pwd = "Zx9Qw2Lk5Pv8Nr4Tm7Yh1c";  // 22 文字
    for (size_t i = 0; i < nCand; ++i) c.candidates.push_back(pool[i % 8]);
    return c;
}

const std::string kAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

// 区切りを除いた文字だけにする
std::string bare(const std::string& s) {
    std::string r;
    for (char ch : s)
        if (ch != '-') r += ch;
    return r;
}

// 文字 c（A-Z / 0-9）の全角形（UTF-8）
std::string fullwidth(char c) {
    unsigned cp = (c >= 'A' && c <= 'Z') ? 0xFF21u + static_cast<unsigned>(c - 'A') : 0xFF10u + static_cast<unsigned>(c - '0');
    std::string r;
    r += static_cast<char>(0xE0 | (cp >> 12));
    r += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    r += static_cast<char>(0x80 | (cp & 0x3F));
    return r;
}

void expectRejected(const std::string& text) {
    ConnectCode out;
    std::string err;
    CHECK(!decodeConnectCode(text, out, err));
    CHECK(!err.empty());
}

void expectAccepted(const std::string& text, const ConnectCode& want) {
    ConnectCode out;
    std::string err;
    CHECK(decodeConnectCode(text, out, err));
    CHECK(same(out, want));
}

}  // namespace

TEST(connect_code_roundtrip_every_candidate_count) {
    for (size_t n = 0; n <= 8; ++n) {
        const ConnectCode c = sample(n);
        const std::string s = encodeConnectCode(c);
        CHECK(!s.empty());
        ConnectCode out;
        std::string err;
        CHECK(decodeConnectCode(s, out, err));
        CHECK(same(out, c));
    }
}

TEST(connect_code_roundtrip_each_candidate_type_and_family) {
    for (int type = 0; type <= 3; ++type) {
        for (const char* ip : {"192.168.1.5", "2001:db8::abcd", "fe80::1"}) {
            ConnectCode c = sample(0);
            c.candidates.push_back(cand(ip, 12345, type, 99u + static_cast<unsigned>(type)));
            const std::string s = encodeConnectCode(c);
            CHECK(!s.empty());
            expectAccepted(s, c);
        }
    }
}

TEST(connect_code_roundtrip_empty_and_long_credentials) {
    ConnectCode c;
    expectAccepted(encodeConnectCode(c), c);
    c.ufrag = std::string(255, 'u');
    c.pwd = std::string(255, 'p');
    c.candidates.push_back(cand("1.2.3.4", 80, 0, 1));
    const std::string s = encodeConnectCode(c);
    CHECK(!s.empty());
    expectAccepted(s, c);
}

TEST(connect_code_format_is_four_char_groups_without_confusing_letters) {
    const std::string s = encodeConnectCode(sample(5));
    CHECK(!s.empty());
    size_t group = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '-') {
            CHECK_EQ(group, static_cast<size_t>(4));  // '-' の前の組は必ず 4 文字
            group = 0;
            CHECK(i + 1 < s.size());  // 末尾が '-' ではない
        } else {
            CHECK(kAlphabet.find(s[i]) != std::string::npos);
            ++group;
            CHECK(group <= 4);
        }
    }
    CHECK(group >= 1);
    CHECK(s.find_first_of("01IOabcdefghijklmnopqrstuvwxyz ") == std::string::npos);
}

TEST(connect_code_is_deterministic) { CHECK_EQ(encodeConnectCode(sample(3)), encodeConnectCode(sample(3))); }

TEST(connect_code_length_is_within_250_for_typical_case) {
    ConnectCode c;
    c.ufrag = "aB3d";
    c.pwd = "Zx9Qw2Lk5Pv8Nr4Tm7Yh1c";
    for (int i = 0; i < 4; ++i) c.candidates.push_back(cand("203.0.113.7", 50000 + i, i % 4, 2130706431u));
    const std::string s = encodeConnectCode(c);
    CHECK(!s.empty());
    CHECK(s.size() <= 250);
}

TEST(connect_code_encode_fails_for_unmakeable_input) {
    CHECK(encodeConnectCode(sample(8)) != "");
    CHECK(encodeConnectCode(sample(9)).empty());  // 候補 9 個以上
    {
        ConnectCode c = sample(1);
        c.ufrag = std::string(256, 'a');
        CHECK(encodeConnectCode(c).empty());
    }
    {
        ConnectCode c = sample(1);
        c.pwd = std::string(256, 'a');
        CHECK(encodeConnectCode(c).empty());
    }
    for (const char* bad : {"", "999.1.1.1", "1.2.3", "not an ip", "1.2.3.4.5", "2001:::1", "gggg::1"}) {
        ConnectCode c = sample(0);
        c.candidates.push_back(cand(bad, 1000, 0, 1));
        CHECK(encodeConnectCode(c).empty());
    }
    for (int port : {-1, 65536, 100000}) {
        ConnectCode c = sample(0);
        c.candidates.push_back(cand("1.2.3.4", port, 0, 1));
        CHECK(encodeConnectCode(c).empty());
    }
    for (int type : {-1, 4, 100}) {
        ConnectCode c = sample(0);
        c.candidates.push_back(cand("1.2.3.4", 1000, type, 1));
        CHECK(encodeConnectCode(c).empty());
    }
}

TEST(connect_code_rejects_bad_input_with_reason) {
    expectRejected("");
    expectRejected("-");
    expectRejected("   \n");
    expectRejected("ABCD");
    expectRejected("ABCD-EFGH");
    expectRejected("あいうえ");
}

TEST(connect_code_rejects_truncated) {
    const std::string s = bare(encodeConnectCode(sample(4)));
    CHECK(s.size() > 20);
    for (size_t cut : {size_t(1), size_t(2), size_t(4), size_t(8), size_t(20)}) expectRejected(s.substr(0, s.size() - cut));
    expectRejected(s.substr(0, 4));
}

TEST(connect_code_rejects_corrupted_crc) {
    const std::string good = encodeConnectCode(sample(4));
    const std::string b = bare(good);
    // 本体の途中の 1 文字を別の（正しい）文字に変える。末尾の余り bit には触れない。
    for (size_t pos : {size_t(3), size_t(10), b.size() / 2, b.size() - 6}) {
        for (char repl : {'A', '2', 'Z'}) {
            std::string t = b;
            if (t[pos] == repl) continue;
            t[pos] = repl;
            expectRejected(t);
        }
    }
}

TEST(connect_code_rejects_wrong_version) {
    // 先頭 1 バイト（= 文字 2 つ弱）を書き換えると、バージョン違いか CRC 違いで必ず拒否される
    const std::string b = bare(encodeConnectCode(sample(2)));
    for (char repl : {'A', '2', '9', 'Z'}) {
        std::string t = b;
        if (t[0] == repl) continue;
        t[0] = repl;
        expectRejected(t);
    }
}

TEST(connect_code_rejects_forbidden_characters) {
    const std::string b = bare(encodeConnectCode(sample(2)));
    for (char bad : {'0', '1', 'I', 'O', '!', '_', '@'}) {
        for (size_t pos : {size_t(0), size_t(5), b.size() - 1}) {
            std::string t = b;
            t[pos] = bad;
            expectRejected(t);
        }
    }
    // 小文字の i・o は大文字にして読むので、やはり I・O として拒否
    std::string t = b;
    t[5] = 'o';
    expectRejected(t);
    t[5] = 'i';
    expectRejected(t);
}

TEST(connect_code_rejects_extra_trailing_data) {
    expectRejected(encodeConnectCode(sample(2)) + "-AAAA-BBBB");
}

TEST(connect_code_tolerates_copy_damage) {
    const ConnectCode c = sample(4);
    const std::string s = encodeConnectCode(c);
    const std::string b = bare(s);

    expectAccepted(s, c);
    expectAccepted(b, c);                         // 区切りなし
    expectAccepted("  " + s + " \t", c);          // 前後の半角空白
    expectAccepted("\n" + s + "\r\n", c);         // 前後の改行
    expectAccepted("\xE3\x80\x80" + s + "\xE3\x80\x80", c);  // 前後の全角空白

    std::string lower = s;
    for (char& ch : lower)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    expectAccepted(lower, c);  // 小文字

    std::string wide;  // 全角英数字（区切りは半角のまま）
    for (char ch : s) wide += (ch == '-') ? std::string("-") : fullwidth(ch);
    expectAccepted(wide, c);

    std::string widePlain;  // 区切りなしの全角
    for (char ch : b) widePlain += fullwidth(ch);
    expectAccepted(widePlain, c);

    // 途中の改行・空白（組の途中でも）
    std::string broken;
    for (size_t i = 0; i < b.size(); ++i) {
        broken += b[i];
        if (i % 4 == 3) broken += "\n";
        if (i % 9 == 4) broken += " ";
        if (i % 13 == 6) broken += "\xE3\x80\x80";
    }
    expectAccepted(broken, c);

    // 4 文字ごとに改行（メッセージアプリの折り返し）
    std::string wrapped;
    for (size_t i = 0; i < b.size(); i += 4) wrapped += b.substr(i, 4) + "\r\n";
    expectAccepted(wrapped, c);
}
