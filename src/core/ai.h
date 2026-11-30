#pragma once
#include "core/setup.h"
#include "core/sim.h"

namespace tdos {

// 旧型 AI の 1 回分の判断。(team, player) の生きている艦隊がなければ何もしない。
void runAi(Battle& b, int team, int player);

// 移動の命令は出さず、ミサイルの発射だけを runAi と同じ判断で行う（人間側の自動ミサイル用）。
void runAutoFire(Battle& b, int team, int player);

class AiRunner {
public:
    explicit AiRunner(const SetupConfig& config);
    // 毎 tick 呼ぶ。kAiIntervalTicks ごとに全 AI が判断する。
    void update(Battle& b);

private:
    int players_;
};

}  // namespace tdos
