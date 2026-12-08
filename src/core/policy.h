#pragma once
// 方策（小さな MLP）。分隊 1 隻ごとに、行動の型（モード）を選ぶか、CPU の行き先をずらす（残差の方策）。
// 仕様は docs/plans/67-deep-learning-ai.md の「P2」「P2b」。
#include <string>
#include <vector>

#include "core/ai.h"

namespace tdos {

constexpr int kSquadFeatures = 4;  // 旗艦との差(dx/mapW, dy/mapH)、いちばん近い見えている敵分隊との差(同。見えなければ 0, 0)
constexpr int kPolicyInput = kObservationSize + kSquadFeatures;
constexpr int kPolicyModes = 4;  // 0: 何も上書きしない / 1: 敵分隊を追従 / 2: 敵旗艦へ / 3: 自旗艦へ戻る
constexpr int kResidualOutputs = 2;       // 残差の方策の出力 (ox, oy)
constexpr double kResidualRange = 400.0;  // ずらしの最大（x・y それぞれ。tanh(出力) × これ）

struct Policy {
    std::vector<int> layers;  // {kPolicyInput, 中間層..., kPolicyModes か kResidualOutputs}
    std::vector<double> weights;  // 層ごとに「出力 × 入力」（行優先）、続けて出力のバイアス
};

int policyWeightCount(const std::vector<int>& hidden);
// 重みの数が合わなければ、足りない分は 0、余りは捨てる。
Policy makePolicy(const std::vector<int>& hidden, const std::vector<double>& weights);
int residualWeightCount(const std::vector<int>& hidden);
Policy makeResidualPolicy(const std::vector<int>& hidden, const std::vector<double>& weights);
bool isResidualPolicy(const Policy& p);  // 出力の大きさが kResidualOutputs
// 中間層は tanh、出力は線形。入力の長さが違えば 0 で埋める／切る。
std::vector<double> policyForward(const Policy& p, const std::vector<double>& input);
// 出力の最大の添字。同点なら小さい方。
int policyMode(const Policy& p, const std::vector<double>& input);
bool savePolicy(const std::string& path, const Policy& p);
// 壊れた・短い・層が合わないファイルは false で、p を変えない。
bool loadPolicy(const std::string& path, Policy& p);

}  // namespace tdos
