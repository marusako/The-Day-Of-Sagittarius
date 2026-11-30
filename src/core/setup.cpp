#include "core/setup.h"

namespace tdos {

const char* aiName(int) { return "旧型 AI"; }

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
    b.allocation[1] = StatusAllocation{34, 33, 33};
    b.enemyCheat = c.nagatoMode;
    return b;
}

std::string setupTitle(const SetupConfig& c) {
    int n = playersFromChoice(c.playersChoice);
    std::string t = std::to_string(n) + "v" + std::to_string(n);
    if (c.nagatoMode) t += " 長門モード";
    return t;
}

}  // namespace tdos
