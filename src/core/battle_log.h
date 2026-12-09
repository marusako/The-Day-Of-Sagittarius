#pragma once
// 計画 73: 戦闘画面のログ欄の core。Battle の変化から行を作り（BattleLogWatcher）、表示する行を管理する（LogBoard）。
#include <map>
#include <string>
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"

namespace tdos {

enum class LogKind { System, Sink, Discover, Chat, ChatPeer };  // ChatPeer = 相手の発言（寿命は Chat と同じ）
struct LogLine {
    int tick = 0;
    LogKind kind = LogKind::System;
    std::string text;  // UTF-8（表示用の完成した文）
};

constexpr int kDiscoverGapTicks = 30 * kTicksPerSec;  // 最後に見えてから、これ以上たって見つけたときだけ「発見」を出す
constexpr int kLogLifeTicks = 20 * kTicksPerSec;      // System・Sink・Discover の表示時間
constexpr int kChatLifeTicks = 30 * kTicksPerSec;     // Chat の表示時間
constexpr int kLogFadeTicks = 5 * kTicksPerSec;       // 消える前の、薄くなる時間
constexpr int kLogMaxVisible = 6;                     // 同時に見える行の最大
constexpr int kLogHistory = 100;                      // 残す履歴の最大
constexpr int kMaxChatChars = 60;                     // チャット 1 件の最大（コードポイント）

// 「発見」の間引き。id ごとに、見えている・最後に見えた tick を覚える。
class DiscoverTracker {
public:
    // now に id が visible かを知らせる。「発見」を出すべきなら true。
    bool update(int now, int id, bool visible);
    // 見えている id を「見えていた」として覚えるだけで true を返さない（ロード直後用）。
    void prime(int now, int id, bool visible);

private:
    struct State {
        bool visible = false;
        int lastSeen = 0;
    };
    std::map<int, State> states_;
};

// 戦闘から、ログの行を作る。Battle::tick() の後に毎回（その間の events を渡して）呼ぶ。
class BattleLogWatcher {
public:
    BattleLogWatcher(int humanTeam, bool announceStart);
    std::vector<LogLine> update(const Battle& b, const std::vector<BattleEvent>& events);

private:
    int humanTeam_;
    bool announceStart_;
    bool first_ = true;
    int lastWinner_ = -1;
    DiscoverTracker discover_;
};

// 表示する行の管理。
class LogBoard {
public:
    void add(const LogLine& line);
    std::vector<LogLine> visible(int nowTick) const;  // 寿命内の行のうち新しい kLogMaxVisible 件。古い順
    std::vector<LogLine> recent(int count) const;     // 寿命に関係なく新しい count 件。古い順
    // 行の濃さ（0〜255）。残りが kLogFadeTicks 以上なら 255、そこから 0 へ直線的に下がる。寿命を過ぎたら 0。
    static int alphaOf(const LogLine& line, int nowTick);

private:
    std::vector<LogLine> lines_;
};

// チャットの文字列を整える（制御文字・不正な UTF-8 を除き、前後の空白を削り、kMaxChatChars 文字で切る）。
std::string sanitizeChat(const std::string& utf8);
// "<名前>: <本文>" の行。本文が空なら text が空の LogLine。fromPeer なら kind は ChatPeer。
LogLine makeChatLine(int tick, const std::string& senderName, const std::string& body, bool fromPeer = false);

}  // namespace tdos
