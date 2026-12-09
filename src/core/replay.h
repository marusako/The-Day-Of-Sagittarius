#pragma once
// 段階 154: リプレイ保存の core。命令の記録・文字列への往復。再生は今後。
#include <string>
#include <vector>

#include "core/command.h"
#include "core/setup.h"
#include "core/sim.h"

namespace tdos {

constexpr int kSimVersion = 2;  // 戦闘のルール（sim・command・ai の挙動）を変えたら上げる。リプレイの再生可否の判断に使う（今は保存だけ）

struct ReplayOp {
    int tick = 0;  // その命令を適用する直前の Battle::tickCount()
    int team = 0;
    Command cmd;
};
struct ReplayControl {
    int tick = 0;
    std::vector<int> players;  // 人間が操作中のプレイヤー（OFFLINE の CPU の判断に必要）
};
struct ReplayCheck {
    int tick = 0;
    unsigned long long sum = 0;  // battleChecksum
};
struct ReplayData {
    int simVersion = kSimVersion;
    std::string appVersion;
    bool online = false;
    int humanTeam = 0;
    BattleConfig config;
    SetupConfig setup;  // OFFLINE の CPU（AiRunner）用
    std::vector<ReplayOp> ops;
    std::vector<ReplayControl> control;
    std::vector<ReplayCheck> checks;
    int winner = -1;
    int ticks = 0;
};

// 先頭 "TDOS-REPLAY 1"、1 行 1 項目。同じ入力から同じ文字列。
std::string serializeReplay(const ReplayData& d);
// 壊れていたら false（out は変えない。error が非 null なら理由を入れる）。BOM・CRLF は許す。
bool parseReplay(const std::string& text, ReplayData& out, std::string* error);

class ReplayRecorder {
public:
    void begin(const BattleConfig& config, const SetupConfig& setup, bool online, int humanTeam, const std::string& appVersion);
    void addOp(int tick, int team, const Command& cmd);
    void setControl(int tick, const std::vector<int>& players);  // 前回と同じなら記録しない
    void addCheck(int tick, unsigned long long sum);
    void markTainted() { tainted_ = true; }  // チート（warp・scan）・開発版の調整値の変更があった
    bool tainted() const { return tainted_; }
    void finish(int winner, int ticks);
    const ReplayData& data() const { return data_; }

private:
    ReplayData data_;
    std::vector<int> lastControl_;
    bool tainted_ = false;
};

}  // namespace tdos
