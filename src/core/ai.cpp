#include "core/ai.h"

#include <cmath>
#include <vector>

namespace tdos {

namespace {

double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

std::vector<int> aliveIds(const Battle& b, int team, int player) {
    std::vector<int> ids;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player) ids.push_back(f.id);
    return ids;
}

}  // namespace

void runAi(Battle& b, int team, int player) {
    std::vector<int> ids = aliveIds(b, team, player);
    if (ids.empty()) return;

    if (ids.size() == 1) {
        const Fleet& flag = b.fleets()[static_cast<size_t>(ids[0])];
        if (flag.index == 1 && flag.ships >= (kAiScoutCount + 1) * kSquadronUnit &&
            b.splitSquadron(flag.id, kSquadronUnit, kAiScoutCount)) {
            ids = aliveIds(b, team, player);
        }
    }

    for (int id : ids) {
        const Fleet& me = b.fleets()[static_cast<size_t>(id)];
        const int index = me.index;
        const Vec2 myPos = me.pos;
        const bool squadron = index >= 2;

        b.setSpeed(id, squadron ? 4 : 2);

        if (me.missiles > 0) {
            int target = b.nearestVisibleEnemy(id);
            if (target >= 0) b.fireMissile(id, target);
        }

        int best = -1;
        double bestDist = 0.0;
        for (const Fleet& e : b.fleets()) {
            if (!e.alive || e.team == team || !b.isVisible(team, e.id)) continue;
            double d = distance(myPos, e.pos);
            if (best == -1 || d < bestDist) {
                best = e.id;
                bestDist = d;
            }
        }
        if (best >= 0) {
            b.setDestination(id, b.fleets()[static_cast<size_t>(best)].pos);
        } else if (squadron) {
            int k = ((index - 2) % kAiScoutCount) + 1;
            b.setDestination(id, Vec2{kMapWidth * k / (kAiScoutCount + 1), team == 0 ? 400.0 : 3600.0});
        }
    }
}

AiRunner::AiRunner(const SetupConfig& config) : players_(playersFromChoice(config.playersChoice)) {}

void AiRunner::update(Battle& b) {
    if (b.tickCount() % kAiIntervalTicks != 0) return;
    for (int p = 1; p <= players_; ++p) runAi(b, 1, p);
    for (int p = 2; p <= players_; ++p) runAi(b, 0, p);
}

}  // namespace tdos
