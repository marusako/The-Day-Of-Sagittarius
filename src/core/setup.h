#pragma once
#include <string>

#include "core/rules.h"
#include "core/sim.h"

namespace tdos {

constexpr int kAiCount = 5;  // Lv1〜3 は分隊の操作がユーザーと同じ条件。Lv4 は従来の Lv3（制約なし）。Lv5 は Lv4 と同じ戦い方で、敵のときは出撃配分に kLv5Allocation を使う
constexpr int kConstrainedAiCount = 3;
constexpr StatusAllocation kLv5Allocation = {0, 60, 40};  // 速/防/攻。段階 157 の総当たりで平均勝率が最も高かった配分（docs/plans/67-deep-learning-ai.md）。バランスが変わるたび 1 位が入れ替わるので、見直すときは tools/alloc.cpp
// "CPU Lv1"〜"CPU Lv5"。範囲外は "CPU"。
const char* aiName(int index);

struct SetupConfig {
    int playersChoice = 0;  // 0:1v1 / 1:3v3 / 2:5v5
    int allyAi = 0;  // 0〜4（0 = Lv1）。出撃準備では enemyAi と同じ値にする（setCpuLevel）
    int enemyAi = 0;  // 同上
    StatusAllocation allocation = {30, 30, 40};
};

int playersFromChoice(int choice);
BattleConfig toBattleConfig(const SetupConfig& c);
std::string setupTitle(const SetupConfig& c);
// CPU のレベルを敵味方で同じにする（範囲外は 0〜kAiCount-1 に収める）。
void setCpuLevel(SetupConfig& c, int level);

}  // namespace tdos
