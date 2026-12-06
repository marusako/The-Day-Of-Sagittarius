// 段階 14: チートコマンド（src/core/cheat.h）。CheatKeyBuffer と parseCheatCommand を、公開の形だけで確かめる。
#include <string>

#include "core/cheat.h"
#include "test_main.h"

using namespace tdos;

namespace {
// 文字列を 1 文字ずつ入れて、true が返った回数を数える。
int feed(CheatKeyBuffer& buf, const std::string& s) {
    int hits = 0;
    for (char c : s)
        if (buf.push(c)) ++hits;
    return hits;
}

int I(CheatCommand c) { return static_cast<int>(c); }
}  // namespace

// ---- CheatKeyBuffer ----（段階 101: "yuki" のあとに Enter を押したときだけ true）

TEST(cheat_buffer_yuki_alone_does_not_open) {
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "yuki"), 0);
    CHECK_EQ(feed(b, "YUKI"), 0);
}

TEST(cheat_buffer_yuki_then_enter_returns_true_only_on_enter) {
    CheatKeyBuffer b;
    CHECK(!b.push('y'));
    CHECK(!b.push('u'));
    CHECK(!b.push('k'));
    CHECK(!b.push('i'));
    CHECK(b.push('\r'));
}

TEST(cheat_buffer_newline_also_counts_as_enter) {
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "yuki\n"), 1);
}

TEST(cheat_buffer_case_insensitive) {
    CheatKeyBuffer a;
    CHECK_EQ(feed(a, "YUKI\r"), 1);
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "YuKi\r"), 1);
}

TEST(cheat_buffer_extra_chars_before) {
    CheatKeyBuffer a;
    CHECK_EQ(feed(a, "xyyuki\r"), 1);
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "yukyuki\r"), 1);
}

TEST(cheat_buffer_broken_sequence_is_false) {
    CheatKeyBuffer a;
    CHECK_EQ(feed(a, "yukyi\r"), 0);
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "yuk\r"), 0);
    CheatKeyBuffer c;
    CHECK_EQ(feed(c, "yu ki\r"), 0);
    CheatKeyBuffer d;
    CHECK_EQ(feed(d, "yuki x\r"), 0);  // yuki のあとに別の字が入ったら開かない
    CheatKeyBuffer e;
    CHECK_EQ(feed(e, "\r\r"), 0);
}

TEST(cheat_buffer_clears_after_true) {
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "yuki\r"), 1);
    CHECK(!b.push('\r'));
    CHECK_EQ(feed(b, "yuki\ryuki\r"), 2);
}

TEST(cheat_buffer_clear_discards_history) {
    CheatKeyBuffer b;
    CHECK_EQ(feed(b, "yuki"), 0);
    b.clear();
    CHECK(!b.push('\r'));
    CHECK_EQ(feed(b, "yuki\r"), 1);  // clear のあとも普通に使える
}

TEST(cheat_buffer_long_garbage_then_yuki_enter) {
    CheatKeyBuffer b;
    std::string junk(1000, 'q');
    CHECK_EQ(feed(b, junk), 0);
    CHECK_EQ(feed(b, "yuki\r"), 1);
}

// ---- parseCheatCommand ----

TEST(cheat_parse_basic) {
    CHECK_EQ(I(parseCheatCommand("scan")), I(CheatCommand::Scan));
    CHECK_EQ(I(parseCheatCommand("warp")), I(CheatCommand::Warp));
    CHECK_EQ(I(parseCheatCommand("hack")), I(CheatCommand::Unknown));  // 段階 101: 敵のズルをなくしたので hack もない
}

TEST(cheat_parse_case_insensitive) {
    CHECK_EQ(I(parseCheatCommand("SCAN")), I(CheatCommand::Scan));
    CHECK_EQ(I(parseCheatCommand("Warp")), I(CheatCommand::Warp));
}

TEST(cheat_parse_trims_spaces_tabs_and_newlines) {
    CHECK_EQ(I(parseCheatCommand("  scan  ")), I(CheatCommand::Scan));
    CHECK_EQ(I(parseCheatCommand("\twarp\t")), I(CheatCommand::Warp));
    CHECK_EQ(I(parseCheatCommand("\r\n scan \n")), I(CheatCommand::Scan));
    CHECK_EQ(I(parseCheatCommand(" \t\r\nWARP \t\r\n")), I(CheatCommand::Warp));
}

TEST(cheat_parse_unknown) {
    CHECK_EQ(I(parseCheatCommand("")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("   ")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("\t\r\n")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("yuki")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("hello")), I(CheatCommand::Unknown));
}

TEST(cheat_parse_boundaries_are_exact) {
    CHECK_EQ(I(parseCheatCommand("scan x")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("scanx")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("xscan")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("sca")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("war p")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("hack hack")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("scan\nwarp")), I(CheatCommand::Unknown));
    CHECK_EQ(I(parseCheatCommand("scan\n\nx")), I(CheatCommand::Unknown));
}

TEST(cheat_parse_full_width_space_is_not_trimmed) {
    // 前後の空白は半角スペース・タブ・\r・\n だけ。全角スペースは除かない。
    CHECK_EQ(I(parseCheatCommand("\xE3\x80\x80scan")), I(CheatCommand::Unknown));
}
