#pragma once
#include <string>

#include "core/rules.h"
#include "core/sim.h"

namespace tdos {

constexpr int kAiCount = 4;  // Lv1〜3 は分隊の操作がユーザーと同じ条件。Lv4 は従来の Lv3（制約なし）
constexpr int kConstrainedAiCount = 3;
// "CPU Lv1"〜"CPU Lv4"。範囲外は "CPU"。
const char* aiName(int index);

struct SetupConfig {
    int playersChoice = 0;  // 0:1v1 / 1:3v3 / 2:5v5
    int allyAi = 0;  // 0〜3（0 = Lv1）。出撃準備では enemyAi と同じ値にする（setCpuLevel）
    int enemyAi = 0;  // 同上
    StatusAllocation allocation = {30, 30, 40};
    bool devMode = false;  // 開発モード。SAVE に入れない
};

int playersFromChoice(int choice);
BattleConfig toBattleConfig(const SetupConfig& c);
std::string setupTitle(const SetupConfig& c);
// CPU のレベルを敵味方で同じにする（範囲外は 0〜kAiCount-1 に収める）。
void setCpuLevel(SetupConfig& c, int level);

}  // namespace tdos
