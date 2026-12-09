// 戦績（計画 71）: 勝敗の判定・保存の形・集計・一覧の 1 行。
#include <string>
#include <vector>
#include "core/record.h"
#include "core/tuning.h"
#include "test_main.h"

using namespace tdos;

namespace {

MatchRecord make(int i) {
    MatchRecord r;
    r.when = "2026-12-08 19:30";
    r.players = 3;
    r.online = false;
    r.cpuLevel = i % 5;
    r.result = RecordResult::Win;
    r.seconds = i;
    return r;
}

MatchRecord with(bool online, RecordResult res) {
    MatchRecord r = make(1);
    r.online = online;
    r.result = res;
    return r;
}

bool same(const MatchRecord& a, const MatchRecord& b) {
    return a.when == b.when && a.players == b.players && a.online == b.online && a.cpuLevel == b.cpuLevel &&
           a.result == b.result && a.seconds == b.seconds;
}

const std::string kHeader = "TDOS-RECORD 1";

}  // namespace

// 条件 1
TEST(record_result_for_decides_win_lose_draw) {
    CHECK(recordResultFor(0, 0) == RecordResult::Win);
    CHECK(recordResultFor(1, 0) == RecordResult::Lose);
    CHECK(recordResultFor(kDrawWinner, 0) == RecordResult::Draw);
    CHECK(recordResultFor(1, 1) == RecordResult::Win);
    CHECK(recordResultFor(0, 1) == RecordResult::Lose);
    CHECK(recordResultFor(kDrawWinner, 1) == RecordResult::Draw);
}

// 条件 2
TEST(add_record_appends_to_end) {
    std::vector<MatchRecord> all;
    addRecord(all, make(1));
    addRecord(all, make(2));
    CHECK_EQ(all.size(), (size_t)2);
    CHECK_EQ(all[0].seconds, 1);
    CHECK_EQ(all[1].seconds, 2);
}

TEST(add_record_drops_oldest_when_full) {
    std::vector<MatchRecord> all;
    for (int i = 0; i < kMaxRecords; ++i) addRecord(all, make(i));
    CHECK_EQ(all.size(), (size_t)kMaxRecords);
    addRecord(all, make(9999));
    CHECK_EQ(all.size(), (size_t)kMaxRecords);
    CHECK_EQ(all.front().seconds, 1);  // 先頭（seconds 0）が消えた
    CHECK_EQ(all.back().seconds, 9999);
}

// 条件 3
TEST(serialize_parse_round_trip) {
    std::vector<MatchRecord> all;
    MatchRecord a = make(125);
    a.players = 5;
    a.online = true;
    a.cpuLevel = 0;
    a.result = RecordResult::Lose;
    MatchRecord b = make(0);
    b.players = 1;
    b.cpuLevel = 4;
    b.result = RecordResult::Draw;
    MatchRecord c = make(3725);
    c.result = RecordResult::Win;
    all = {a, b, c};
    const std::string text = serializeRecords(all);
    CHECK(text.compare(0, kHeader.size(), kHeader) == 0);
    const std::vector<MatchRecord> back = parseRecords(text);
    CHECK_EQ(back.size(), all.size());
    for (size_t i = 0; i < back.size() && i < all.size(); ++i) CHECK(same(back[i], all[i]));
    CHECK_EQ(serializeRecords(all), serializeRecords(all));
}

TEST(serialize_format_is_tab_separated_lines) {
    MatchRecord r;
    r.when = "2026-12-08 19:30";
    r.players = 3;
    r.online = true;
    r.cpuLevel = 0;
    r.result = RecordResult::Lose;
    r.seconds = 725;
    const std::string text = serializeRecords({r});
    CHECK(text.find(kHeader + "\n") == 0);
    CHECK(text.find("2026-12-08 19:30\t3\t1\t0\t1\t725") != std::string::npos);
}

TEST(serialize_empty_is_header_only_and_reads_back_empty) {
    const std::string text = serializeRecords({});
    CHECK(text.compare(0, kHeader.size(), kHeader) == 0);
    CHECK(text.find('\t') == std::string::npos);
    CHECK(parseRecords(text).empty());
}

TEST(serialize_replaces_tab_and_newline_in_when) {
    MatchRecord r = make(10);
    r.when = "2026-12-08\t19:30\nX\r";
    const std::vector<MatchRecord> back = parseRecords(serializeRecords({r}));
    CHECK_EQ(back.size(), (size_t)1);
    if (back.size() == 1) {
        CHECK(back[0].when.find('\t') == std::string::npos);
        CHECK(back[0].when.find('\n') == std::string::npos);
        CHECK(back[0].when.find("2026-12-08") == 0);
        CHECK_EQ(back[0].seconds, 10);
    }
}

// 条件 4
TEST(parse_wrong_or_empty_header_gives_empty) {
    CHECK(parseRecords("").empty());
    CHECK(parseRecords("TDOS-RECORD 2\n2026-12-08 19:30\t3\t0\t1\t0\t10\n").empty());
    CHECK(parseRecords("hello\n2026-12-08 19:30\t3\t0\t1\t0\t10\n").empty());
    CHECK(parseRecords("2026-12-08 19:30\t3\t0\t1\t0\t10\n").empty());
}

