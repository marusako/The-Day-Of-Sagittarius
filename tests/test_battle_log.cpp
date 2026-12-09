// 計画 73: 戦闘画面のログ欄の core（core/battle_log.h）と、ロックステップのチャット（core/lockstep.h の sendChat / takeChat）。
// 受け入れ条件 1〜6（docs/plans/73-battle-log.md）を、公開の形だけで確かめる。
#include <algorithm>
#include <string>
#include <vector>
#include "core/battle_log.h"
#include "core/lockstep.h"
#include "core/settings.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// UTF-8 のコードポイント数（先頭バイトの数）。
int cpCount(const std::string& s) {
    int n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

// 正しい UTF-8 か（最短形・サロゲート・範囲まで見る）。
bool validUtf8(const std::string& s) {
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        int len = 0;
        unsigned cp = 0;
        if (c < 0x80) { len = 1; cp = c; }
        else if (c >= 0xC2 && c <= 0xDF) { len = 2; cp = c & 0x1F; }
        else if (c >= 0xE0 && c <= 0xEF) { len = 3; cp = c & 0x0F; }
        else if (c >= 0xF0 && c <= 0xF4) { len = 4; cp = c & 0x07; }
        else return false;
        if (i + static_cast<size_t>(len) > s.size()) return false;
        for (int k = 1; k < len; ++k) {
            const unsigned char d = static_cast<unsigned char>(s[i + static_cast<size_t>(k)]);
            if ((d & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (d & 0x3F);
        }
        if (len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) return false;
        if (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return false;
        i += static_cast<size_t>(len);
    }
    return true;
}

LogLine line(int tick, LogKind kind, const std::string& text) {
    LogLine l;
    l.tick = tick;
    l.kind = kind;
    l.text = text;
    return l;
}

std::vector<std::string> texts(const std::vector<LogLine>& v) {
    std::vector<std::string> r;
    for (const LogLine& l : v) r.push_back(l.text);
    return r;
}

int countText(const std::vector<LogLine>& v, const std::string& t) {
    return static_cast<int>(std::count_if(v.begin(), v.end(), [&](const LogLine& l) { return l.text == t; }));
}

int countKind(const std::vector<LogLine>& v, LogKind k) {
    return static_cast<int>(std::count_if(v.begin(), v.end(), [&](const LogLine& l) { return l.kind == k; }));
}

// team・player の旗艦（index 1）の id。無ければ -1。
int flagId(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == player && f.index == 1) return f.id;
    return -1;
}

BattleEvent destroyed(int team, int fleetId, bool squad) {
    BattleEvent e;
    e.type = BattleEventType::Destroyed;
    e.team = team;
    e.fleetId = fleetId;
    e.squad = squad;
    return e;
}

// winner だけを変えた Battle。
Battle withWinner(const Battle& b, int winner) {
    BattleSnapshot s = b.snapshot();
    s.winner = winner;
    Battle r(BattleConfig{});
    Battle::fromSnapshot(s, r);
    return r;
}

const std::vector<BattleEvent> kNoEvents;

}  // namespace

// ===== 条件 1: DiscoverTracker =====

TEST(discover_first_sighting_is_reported_then_silent_while_visible) {
    DiscoverTracker t;
    CHECK(!t.update(0, 7, false));
    CHECK(t.update(10, 7, true));  // 一度も見えていなければ true
    for (int now = 11; now < 11 + 3000; now += 7) CHECK(!t.update(now, 7, true));
}

TEST(discover_gap_boundary_29s_false_30s_true) {
    CHECK_EQ(kDiscoverGapTicks, 900);
    {
        DiscoverTracker t;
        CHECK(t.update(100, 1, true));
        CHECK(!t.update(101, 1, false));
        CHECK(!t.update(100 + 870, 1, true));  // 最後に見えた tick 100 から 870 tick（29 秒）
    }
    {
        DiscoverTracker t;
        CHECK(t.update(100, 1, true));
        CHECK(!t.update(101, 1, false));
        CHECK(t.update(100 + 900, 1, true));  // 30 秒
    }
    {
        DiscoverTracker t;
        CHECK(t.update(100, 1, true));
        CHECK(!t.update(101, 1, false));
        CHECK(!t.update(100 + 899, 1, true));  // 899 tick は未満
    }
}

TEST(discover_last_seen_is_refreshed_while_visible) {
    DiscoverTracker t;
    CHECK(t.update(0, 1, true));
    for (int now = 1; now <= 2000; ++now) CHECK(!t.update(now, 1, true));  // 2000 tick 見え続ける
    CHECK(!t.update(2001, 1, false));
    CHECK(!t.update(2001 + kTicksPerSec, 1, true));  // 1 秒だけ見えなくなって戻っても false
}

TEST(discover_ids_are_independent) {
    DiscoverTracker t;
    CHECK(t.update(0, 1, true));
    CHECK(t.update(5, 2, true));  // id 1 が見えていても、id 2 は初めて
    CHECK(!t.update(6, 1, false));
    CHECK(!t.update(7, 2, false));
    CHECK(!t.update(40, 1, true));   // id 1 は 34 tick ぶり
    CHECK(t.update(2000, 3, true));  // id 3 も初めて
    CHECK(t.update(7 + 900, 2, true));
}

TEST(discover_prime_does_not_report_and_counts_as_seen) {
    DiscoverTracker t;
    t.prime(0, 1, true);
    CHECK(!t.update(1, 1, true));  // 見え続けている
    CHECK(!t.update(2, 1, false));
    CHECK(!t.update(2 + 100, 1, true));  // 「見えていた」扱いなので、間隔が短ければ false
    DiscoverTracker u;
    u.prime(0, 1, true);
    CHECK(!u.update(1, 1, false));
    CHECK(u.update(1 + 900, 1, true));  // 十分あけば true
    DiscoverTracker w;
    w.prime(0, 1, false);  // 見えていない id は何も覚えない
    CHECK(w.update(5, 1, true));
}

// ===== 条件 2: sanitizeChat =====

TEST(sanitize_removes_control_chars) {
    CHECK_EQ(sanitizeChat("a\nb\tc\rd"), std::string("abcd"));
    CHECK_EQ(sanitizeChat(std::string("a\0b", 3)), std::string("ab"));
    CHECK_EQ(sanitizeChat("a\x7F" "b\x1F" "c"), std::string("abc"));
    CHECK_EQ(sanitizeChat("\x01\x02\n\t"), std::string());
}

TEST(sanitize_trims_half_and_full_width_spaces) {
    CHECK_EQ(sanitizeChat("  hello  "), std::string("hello"));
    CHECK_EQ(sanitizeChat("\xE3\x80\x80\xE3\x80\x80" "こんにちは\xE3\x80\x80"), std::string("こんにちは"));
    CHECK_EQ(sanitizeChat(" \xE3\x80\x80 a b \xE3\x80\x80 "), std::string("a b"));  // 中の空白は残す
}

TEST(sanitize_blank_is_empty) {
    CHECK_EQ(sanitizeChat(""), std::string());
    CHECK_EQ(sanitizeChat("   "), std::string());
    CHECK_EQ(sanitizeChat("\xE3\x80\x80 \xE3\x80\x80"), std::string());
}

TEST(sanitize_cuts_at_60_codepoints) {
    CHECK_EQ(kMaxChatChars, 60);
    CHECK_EQ(sanitizeChat(std::string(60, 'a')), std::string(60, 'a'));
    CHECK_EQ(sanitizeChat(std::string(61, 'a')), std::string(60, 'a'));
    std::string jp;
    for (int i = 0; i < 80; ++i) jp += "あ";
    const std::string r = sanitizeChat(jp);
    CHECK_EQ(cpCount(r), 60);
    CHECK_EQ(r.size(), static_cast<size_t>(180));
    CHECK(validUtf8(r));
    // 絵文字（4 バイト）をまたぐ位置で切っても割れない
    std::string e = std::string(59, 'a') + "😀" + "b";
    const std::string re = sanitizeChat(e);
    CHECK_EQ(re, std::string(59, 'a') + "😀");
    CHECK(validUtf8(re));
    std::string e2 = std::string(60, 'a') + "😀";
    CHECK_EQ(sanitizeChat(e2), std::string(60, 'a'));
    std::string e3;
    for (int i = 0; i < 70; ++i) e3 += "😀";
    const std::string r3 = sanitizeChat(e3);
    CHECK_EQ(cpCount(r3), 60);
    CHECK(validUtf8(r3));
}

TEST(sanitize_drops_invalid_utf8_bytes) {
    CHECK_EQ(sanitizeChat("ab\xFF" "cd"), std::string("abcd"));
    CHECK_EQ(sanitizeChat("a\x80" "b"), std::string("ab"));  // 単独の続きバイト
    CHECK_EQ(sanitizeChat("\xFE\xFF"), std::string());
    const std::string r = sanitizeChat("ok\xE3\x81" "x");  // 途中で切れた 3 バイト文字
    CHECK(validUtf8(r));
    CHECK(r.size() >= 2 && r.compare(0, 2, "ok") == 0);
    CHECK(!r.empty() && r.back() == 'x');
}

// ===== 条件 3: makeChatLine =====

TEST(makeChatLine_basic) {
    const LogLine l = makeChatLine(123, "アルファ", "こんにちは");
    CHECK(l.kind == LogKind::Chat);
    CHECK_EQ(l.tick, 123);
    CHECK_EQ(l.text, std::string("アルファ: こんにちは"));
}

TEST(makeChatLine_empty_body_gives_empty_text) {
    CHECK(makeChatLine(5, "alpha", "").kind == LogKind::Chat);
    CHECK_EQ(makeChatLine(5, "alpha", "").text, std::string());
    CHECK_EQ(makeChatLine(5, "alpha", " \n\t　").text, std::string());
}

TEST(makeChatLine_clamps_long_name_to_10_chars) {
    CHECK_EQ(makeChatLine(0, "ABCDEFGHIJKLMN", "hi").text, std::string("ABCDEFGHIJ: hi"));
    CHECK_EQ(makeChatLine(0, "あいうえおかきくけこさしす", "hi").text, std::string("あいうえおかきくけこ: hi"));
    CHECK_EQ(makeChatLine(0, "ABCDEFGHIJ", "hi").text, std::string("ABCDEFGHIJ: hi"));
}

// ===== 条件 4: LogBoard =====

TEST(logboard_lifetimes_and_boundaries) {
    CHECK_EQ(kLogLifeTicks, 600);
    CHECK_EQ(kChatLifeTicks, 900);
    LogBoard b;
    b.add(line(0, LogKind::System, "sys"));
    b.add(line(0, LogKind::Chat, "chat"));
    CHECK_EQ(b.visible(0).size(), static_cast<size_t>(2));
    CHECK_EQ(b.visible(kLogLifeTicks - 1).size(), static_cast<size_t>(2));
    CHECK(texts(b.visible(kLogLifeTicks)) == std::vector<std::string>{"chat"});  // ちょうどの境界は消える
    CHECK(texts(b.visible(kChatLifeTicks - 1)) == std::vector<std::string>{"chat"});
    CHECK_EQ(b.visible(kChatLifeTicks).size(), static_cast<size_t>(0));
    LogBoard c;
    c.add(line(0, LogKind::Sink, "s"));
    c.add(line(0, LogKind::Discover, "d"));
    CHECK_EQ(c.visible(kLogLifeTicks - 1).size(), static_cast<size_t>(2));
    CHECK_EQ(c.visible(kLogLifeTicks).size(), static_cast<size_t>(0));
}

TEST(logboard_visible_keeps_newest_six_oldest_first) {
    CHECK_EQ(kLogMaxVisible, 6);
    LogBoard b;
    for (int i = 0; i < 8; ++i) b.add(line(i, LogKind::System, std::to_string(i)));
    const std::vector<std::string> want = {"2", "3", "4", "5", "6", "7"};
    CHECK(texts(b.visible(8)) == want);
    LogBoard c;
    for (int i = 0; i < 4; ++i) c.add(line(i, LogKind::Chat, std::to_string(i)));
    const std::vector<std::string> want4 = {"0", "1", "2", "3"};
    CHECK(texts(c.visible(4)) == want4);
}

TEST(logboard_recent_ignores_lifetime) {
    LogBoard b;
    for (int i = 0; i < 10; ++i) b.add(line(i, LogKind::System, std::to_string(i)));
    const int late = 100000;
    CHECK_EQ(b.visible(late).size(), static_cast<size_t>(0));
    const std::vector<std::string> want = {"7", "8", "9"};
    CHECK(texts(b.recent(3)) == want);
    CHECK_EQ(b.recent(100).size(), static_cast<size_t>(10));
    CHECK_EQ(b.recent(0).size(), static_cast<size_t>(0));
    CHECK_EQ(texts(b.recent(12)).front(), std::string("0"));
}

TEST(logboard_history_capped_at_100) {
    CHECK_EQ(kLogHistory, 100);
    LogBoard b;
    for (int i = 0; i < 150; ++i) b.add(line(i, LogKind::Chat, std::to_string(i)));
    const std::vector<LogLine> r = b.recent(1000);
    CHECK_EQ(r.size(), static_cast<size_t>(100));
    if (r.size() == 100) {
        CHECK_EQ(r.front().text, std::string("50"));
        CHECK_EQ(r.back().text, std::string("149"));
    }
}

TEST(logboard_alpha) {
    CHECK_EQ(kLogFadeTicks, 150);
    const LogLine s = line(1000, LogKind::System, "x");
    const LogLine c = line(1000, LogKind::Chat, "y");
    CHECK_EQ(LogBoard::alphaOf(s, 1000), 255);
    CHECK_EQ(LogBoard::alphaOf(s, 1000 + kLogLifeTicks - kLogFadeTicks), 255);  // 残り 5 秒
    CHECK_EQ(LogBoard::alphaOf(s, 1000 + kLogLifeTicks), 0);                     // 寿命ちょうど
    CHECK_EQ(LogBoard::alphaOf(s, 1000 + kLogLifeTicks + 500), 0);               // 範囲外
    const int mid = LogBoard::alphaOf(s, 1000 + kLogLifeTicks - kLogFadeTicks / 2);  // 残り 2.5 秒
    CHECK(mid >= 127 && mid <= 129);
    // 直線的に下がる（単調に減る）
    int prev = 256;
    for (int t = kLogLifeTicks - kLogFadeTicks; t <= kLogLifeTicks; ++t) {
        const int a = LogBoard::alphaOf(s, 1000 + t);
        CHECK(a >= 0 && a <= 255);
        CHECK(a <= prev);
        prev = a;
    }
    // チャットは 30 秒
    CHECK_EQ(LogBoard::alphaOf(c, 1000 + kChatLifeTicks - kLogFadeTicks), 255);
    CHECK_EQ(LogBoard::alphaOf(c, 1000 + kLogLifeTicks), 255);  // System なら消えている時刻
    const int cmid = LogBoard::alphaOf(c, 1000 + kChatLifeTicks - kLogFadeTicks / 2);
    CHECK(cmid >= 127 && cmid <= 129);
    CHECK_EQ(LogBoard::alphaOf(c, 1000 + kChatLifeTicks), 0);
}

// ===== 条件 5: BattleLogWatcher =====

TEST(watcher_announces_start_once) {
    Battle b(fastConfig());
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 6000.0});
    BattleLogWatcher w(0, true);
    const std::vector<LogLine> first = w.update(b, kNoEvents);
    CHECK_EQ(countText(first, "開戦"), 1);
    for (const LogLine& l : first)
        if (l.text == "開戦") CHECK(l.kind == LogKind::System);
    int again = 0;
    for (int i = 0; i < 5; ++i) {
        b.tick();
        again += countText(w.update(b, kNoEvents), "開戦");
    }
    CHECK_EQ(again, 0);
}

