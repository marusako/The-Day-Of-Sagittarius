// 段階 2 のテスト共通の小さな道具。実装の内部には触れず、公開の API だけで状況を作る。
#pragma once
#include <cmath>
#include "core/sim.h"
#include "core/tuning.h"

namespace simtest {

using namespace tdos;

inline double dist(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
inline bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

// fleets() の添字が id と一致する前提（id は生成順の通し番号で、vector から消えない）。
inline const Fleet& F(const Battle& b, int id) { return b.fleets()[static_cast<size_t>(id)]; }

inline void runSeconds(Battle& b, double sec) {
    int n = static_cast<int>(sec * kTicksPerSec + 0.5);
    for (int i = 0; i < n; ++i) b.tick();
}

inline BattleConfig makeConfig(int n, StatusAllocation a0, StatusAllocation a1) {
    BattleConfig c;
    c.playersPerTeam = n;
    c.allocation[0] = a0;
    c.allocation[1] = a1;
    // 段階 16: 既定の発射間隔（60 tick）だと連射する既存テストの意味が変わるので、ここでは間隔なしにする。
    // 間隔を確かめるテストは missileIntervalTicks を自分で設定する。
    c.missileIntervalTicks = 0;
    return c;
}

// 味方（speed 100）が速く動ける標準設定。敵は防御も攻撃も 0。
inline BattleConfig fastConfig(int n = 1) {
    return makeConfig(n, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0});
}

// dest を指定して、着くまで tick を回す（最大 300 秒）。着けば true。
inline bool moveTo(Battle& b, int id, Vec2 dest) {
    if (!b.setDestination(id, dest)) return false;
    for (int i = 0; i < 300 * kTicksPerSec; ++i) {
        if (!F(b, id).hasDest) break;
        b.tick();
    }
    return !F(b, id).hasDest && near(F(b, id).pos.x, dest.x) && near(F(b, id).pos.y, dest.y);
}

inline int aliveMissiles(const Battle& b) {
    int n = 0;
    for (const Missile& m : b.missiles())
        if (m.alive) ++n;
    return n;
}

inline int aliveFleets(const Battle& b, int team, int player) {
    int n = 0;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player) ++n;
    return n;
}

}  // namespace simtest
