#pragma once
#include <string>

#include "core/rules.h"
#include "core/sim.h"

namespace tdos {

constexpr int kAiCount = 1;
// 範囲外は "旧型 AI"。
const char* aiName(int index);

struct SetupConfig {
    int playersChoice = 2;  // 0:1v1 / 1:3v3 / 2:5v5
    bool nagatoMode = false;
    int allyAi = 0;
    int enemyAi = 0;
    StatusAllocation allocation = {84, 10, 6};
};

int playersFromChoice(int choice);
BattleConfig toBattleConfig(const SetupConfig& c);
std::string setupTitle(const SetupConfig& c);

}  // namespace tdos
