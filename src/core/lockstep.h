#pragma once
// 段階 138: ロックステップの核。状態のチェックサム・通信の抽象（Transport / MemoryLink）・LockstepSession。
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "core/command.h"
#include "core/replay.h"
#include "core/sim.h"

namespace tdos {

// Battle の状態（snapshot の tickCount・winner・全 Fleet・全 Missile・config の主な値）から作る 64 ビットの要約（FNV-1a）。
uint64_t battleChecksum(const Battle& b);

// メッセージ単位の順序保証つきの双方向の通り道（TCP の上に載せる想定）。
class Transport {
public:
    virtual ~Transport() = default;
    virtual void send(const std::vector<unsigned char>& message) = 0;
    // 届いているメッセージがあれば 1 つ取り出して true（なければ false）。
    virtual bool receive(std::vector<unsigned char>& message) = 0;
};

// テスト用: 互いにつながった 2 つの Transport。hold(true) の間は send されたメッセージを渡さずためる。
class MemoryLink {
public:
    MemoryLink();
    MemoryLink(const MemoryLink&) = delete;
    MemoryLink& operator=(const MemoryLink&) = delete;
    Transport& a() { return a_; }
    Transport& b() { return b_; }
    void hold(bool on);

private:
    struct Side : Transport {
        Side* peer = nullptr;
        bool* hold = nullptr;
        std::deque<std::vector<unsigned char>> inbox;
        std::deque<std::vector<unsigned char>> held;  // この側が送って、まだ相手へ渡していないもの
        void send(const std::vector<unsigned char>& message) override;
        bool receive(std::vector<unsigned char>& message) override;
    };
    Side a_, b_;
    bool hold_ = false;
};

constexpr int kTurnTicks = 2;            // 1 ターン = 2 tick（約 0.067 秒）。短いほど操作の遅れが小さいが、通信の揺れに弱くなる
constexpr int kInputDelayTurns = 2;      // 操作は 2 ターン先に実行
constexpr int kChecksumEveryTurns = 10;  // 10 ターン（1 秒）ごとに要約を交換

class LockstepSession {
public:
    // battle・transport は呼び出し側が持ち、セッションより長く生きる。myTeam は 0 か 1。
    LockstepSession(Battle& battle, int myTeam, Transport& transport);
    // 自分の操作を予約する。実行は「予約したときの次に閉じるターン + kInputDelayTurns」。
    void queue(const Command& c);
    // 進められるだけ進めて（最大 maxTurns）、進めたターン数を返す。相手待ち・勝敗決定後・失敗後は 0。
    int update(int maxTurns = 1);
    // チャット（計画 73）。sanitizeChat して、空でなければ送る。takeChat は受け取った分を古い順に返して空にする（最大 50 件）。
    void sendChat(const std::string& utf8);
    std::vector<std::string> takeChat();
    // 段階 153: 決着後の再戦。本文のない 1 バイトのメッセージ（種別 4・5）。turn・waiting に関係なく、いつでも送れる。
    void sendRematch();  // 「再戦したい」を送り、iWantRematch() を true にする
    void sendLeave();    // 「タイトルへ戻る」を送る（iWantRematch() は変えない）
    bool iWantRematch() const { return iWantRematch_; }
    bool peerWantsRematch() const { return peerWantsRematch_; }
    bool peerLeft() const { return peerLeft_; }
    // 段階 154: 実際に出された命令の履歴（tick = そのターンの開始 tick、同じ tick の中は team 0 → 1 の順）。
    const std::vector<ReplayOp>& history() const { return history_; }
    int turn() const { return turn_; }
    bool waiting() const { return waiting_; }
    bool desynced() const { return desynced_; }
    bool failed() const { return failed_; }

private:
    void receiveAll();
    bool handle(const std::vector<unsigned char>& m);
    void checkSum(int turn);

    Battle& battle_;
    int team_;
    Transport& tr_;
    int turn_ = 0;
    bool started_ = false;
    bool waiting_ = false, desynced_ = false, failed_ = false;
    int sentOps_ = 0;       // 次に送る自分の操作のターン
    int nextPeerOps_ = 0;   // 次に届くはずの相手の操作のターン
    int nextPeerSum_ = kChecksumEveryTurns;
    std::vector<Command> queue_;
    std::map<int, std::vector<Command>> myOps_, peerOps_;
    std::map<int, uint64_t> mySums_, peerSums_;
    std::deque<std::string> chat_;
    bool iWantRematch_ = false, peerWantsRematch_ = false, peerLeft_ = false;
    std::vector<ReplayOp> history_;
};

}  // namespace tdos
