// 計画 78: チャットの改善（core 部分）。受け入れ条件 1〜3（docs/plans/78-chat-color-filter.md）を公開の形だけで確かめる。
#include <string>
#include "core/battle_log.h"
#include "core/chat_filter.h"
#include "core/settings.h"
#include "test_main.h"

using namespace tdos;

namespace {

int cpCount(const std::string& s) {
    int n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

std::string stars(int n) { return std::string(static_cast<size_t>(n), '*'); }

bool allStars(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (c != '*') return false;
    return true;
}

LogLine chatLine(int tick, LogKind kind) {
    LogLine l;
    l.tick = tick;
    l.kind = kind;
    l.text = "x";
    return l;
}

}  // namespace

// ===== 条件 1: ChatPeer =====

TEST(chatpeer_makeChatLine_kind) {
    CHECK(makeChatLine(1, "alpha", "hi", true).kind == LogKind::ChatPeer);
    CHECK(makeChatLine(1, "alpha", "hi", false).kind == LogKind::Chat);
    CHECK(makeChatLine(1, "alpha", "hi").kind == LogKind::Chat);
}

TEST(chatpeer_makeChatLine_text_same_and_empty_body) {
    CHECK_EQ(makeChatLine(1, "alpha", "hi", true).text, makeChatLine(1, "alpha", "hi", false).text);
    CHECK_EQ(makeChatLine(1, "alpha", "hi", true).text, std::string("alpha: hi"));
    CHECK_EQ(makeChatLine(1, "alpha", "", true).text, std::string());
    CHECK_EQ(makeChatLine(1, "alpha", "", false).text, std::string());
}

TEST(chatpeer_lifetime_same_as_chat) {
    LogBoard b;
    b.add(chatLine(0, LogKind::ChatPeer));
    CHECK_EQ(b.visible(0).size(), static_cast<size_t>(1));
    CHECK_EQ(b.visible(kLogLifeTicks).size(), static_cast<size_t>(1));  // System の寿命を過ぎても残る
    CHECK_EQ(b.visible(kChatLifeTicks - 1).size(), static_cast<size_t>(1));
    CHECK_EQ(b.visible(kChatLifeTicks).size(), static_cast<size_t>(0));
    CHECK_EQ(b.recent(5).size(), static_cast<size_t>(1));
    CHECK(b.recent(5)[0].kind == LogKind::ChatPeer);
}

TEST(chatpeer_alpha_same_as_chat) {
    const LogLine c = chatLine(1000, LogKind::Chat);
    const LogLine p = chatLine(1000, LogKind::ChatPeer);
    for (int t = 0; t <= kChatLifeTicks + 10; t += 7)
        CHECK_EQ(LogBoard::alphaOf(p, 1000 + t), LogBoard::alphaOf(c, 1000 + t));
    CHECK_EQ(LogBoard::alphaOf(p, 1000), 255);
    CHECK_EQ(LogBoard::alphaOf(p, 1000 + kChatLifeTicks), 0);
}

// ===== 条件 2: maskBadWords =====

TEST(mask_registered_words) {
    CHECK_EQ(maskBadWords("fuck"), stars(4));
    CHECK_EQ(maskBadWords("しね"), stars(2));
    CHECK_EQ(maskBadWords("死ね"), stars(2));
    CHECK_EQ(maskBadWords("殺す"), stars(2));
}

TEST(mask_star_count_equals_codepoints) {
    for (const char* w : {"fuck", "しね", "死ね", "殺す", "FUCK", "シネ"}) {
        const std::string r = maskBadWords(w);
        CHECK(allStars(r));
        CHECK_EQ(cpCount(r), cpCount(w));
    }
}

TEST(mask_case_insensitive) {
    CHECK_EQ(maskBadWords("FUCK"), stars(4));
    CHECK_EQ(maskBadWords("FuCk"), stars(4));
}

TEST(mask_hiragana_katakana_same) {
    CHECK_EQ(maskBadWords("シネ"), stars(2));
}

TEST(mask_clean_text_unchanged) {
    CHECK_EQ(maskBadWords("よろしく"), std::string("よろしく"));
    CHECK_EQ(maskBadWords("hello"), std::string("hello"));
}

TEST(mask_empty) {
    CHECK_EQ(maskBadWords(""), std::string());
}

TEST(mask_only_the_word_part) {
    const std::string in = "こんにちは死ねバカ";
    const std::string r = maskBadWords(in);
    CHECK_EQ(r.compare(0, std::string("こんにちは").size(), "こんにちは"), 0);
    CHECK_EQ(r.compare(std::string("こんにちは").size(), 2, "**"), 0);
    CHECK(r.find("死ね") == std::string::npos);
    CHECK_EQ(cpCount(r), cpCount(in));
}

TEST(mask_word_inside_sentence_substring) {
    const std::string r = maskBadWords("abc fuck def");
    CHECK_EQ(r, std::string("abc **** def"));
}

TEST(mask_invalid_utf8_does_not_crash) {
    maskBadWords("\xE3\x81");
    maskBadWords("\xFF\xFE");
    maskBadWords("abc\xE3");
    maskBadWords(std::string("\x80", 1));
    CHECK(true);
}

// ===== 条件 3: 設定 chatFilter =====

TEST(chatfilter_default_true) {
    CHECK(defaultSettings().chatFilter);
    CHECK(Settings().chatFilter);
}

TEST(chatfilter_serialize) {
    Settings s = defaultSettings();
    CHECK(serializeSettings(s).find("chat.filter=1") != std::string::npos);
    s.chatFilter = false;
    const std::string t = serializeSettings(s);
    CHECK(t.find("chat.filter=0") != std::string::npos);
    CHECK(t.find("chat.filter=1") == std::string::npos);
}

TEST(chatfilter_roundtrip) {
    Settings s = defaultSettings();
    s.chatFilter = true;
    CHECK(parseSettings(serializeSettings(s)).chatFilter);
    s.chatFilter = false;
    CHECK(!parseSettings(serializeSettings(s)).chatFilter);
}

TEST(chatfilter_parse_missing_key_true) {
    CHECK(parseSettings("format=16\nvolume.se=5\n").chatFilter);
}

TEST(chatfilter_parse_zero_false) {
    CHECK(!parseSettings("format=16\nchat.filter=0\n").chatFilter);
}

TEST(chatfilter_parse_non_number_keeps_default) {
    CHECK(parseSettings("format=16\nchat.filter=abc\n").chatFilter);
}
