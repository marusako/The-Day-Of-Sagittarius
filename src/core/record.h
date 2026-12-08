// 戦績（計画 71）: 勝敗の判定・保存の形・集計・一覧の 1 行。時計は読まない（日時は呼び出し側が渡す）。
#pragma once
#include <string>
#include <vector>

namespace tdos {

enum class RecordResult { Win = 0, Lose = 1, Draw = 2 };

struct MatchRecord {
    std::string when;  // "YYYY-MM-DD HH:MM"
    int players = 1;   // 1 / 3 / 5
    bool online = false;
    int cpuLevel = 0;  // OFFLINE のみ。0 始まり（0 = Lv1）
    RecordResult result = RecordResult::Draw;
    int seconds = 0;  // 対戦時間（秒、0 以上）
};

constexpr int kMaxRecords = 500;

// winner が kDrawWinner なら Draw、humanTeam と同じなら Win、それ以外は Lose。
RecordResult recordResultFor(int winner, int humanTeam);

// 末尾（新しい側）に足す。kMaxRecords を超えたら先頭（古い側）から捨てる。
void addRecord(std::vector<MatchRecord>& all, const MatchRecord& r);

// 先頭行 "TDOS-RECORD 1"、以降 1 件 1 行のタブ区切り。各行の末尾は "\n"。
std::string serializeRecords(const std::vector<MatchRecord>& all);

// 壊れた行は読み飛ばす。先頭行が違う・空なら空の配列。kMaxRecords を超えるときは新しい側だけ残す。
std::vector<MatchRecord> parseRecords(const std::string& text);

struct RecordTotals {
    int wins = 0, losses = 0, draws = 0;
    int total() const { return wins + losses + draws; }
    // 勝率（%）。引き分けも分母に入れる。0 件は 0。小数点以下は切り捨て。
    int winPercent() const;
};

enum class RecordFilter { All, Offline, Online };
RecordTotals totalsOf(const std::vector<MatchRecord>& all, RecordFilter f);

// 一覧の 1 行（UTF-8）。例: "2026-12-08 19:30  3v3  OFFLINE Lv2  勝利  12:05"
std::string formatRecordLine(const MatchRecord& r);

}  // namespace tdos