TEST(watcher_no_start_line_when_announceStart_false) {
    Battle b(fastConfig());
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 6000.0});
    BattleLogWatcher w(0, false);
    int n = 0;
    for (int i = 0; i < 5; ++i) {
        n += countText(w.update(b, kNoEvents), "開戦");
        b.tick();
    }
    CHECK_EQ(n, 0);
}

TEST(watcher_end_line_once_for_both_teams) {
    struct Case { int human, winner; const char* text; };
    const Case cases[] = {
        {0, 0, "終戦: 勝利"}, {0, 1, "終戦: 敗北"}, {0, kDrawWinner, "終戦: 引き分け"},
        {1, 1, "終戦: 勝利"}, {1, 0, "終戦: 敗北"}, {1, kDrawWinner, "終戦: 引き分け"},
    };
    for (const Case& c : cases) {
        Battle b(fastConfig());
        b.warpFleet(0, Vec2{2500.0, 3000.0});
        b.warpFleet(1, Vec2{2500.0, 6000.0});
        BattleLogWatcher w(c.human, true);
        w.update(b, kNoEvents);
        CHECK_EQ(countText(w.update(b, kNoEvents), c.text), 0);  // まだ決着していない
        const Battle done = withWinner(b, c.winner);
        const std::vector<LogLine> r = w.update(done, kNoEvents);
        CHECK_EQ(countText(r, c.text), 1);
        for (const LogLine& l : r)
            if (l.text == c.text) CHECK(l.kind == LogKind::System);
        CHECK_EQ(countText(r, "終戦: 勝利") + countText(r, "終戦: 敗北") + countText(r, "終戦: 引き分け"), 1);
        CHECK_EQ(countText(w.update(done, kNoEvents), c.text), 0);  // 2 回目は出ない
        CHECK_EQ(countText(w.update(done, kNoEvents), c.text), 0);
    }
}

