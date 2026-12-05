#pragma once
#include <string>

#include "core/rules.h"
#include "core/sim.h"

namespace tdos {

constexpr int kAiCount = 3;
// "CPU Lv1"〜"CPU Lv4"。範囲外は "CPU"。
const char* aiName(int index);

struct SetupConfig {
    int playersChoice = 0;  // 0:1v1 / 1:3v3 / 2:5v5
    bool nagatoMode = false;
    int allyAi = 0;  // 0〜2（0 = Lv1）
    int enemyAi = 0;  // 同上
    StatusAllocation allocation = {30, 30, 40};
    bool devMode = false;  // 開発モード。SAVE に入れない
};

int playersFromChoice(int choice);
BattleConfig toBattleConfig(const SetupConfig& c);
std::string setupTitle(const SetupConfig& c);

}  // namespace tdos
