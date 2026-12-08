#include <algorithm>

#include "core/setup.h"

namespace tdos {

const char* aiName(int index) {
    static const char* const kNames[kAiCount] = {"CPU Lv1", "CPU Lv2", "CPU Lv3", "CPU Lv4", "CPU Lv5"};
    return index >= 0 && index < kAiCount ? kNames[index] : "CPU";
}

int playersFromChoice(int choice) {
    switch (choice) {
        case 1: return 3;
        case 2: return 5;
        default: return 1;
    }
}

BattleConfig toBattleConfig(const SetupConfig& c) {
    BattleConfig b;
    b.playersPerTeam = playersFromChoice(c.playersChoice);
    b.allocation[0] = isValidAllocation(c.allocation) ? c.allocation : StatusAllocation{34, 33, 33};
    b.allocation[1] = c.enemyAi >= kAiCount - 1 ? kLv5Allocation : StatusAllocation{34, 33, 33};
    return b;
}

std::string setupTitle(const SetupConfig& c) {
    int n = playersFromChoice(c.playersChoice);
    std::string t = std::to_string(n) + "v" + std::to_string(n);
    return t;
}

void setCpuLevel(SetupConfig& c, int level) {
    c.allyAi = std::max(0, std::min(kAiCount - 1, level));
    c.enemyAi = c.allyAi;
}

}  // namespace tdos