TEST(watcher_flagship_destroyed_lines) {
    Battle b(fastConfig(3));
    const int ally1 = flagId(b, 0, 1);
    const int ally2 = flagId(b, 0, 2);
    const int enemy2 = flagId(b, 1, 2);
    const int enemy1 = flagId(b, 1, 1);
    CHECK(ally1 >= 0 && ally2 >= 0 && enemy2 >= 0 && enemy1 >= 0);
    {
        BattleLogWatcher w(0, false);
        const std::vector<LogLine> r = w.update(b, {destroyed(0, ally1, false)});
        CHECK_EQ(countText(r, "味方主艦隊が轟沈"), 1);
        for (const LogLine& l : r)
            if (l.text == "味方主艦隊が轟沈") CHECK(l.kind == LogKind::Sink);
    }
    {
        BattleLogWatcher w(0, false);
        const std::vector<LogLine> r = w.update(b, {destroyed(1, enemy2, false)});
        CHECK_EQ(countText(r, "敵第2艦隊が轟沈"), 1);
        CHECK_EQ(countKind(r, LogKind::Sink), 1);
    }
    {
        BattleLogWatcher w(0, false);
        CHECK_EQ(countText(w.update(b, {destroyed(1, enemy1, false)}), "敵主艦隊が轟沈"), 1);
        CHECK_EQ(countText(w.update(b, {destroyed(0, ally2, false)}), "味方第2艦隊が轟沈"), 1);
    }
    {
        // 自分の team が 1 なら、team 1 が「味方」
        BattleLogWatcher w(1, false);
        CHECK_EQ(countText(w.update(b, {destroyed(1, enemy1, false)}), "味方主艦隊が轟沈"), 1);
        CHECK_EQ(countText(w.update(b, {destroyed(0, ally2, false)}), "敵第2艦隊が轟沈"), 1);
    }
}

