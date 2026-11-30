#include "core/rules.h"

#include <algorithm>

namespace tdos {

bool isValidAllocation(const StatusAllocation& a) {
    return a.speed >= 0 && a.defense >= 0 && a.attack >= 0 &&
           a.speed + a.defense + a.attack == kStatusTotal;
}

StatusAllocation normalizeAllocation(StatusAllocation a, int changed) {
    int* f[3] = {&a.speed, &a.defense, &a.attack};
    if (changed < 0 || changed > 2) changed = 0;
    int& c = *f[changed];
    c = std::clamp(c, 0, kStatusTotal);

    int& first = *f[changed == 0 ? 1 : 0];
    int& second = *f[changed == 2 ? 1 : 2];
    int fa = std::max(first, 0);
    int fb = std::max(second, 0);
    int r = kStatusTotal - c;
    int later = (fa + fb > 0) ? r * fb / (fa + fb) : r / 2;
    second = later;
    first = r - later;
    return a;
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
