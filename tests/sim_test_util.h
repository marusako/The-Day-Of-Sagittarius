// 段階 2 のテスト共通の小さな道具。実装の内部には触れず、公開の API だけで状況を作る。
#pragma once
#include <cmath>
#include <vector>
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

// makeConfig の盤面の広さと本拠の位置（旧マップの寸法。下の makeConfig と同じ値）。
constexpr double testMapW(int n) { return n == 3 ? 8000.0 : n == 5 ? 12000.0 : 5000.0; }
constexpr double testMapH(int n) { return n == 3 ? 14000.0 : n == 5 ? 18000.0 : 10000.0; }
constexpr double testEnemyBaseY(int n) { return testMapH(n) * kEnemyBaseRatio; }
constexpr double testAllyBaseY(int n) { return testMapH(n) * kAllyBaseRatio; }

inline BattleConfig makeConfig(int n, StatusAllocation a0, StatusAllocation a1) {
    BattleConfig c;
    c.playersPerTeam = n;
    c.allocation[0] = a0;
    c.allocation[1] = a1;
    c.tune.torpidCount = 1000;  // 段階 134: 既存のテストは弾数を気にしないので多めにする（弾数を確かめるテストは自分で設定する）
    // 段階 106: 多くのテストは、旧マップ（1 チーム 1・3・5 人で 5000×10000・8000×14000・12000×18000）の座標で書かれているので、
    // その広さの盤面を使う。ゲームの大きさ（mapWidthFor）は test_revision48.cpp で確かめる。
    c.mapWidth = testMapW(n);
    c.mapHeight = testMapH(n);
    // 段階 108: レーザーの火力は撃つ旗艦の速度で変わる（速度 0 が 1.0、速度 4 が 0.8）。多くのテストは「速度 0 の旗艦が 1.0 倍で撃つ」前提の
    // 数値で書かれているので、開始は速度 0 にする。動かすテストは moveTo が動く間だけ最高速にする。
    c.startSpeed = 0;
    // 視界も同じ事情で、旧仕様（速度 6 で 300）の前提のテストが多いので、速度に関係なく 300 にそろえる（速度による補間を確かめるテストは自分で tune を設定する）。
    return c;
}

// 味方（speed 100）が速く動ける標準設定。敵は防御も攻撃も 0。
// 敵側からも味方が見えるように、視界円（旗艦・分隊とも）を半径 r にそろえる（長門モードの敵のズルは廃止した）。
inline void widenSight(BattleConfig& c, int r) {
    c.tune.fleetSearchRadius = r;
    c.tune.squadSearchRadius = r;
}

// 視界 300 固定で、開始は最高速の設定（段階 114 で視界の速度依存は廃止）。
inline BattleConfig speedSightConfig(int n = 1) {
    BattleConfig c = makeConfig(n, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0});
    c.startSpeed = kMaxSpeed;
    c.tune.fleetSearchRadius = 300;
    return c;
}

// 動く速さを確かめるテスト用。開始は最高速。
inline BattleConfig movingConfig(int n = 1) {
    BattleConfig c = makeConfig(n, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0});
    c.startSpeed = kMaxSpeed;
    return c;
}

inline BattleConfig fastConfig(int n = 1) {
    return makeConfig(n, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0});
}

// dest を指定して、着くまで tick を回す（最大 300 秒）。着けば true。
inline bool moveTo(Battle& b, int id, Vec2 dest) {
    if (!b.setDestination(id, dest)) return false;
    const int savedSpeed = F(b, id).speedLevel;
    b.setSpeed(id, kMaxSpeed);  // 分隊は変わらない（false）
    for (int i = 0; i < 900 * kTicksPerSec; ++i) {
        if (!F(b, id).hasDest) break;
        b.tick();
    }
    if (F(b, id).index < 2) b.setSpeed(id, savedSpeed);
    return !F(b, id).hasDest && near(F(b, id).pos.x, dest.x) && near(F(b, id).pos.y, dest.y);
}

// 段階 41: 目標 id 1 つをロック済み一覧の形にする（-1 や無効 id でも 1 要素として渡す）。
inline std::vector<int> L(int id) { return std::vector<int>{id}; }

// 段階 41: ミサイルは分隊しか撃てないので、旗艦 flagId の隣に分隊を出し、旗艦を awayX だけ横へ逃がして、
// 分隊を旗艦のもとの位置に置く（旗艦の艦隊円の外になり、迎撃されない。距離の設計は旗艦のときと変わらない）。
// 戻り値は分隊の id。切り出せなければ -1。
inline int squadInPlaceOf(Battle& b, int flagId, double awayX = 600.0) {
    Vec2 p = F(b, flagId).pos;
    if (!b.splitSquadron(flagId, 1)) return -1;
    int id = b.fleets().back().id;
    b.warpFleet(flagId, Vec2{p.x + awayX, p.y});
    b.warpFleet(id, p);
    return id;
}

// 艦隊 id の隻数を ships にした Battle（snapshot 経由）。分隊（1 隻）をダメージの大きさを測れる大きさにするのに使う。
inline Battle withShips(const Battle& b, int id, int ships) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].ships = ships;
    Battle r(BattleConfig{});
    Battle::fromSnapshot(s, r);
    return r;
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

// 段階 142: レーザー毎秒 = 攻撃 × max(0, 200 − 攻撃) × 倍率 × 防御の係数（‰）/ 200000（整数、切り捨て）。テストは実装を写さず、自前で計算する。
//   防御の係数は、防御 0・50・100・150・200 で 1000・500・250・125・62 ‰（50 ごとに半分、整数の 1000 >> k）で、その間は直線でつなぐ。防御 0 未満は 0、200 超は 200 と同じ。
//   既定の倍率は kDefaultLaserMultiplier（10。エンジンの基準 WeaponTuning{}）。毎 tick: acc += それ、与える HP = acc / kTicksPerSec、acc %= kTicksPerSec。
inline int beamDefenseFactor(int defense) {
    static const int knots[] = {1000, 500, 250, 125, 62, 31};
    int d = defense < 0 ? 0 : defense > 200 ? 200 : defense;
    int k = d / 50;
    int lo = knots[k], hi = knots[k + 1];
    return lo - (lo - hi) * (d % 50) / 50;
}

inline int beamDps(int attack, int defense, int multiplier = kDefaultLaserMultiplier) {
    long long room = 200 - attack;
    if (room < 0) room = 0;
    return static_cast<int>(static_cast<long long>(attack) * room * multiplier * beamDefenseFactor(defense) / 200000);
}

// 線がつながったあと ticks 回 tick したときの累計 HP 減少（端数の繰り越しを含む）。
inline int beamLoss(int attack, int defense, int ticks, int multiplier = kDefaultLaserMultiplier) {
    int acc = 0, hp = 0;
    for (int i = 0; i < ticks; ++i) {
        acc += beamDps(attack, defense, multiplier);
        hp += acc / kTicksPerSec;
        acc %= kTicksPerSec;
    }
    return hp;
}

}  // namespace simtest