TEST(watcher_squad_destroyed_is_not_logged) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.splitSquadron(1, 1));
    const int allySquad = b.fleets().back().id;
    BattleLogWatcher w(0, false);
    const std::vector<LogLine> r = w.update(b, {destroyed(0, allySquad, true), destroyed(1, allySquad, true)});
    CHECK_EQ(countKind(r, LogKind::Sink), 0);
    for (const LogLine& l : r) CHECK(l.text.find("轟沈") == std::string::npos);
}

TEST(watcher_reports_enemy_flagship_when_it_comes_into_sight) {
    Battle b(fastConfig());
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 6000.0});
    CHECK(!b.isVisible(0, 1));
    BattleLogWatcher w(0, true);
    std::vector<LogLine> r = w.update(b, kNoEvents);
    CHECK_EQ(countKind(r, LogKind::Discover), 0);
    for (int i = 0; i < 3; ++i) {
        b.tick();
        CHECK_EQ(countKind(w.update(b, kNoEvents), LogKind::Discover), 0);
    }
    b.warpFleet(1, Vec2{2500.0, 3100.0});  // 距離 100: 視界に入る
    b.tick();
    CHECK(b.isVisible(0, 1));
    r = w.update(b, kNoEvents);
    CHECK_EQ(countText(r, "敵主艦隊を発見"), 1);
    CHECK_EQ(countKind(r, LogKind::Discover), 1);
    // 見え続けている間は出ない
    int more = 0;
    for (int i = 0; i < 20; ++i) {
        b.tick();
        more += countKind(w.update(b, kNoEvents), LogKind::Discover);
    }
    CHECK_EQ(more, 0);
    // 30 秒以内の見え隠れでは出ない
    b.warpFleet(1, Vec2{2500.0, 6000.0});
    b.tick();
    CHECK(!b.isVisible(0, 1));
    CHECK_EQ(countKind(w.update(b, kNoEvents), LogKind::Discover), 0);
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    b.tick();
    CHECK(b.isVisible(0, 1));
    CHECK_EQ(countKind(w.update(b, kNoEvents), LogKind::Discover), 0);
}