TEST(parse_skips_only_broken_lines) {
    const std::string good1 = "2026-12-08 19:30\t3\t0\t1\t0\t10\n";
    const std::string good2 = "2026-12-09 10:00\t5\t1\t0\t2\t20\n";
    const std::string bad[] = {
        "2026-12-08 19:30\t3\t0\t1\t0\n",             // 項目が足りない
        "2026-12-08 19:30\t3\t0\t1\t0\t10\t7\n",      // 項目が多い
        "2026-12-08 19:30\tx\t0\t1\t0\t10\n",         // 数が読めない
        "2026-12-08 19:30\t3\t0\t1\t0\tabc\n",        // 数が読めない
        "2026-12-08 19:30\t2\t0\t1\t0\t10\n",         // players 不正
        "2026-12-08 19:30\t0\t0\t1\t0\t10\n",         // players 不正
        "2026-12-08 19:30\t3\t0\t1\t3\t10\n",         // result 不正
        "2026-12-08 19:30\t3\t0\t1\t-1\t10\n",        // result 不正
        "2026-12-08 19:30\t3\t0\t1\t0\t-5\n",         // seconds が負
    };
    for (const std::string& b : bad) {
        const std::vector<MatchRecord> got = parseRecords(kHeader + "\n" + good1 + b + good2);
        CHECK_EQ(got.size(), (size_t)2);
        if (got.size() == 2) {
            CHECK_EQ(got[0].seconds, 10);
            CHECK_EQ(got[1].seconds, 20);
            CHECK_EQ(got[1].players, 5);
            CHECK(got[1].online);
            CHECK(got[1].result == RecordResult::Draw);
        }
    }
}

TEST(parse_accepts_bom_and_crlf) {
    const std::string text = "\xEF\xBB\xBF" + kHeader + "\r\n2026-12-08 19:30\t3\t0\t1\t0\t10\r\n2026-12-09 10:00\t5\t1\t0\t2\t20\r\n";
    const std::vector<MatchRecord> got = parseRecords(text);
    CHECK_EQ(got.size(), (size_t)2);
    if (got.size() == 2) {
        CHECK_EQ(got[0].when, std::string("2026-12-08 19:30"));
        CHECK_EQ(got[0].seconds, 10);
        CHECK_EQ(got[1].when, std::string("2026-12-09 10:00"));
        CHECK_EQ(got[1].seconds, 20);
    }
}

TEST(parse_keeps_newest_500_when_over_limit) {
    std::string text = kHeader + "\n";
    const int n = kMaxRecords + 20;
    for (int i = 0; i < n; ++i) text += "2026-12-08 19:30\t3\t0\t1\t0\t" + std::to_string(i) + "\n";
    const std::vector<MatchRecord> got = parseRecords(text);
    CHECK_EQ(got.size(), (size_t)kMaxRecords);
    if (got.size() == (size_t)kMaxRecords) {
        CHECK_EQ(got.front().seconds, 20);
        CHECK_EQ(got.back().seconds, n - 1);
    }
}

// 条件 5
TEST(totals_filter_all_offline_online) {
    std::vector<MatchRecord> all = {
        with(false, RecordResult::Win), with(false, RecordResult::Lose), with(false, RecordResult::Draw),
        with(true, RecordResult::Win),  with(true, RecordResult::Win),
    };
    const RecordTotals t = totalsOf(all, RecordFilter::All);
    CHECK_EQ(t.wins, 3);
    CHECK_EQ(t.losses, 1);
    CHECK_EQ(t.draws, 1);
    CHECK_EQ(t.total(), 5);
    const RecordTotals off = totalsOf(all, RecordFilter::Offline);
    CHECK_EQ(off.wins, 1);
    CHECK_EQ(off.losses, 1);
    CHECK_EQ(off.draws, 1);
    const RecordTotals on = totalsOf(all, RecordFilter::Online);
    CHECK_EQ(on.wins, 2);
    CHECK_EQ(on.losses, 0);
    CHECK_EQ(on.draws, 0);
    CHECK_EQ(totalsOf({}, RecordFilter::All).total(), 0);
}

TEST(win_percent_counts_draws_and_truncates) {
    RecordTotals a;
    a.wins = 3;
    a.losses = 1;
    a.draws = 1;
    CHECK_EQ(a.winPercent(), 60);
    RecordTotals z;
    CHECK_EQ(z.winPercent(), 0);
    RecordTotals b;
    b.wins = 1;
    b.losses = 2;
    CHECK_EQ(b.winPercent(), 33);
}

// 条件 6
TEST(format_record_line_offline) {
    MatchRecord r;
    r.when = "2026-12-08 19:30";
    r.players = 3;
    r.online = false;
    r.cpuLevel = 1;
    r.result = RecordResult::Win;
    r.seconds = 725;
    CHECK_EQ(formatRecordLine(r), std::string("2026-12-08 19:30  3v3  OFFLINE Lv2  勝利  12:05"));
}

TEST(format_record_line_online_and_results) {
    MatchRecord r;
    r.when = "2026-12-09 01:02";
    r.players = 5;
    r.online = true;
    r.cpuLevel = 0;
    r.result = RecordResult::Lose;
    r.seconds = 125;
    CHECK_EQ(formatRecordLine(r), std::string("2026-12-09 01:02  5v5  ONLINE  敗北  02:05"));
    r.players = 1;
    r.result = RecordResult::Draw;
    CHECK_EQ(formatRecordLine(r), std::string("2026-12-09 01:02  1v1  ONLINE  引き分け  02:05"));
}

TEST(format_record_line_minutes_grow_beyond_two_digits) {
    MatchRecord r = make(3725);
    r.when = "2026-12-08 19:30";
    CHECK_EQ(formatRecordLine(r), std::string("2026-12-08 19:30  3v3  OFFLINE Lv" + std::to_string(r.cpuLevel + 1) + "  勝利  62:05"));
    r.seconds = 0;
    CHECK(formatRecordLine(r).find("  00:00") != std::string::npos);
}
