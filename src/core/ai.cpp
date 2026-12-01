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

// 射程内に見えている敵がいれば発射する。大将（敵 player 1 の旗艦）を最優先、次に旗艦、なければ最も近い敵。
// 旗艦は弾を温存し、敵の旗艦だけを狙う。
void tryFireMissile(Battle& b, int id, int team) {
    const Fleet& me = b.fleets()[static_cast<size_t>(id)];
    if (me.missiles <= 0) return;
    const bool squadron = me.index >= 2;
    int target = -1;
    int bestRank = 3;
    double targetDist = 0.0;
    for (const Fleet& e : b.fleets()) {
        if (!e.alive || e.team == team || !b.isVisible(team, e.id)) continue;
        double d = distance(me.pos, e.pos);
        if (d > kMissileRange) continue;
        int rank = (e.index == 1 && e.player == 1) ? 0 : (e.index == 1 ? 1 : 2);
        if (!squadron && rank == 2) continue;
        if (target == -1 || rank < bestRank || (rank == bestRank && d < targetDist)) {
            target = e.id;
            bestRank = rank;
            targetDist = d;
        }
    }
    if (target >= 0) b.fireMissile(id, target);
}

// 射程内に見える最寄りの敵へ砲撃する（ミサイルとは独立）。
void tryFireCannon(Battle& b, int id, int team) {
    const Fleet& me = b.fleets()[static_cast<size_t>(id)];
    if (me.cannonCooldown > 0) return;
    int target = -1;
    double targetDist = 0.0;
    for (const Fleet& e : b.fleets()) {
        if (!e.alive || e.team == team || !b.isVisible(team, e.id)) continue;
        double d = distance(me.pos, e.pos);
        if (d > kShellRange) continue;
        if (target == -1 || d < targetDist) {
            target = e.id;
            targetDist = d;
        }
    }
    if (target >= 0) b.fireCannon(id, target);
}

}  // namespace

void runAutoFire(Battle& b, int team, int player) {
    for (int id : aliveIds(b, team, player)) tryFireMissile(b, id, team);
}

void runAi(Battle& b, int team, int player) {
    std::vector<int> ids = aliveIds(b, team, player);
    if (ids.empty()) return;

    if (ids.size() == 1) {
        const Fleet& flag = b.fleets()[static_cast<size_t>(ids[0])];
        if (flag.index == 1 && b.splitSquadron(flag.id, kAiScoutCount)) {
            ids = aliveIds(b, team, player);
        }
    }

    for (int id : ids) {
        const Fleet& me = b.fleets()[static_cast<size_t>(id)];
        const int index = me.index;
        const Vec2 myPos = me.pos;
        const bool squadron = index >= 2;

        const bool ordered = me.ordered;  // 人間の指示中は、移動と速度に手を出さない（撃つのは AI のまま）
        if (!ordered) b.setSpeed(id, squadron ? 4 : 2);

        tryFireMissile(b, id, team);
        tryFireCannon(b, id, team);
        if (ordered) continue;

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
            b.setDestination(id, Vec2{b.mapW() * k / (kAiScoutCount + 1), team == 0 ? b.enemyBaseY() : b.allyBaseY()});
        } else {
            // 見えている敵がいなければ、旗艦も自分の x のまま敵の本拠へ前進する（膠着の防止）
            // 敵の本拠まで来ても誰もいなければ（広いマップですれ違った）、中央の列を通って自陣側へ戻り、探し直す
            const double targetY = team == 0 ? b.enemyBaseY() : b.allyBaseY();
            const double homeY = team == 0 ? b.allyBaseY() : b.enemyBaseY();
            const bool patrolling = me.hasDest && std::abs(me.dest.y - homeY) < 1.0;
            if (patrolling && std::abs(myPos.y - homeY) >= kGridStep) {
                // 戻っている途中。目的地はそのまま
            } else if (patrolling || std::abs(myPos.y - targetY) < kGridStep) {
                b.setDestination(id, patrolling ? Vec2{myPos.x, targetY} : Vec2{b.mapW() / 2.0, homeY});
            } else {
                b.setDestination(id, Vec2{myPos.x, targetY});
            }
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