TEST(watcher_discover_is_not_reported_for_enemy_squads) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 1));
    const int enemySquad = b.fleets().back().id;
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 7000.0});
    b.warpFleet(enemySquad, Vec2{2500.0, 7100.0});
    BattleLogWatcher w(0, true);
    w.update(b, kNoEvents);
    b.warpFleet(enemySquad, Vec2{2500.0, 3100.0});  // 分隊だけが視界に入る
    b.tick();
    CHECK(b.isVisible(0, enemySquad));
    CHECK_EQ(countKind(w.update(b, kNoEvents), LogKind::Discover), 0);
}

TEST(watcher_loaded_battle_primes_visible_enemy) {
    Battle b(fastConfig());
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});  // 最初から見えている
    b.tick();
    CHECK(b.isVisible(0, 1));
    BattleLogWatcher w(0, false);
    int n = 0;
    for (int i = 0; i < 5; ++i) {
        n += countKind(w.update(b, kNoEvents), LogKind::Discover);
        b.tick();
    }
    CHECK_EQ(n, 0);
}

// ===== 条件 6: LockstepSession のチャット =====

namespace {

Battle chatScene() {
    Battle b(fastConfig());
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    return b;
}

struct ChatPair {
    Battle a, b;
    MemoryLink link;
    LockstepSession s0, s1;
    ChatPair() : a(chatScene()), b(chatScene()), link(), s0(a, 0, link.a()), s1(b, 1, link.b()) {}
    ChatPair(const ChatPair&) = delete;
    ChatPair& operator=(const ChatPair&) = delete;
    void pump(int rounds = 6) {
        for (int i = 0; i < rounds; ++i) {
            s0.update();
            s1.update();
        }
    }
};

std::vector<unsigned char> raw(unsigned char kind, const std::string& body) {
    std::vector<unsigned char> m;
    m.push_back(kind);
    m.insert(m.end(), body.begin(), body.end());
    return m;
}

}  // namespace

