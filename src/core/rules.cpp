#include "core/rules.h"

#include <algorithm>

namespace tdos {

bool isValidAllocation(const StatusAllocation& a) {
    return a.speed >= 0 && a.defense >= 0 && a.attack >= 0 &&
           a.speed + a.defense + a.attack == kStatusTotal;
}

std::string fleetLabel(int side, int index) {
    if (side <= 0 || index <= 0) return std::string();
    return std::to_string(side) + "-" + std::to_string(index);
}

bool isFlagship(int index) { return index == 1; }

int clampSpeed(int s) { return std::clamp(s, kMinSpeed, kMaxSpeed); }

int maxSquadrons(int totalShips) {
    if (totalShips <= 0) return 0;
    return std::min(kMaxFleets - 1, totalShips / kSquadronUnit);
}

}  // namespace tdos
