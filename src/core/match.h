#pragma once
#include <vector>

#include "core/ai.h"
#include "core/policy.h"
#include "core/rules.h"
#include "core/sim.h"

namespace tdos {

// 画面なしの CPU 同士の対戦 1 試合の条件。
struct MatchSpec {
    int playersChoice = 0;  // 0:1v1 / 1:3v3 / 2:5v5
    int level[2] = {3, 3};  // team ごとの CPU の Lv の番号（0 = Lv1 … 3 = Lv4。範囲外は丸める）
    StatusAllocation allocation[2] = {{34, 33, 33}, {34, 33, 33}};  // team ごと。不正なら {34,33,33}
    CpuOptions options[2];  // team ごとの CPU の試し用の設定（既定なら今の CPU）
    int maxTicks = 25 * 60 * kTicksPerSec;  // これを過ぎたら引き分けで打ち切る
    unsigned routeSeed = 0;  // CPU の遠回りの道の種（AiRunner::setRouteSeed）
    const Policy* policy[2] = {nullptr, nullptr};  // team ごとの方策（nullptr なら今の CPU のまま。呼び出し側が持ち続ける）
};

struct MatchResult {
    int winner = -1;  // 0 / 1 / -1（引き分け: maxTicks の打ち切りか、制限時間切れの同数）
    int ticks = 0;    // 決着した、または打ち切った時点の tick 数
    int flagshipsAlive[2] = {0, 0};  // 終了時に生きている旗艦の数（team ごと）
    int flagshipShips[2] = {0, 0};   // 終了時に生きている旗艦の艦数の合計（team ごと）
};

MatchResult runMatch(const MatchSpec& spec);

struct PairingResult {
    int games = 0;
    int winsA = 0, winsB = 0, draws = 0;
    long long totalTicks = 0;  // 全試合の tick の合計
};

// 対戦の片側。
struct Contender {
    int level = 3;       // 0 = Lv1 … 3 = Lv4
    CpuOptions options;  // 既定なら今の CPU
    const Policy* policy = nullptr;  // 方策（nullptr なら今の CPU のまま）
};

// levelA と levelB を、allocations の全組み合わせ（A の配分 × B の配分）× 陣地の入れ替え（A が team 0 / team 1）で戦わせる。
// 種 0〜seeds-1 ごとにこれを回す（seeds < 1 は 1）。games = allocations.size()^2 × 2 × seeds。
PairingResult runPairing(int playersChoice, int levelA, int levelB, const std::vector<StatusAllocation>& allocations,
                         int maxTicks, int seeds = 1);
PairingResult runPairing(int playersChoice, const Contender& a, const Contender& b,
                         const std::vector<StatusAllocation>& allocations, int maxTicks, int seeds = 1);

}  // namespace tdos