TEST(chat_delivered_once_and_queue_is_emptied) {
    ChatPair p;
    p.s0.sendChat("こんにちは");
    p.pump();
    const std::vector<std::string> got = p.s1.takeChat();
    CHECK_EQ(got.size(), static_cast<size_t>(1));
    if (got.size() == 1) CHECK_EQ(got[0], std::string("こんにちは"));
    CHECK_EQ(p.s1.takeChat().size(), static_cast<size_t>(0));
    CHECK_EQ(p.s0.takeChat().size(), static_cast<size_t>(0));  // 自分の送信は自分には戻らない
    CHECK(!p.s0.failed() && !p.s1.failed());
}

TEST(chat_order_is_oldest_first_and_both_directions) {
    ChatPair p;
    p.s0.sendChat("one");
    p.s0.sendChat("two");
    p.s1.sendChat("back");
    p.pump();
    const std::vector<std::string> want = {"one", "two"};
    CHECK(p.s1.takeChat() == want);
    const std::vector<std::string> want0 = {"back"};
    CHECK(p.s0.takeChat() == want0);
}

TEST(chat_can_be_sent_before_the_peer_moves) {
    ChatPair p;
    p.s0.sendChat("hello");  // 相手はまだ 1 度も update していない
    p.s0.update();
    p.s0.update();
    p.pump();
    CHECK_EQ(p.s1.takeChat().size(), static_cast<size_t>(1));
}

TEST(chat_empty_blank_and_control_only_are_not_sent) {
    ChatPair p;
    p.s0.sendChat("");
    p.s0.sendChat("   ");
    p.s0.sendChat("\xE3\x80\x80");
    p.s0.sendChat("\n\t\x01");
    p.pump();
    CHECK_EQ(p.s1.takeChat().size(), static_cast<size_t>(0));
    CHECK(!p.s1.failed());
}

TEST(chat_long_text_is_cut_at_60_codepoints) {
    ChatPair p;
    std::string jp;
    for (int i = 0; i < 80; ++i) jp += "あ";
    p.s0.sendChat(jp);
    p.s0.sendChat(std::string(61, 'a'));
    p.pump();
    const std::vector<std::string> got = p.s1.takeChat();
    CHECK_EQ(got.size(), static_cast<size_t>(2));
    if (got.size() == 2) {
        CHECK_EQ(cpCount(got[0]), 60);
        CHECK(validUtf8(got[0]));
        CHECK_EQ(got[1], std::string(60, 'a'));
    }
}

TEST(chat_receiver_sanitizes_raw_bodies) {
    MemoryLink link;
    Battle a = chatScene();
    LockstepSession s0(a, 0, link.a());
    link.b().send(raw(3, "a\nb\x01" "c"));                      // 制御文字入り
    link.b().send(raw(3, std::string(100, 'z')));                // 長すぎ
    std::string jp;
    for (int i = 0; i < 100; ++i) jp += "あ";
    link.b().send(raw(3, jp));
    link.b().send(raw(3, "\n\t"));                               // sanitize すると空 → 捨てる
    link.b().send(raw(3, ""));                                   // 本文なし → 捨てるだけで failed にしない
    link.b().send(raw(3, "  trimmed  "));
    for (int i = 0; i < 5; ++i) s0.update();
    CHECK(!s0.failed());
    const std::vector<std::string> got = s0.takeChat();
    CHECK_EQ(got.size(), static_cast<size_t>(4));
    if (got.size() == 4) {
        CHECK_EQ(got[0], std::string("abc"));
        CHECK_EQ(got[1], std::string(60, 'z'));
        CHECK_EQ(cpCount(got[2]), 60);
        CHECK(validUtf8(got[2]));
        CHECK_EQ(got[3], std::string("trimmed"));
    }
}

TEST(chat_queue_keeps_newest_50) {
    ChatPair p;
    for (int i = 0; i < 60; ++i) p.s0.sendChat("m" + std::to_string(i));
    p.pump(10);
    const std::vector<std::string> got = p.s1.takeChat();
    CHECK_EQ(got.size(), static_cast<size_t>(50));
    if (got.size() == 50) {
        CHECK_EQ(got.front(), std::string("m10"));
        CHECK_EQ(got.back(), std::string("m59"));
    }
    CHECK_EQ(p.s1.takeChat().size(), static_cast<size_t>(0));
    CHECK(!p.s1.failed());
}

TEST(chat_does_not_disturb_lockstep_over_300_turns) {
    ChatPair p;
    int sent0 = 0, sent1 = 0, got0 = 0, got1 = 0;
    for (int guard = 0; guard < 300 * 4 + 100; ++guard) {
        if (p.s0.turn() >= 300 && p.s1.turn() >= 300) break;
        if (p.s0.turn() < 300) {
            if (p.s0.turn() % 7 == 3 && guard % 4 == 0) {
                p.s0.sendChat("a" + std::to_string(guard));
                ++sent0;
            }
            p.s0.update();
        }
        if (p.s1.turn() < 300) {
            if (p.s1.turn() % 11 == 5 && guard % 4 == 1) {
                p.s1.sendChat("b" + std::to_string(guard));
                ++sent1;
            }
            p.s1.update();
        }
        got0 += static_cast<int>(p.s0.takeChat().size());
        got1 += static_cast<int>(p.s1.takeChat().size());
        CHECK(!p.s0.desynced() && !p.s1.desynced());
        CHECK(!p.s0.failed() && !p.s1.failed());
        if (p.s0.turn() == p.s1.turn()) CHECK(battleChecksum(p.a) == battleChecksum(p.b));
    }
    CHECK(p.s0.turn() >= 300 && p.s1.turn() >= 300);
    CHECK(sent0 > 5 && sent1 > 5);
    p.pump(10);
    got0 += static_cast<int>(p.s0.takeChat().size());
    got1 += static_cast<int>(p.s1.takeChat().size());
    CHECK_EQ(got1, sent0);
    CHECK_EQ(got0, sent1);
    CHECK(!p.s0.desynced() && !p.s1.desynced());
    CHECK(!p.s0.failed() && !p.s1.failed());
    if (p.s0.turn() == p.s1.turn()) CHECK(battleChecksum(p.a) == battleChecksum(p.b));
}

TEST(chat_unknown_message_kinds_still_fail) {
    for (const std::vector<unsigned char>& m :
         {std::vector<unsigned char>{200, 0, 0, 0, 0, 0, 0, 0, 0}, std::vector<unsigned char>{0}, std::vector<unsigned char>{4, 1}}) {
        MemoryLink link;
        Battle a = chatScene();
        LockstepSession s0(a, 0, link.a());
        link.b().send(m);
        for (int i = 0; i < 10 && !s0.failed(); ++i) s0.update();
        CHECK(s0.failed());
    }
}
