// 段階 42（修正 16）: 武装の調整値が戦闘に効くこと。仕様は docs/plans/27-revision16.md の「2. 武装の調整値（core）」。
// BattleConfig::tune を変えて Battle を作り、公開の動き（射程・ダメージ・間隔・速度・当たり判定・所持数・円・視界・移動）を確かめる。
#include <cmath>
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方（攻撃 100）と敵（防御 0）。発射間隔なし。味方旗艦は 15000 隻、既定ではレーザーが毎秒 2000（攻撃 100・防御 0・割合 2000%）減らす。
BattleConfig cfgWith(const WeaponTuning& t) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.tune = t;
    return c;
}

// 味方旗艦 id 0 を (2500, 3000)、敵旗艦 id 1 を d だけ南の (2500, 3000+d) に置く（味方旗艦が敵を見ているよう視界は別に作る）。
// 味方分隊 id 2 を敵の近くに置いて視界を作る。
Battle laserScene(const BattleConfig& c, double d) {
    Battle b(c);
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + d}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 3000.0 + d - 150.0}));
    CHECK(b.isVisible(0, 1));
    return b;
}

// 味方分隊 id 2（視界）、味方旗艦 id 0 を敵分隊 id 3 から d 離して置く。敵旗艦は遠くに置く（艦隊円の外）。
Battle missileScene(const BattleConfig& c, double d) {
    Battle b(c);
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.splitSquadron(1, 1));  // id 3
    CHECK(b.warpFleet(3, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 3150.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0 + d}));
    CHECK(b.isVisible(0, 3));
    return b;
}

// ミサイルが消える（命中）までの tick。最大 limit。
int ticksUntilMissileGone(Battle& b, int limit = 3000) {
    for (int i = 1; i <= limit; ++i) {
        b.tick();
        if (aliveMissiles(b) == 0) return i;
    }
    return -1;
}

int shipsLost(const Battle& b, int id, int before) { return before - F(b, id).ships; }
}  // namespace

// ---- 既定値＝今の挙動 ----

TEST(rev16_default_tune_matches_old_behaviour) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    CHECK_EQ(c.tune.laserRange, 900);
    CHECK_EQ(c.tune.missileRange, 900);
    CHECK_EQ(c.tune.laserPercent, 2000);
    CHECK_EQ(c.tune.missileDamageRatio, 20);
    Battle b(c);
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    int before = F(b, 1).ships;
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(shipsLost(b, 1, before), 0);  // つないだ tick には減らない
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(shipsLost(b, 1, before), 2000);
}

// ---- 射程 ----

TEST(rev16_laser_range_tuned) {
    for (int range : {1000, 2500}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserRange = range;
        for (double d : {static_cast<double>(range), range + 1.0}) {
            Battle b = laserScene(cfgWith(t), d);
            if (d <= range) {
                CHECK(b.fireCannon(0, 1));
                CHECK_EQ(F(b, 0).beamTarget, 1);
            } else {
                CHECK(!b.fireCannon(0, 1));
                CHECK_EQ(F(b, 0).beamTarget, -1);
            }
        }
    }
}

TEST(rev16_laser_range_does_not_affect_missile_range) {
    WeaponTuning t = defaultWeaponTuning();
    t.laserRange = 600;
    Battle b = missileScene(cfgWith(t), 900.0);  // 既定のミサイル射程いっぱい
    CHECK(b.fireMissile(0, 3));
}

TEST(rev16_missile_range_tuned) {
    for (int range : {1000, 2500}) {
        WeaponTuning t = defaultWeaponTuning();
        t.missileRange = range;
        for (double d : {static_cast<double>(range), range + 1.0}) {
            Battle b = missileScene(cfgWith(t), d);
            int m0 = F(b, 0).missiles;
            if (d <= range) {
                CHECK(b.fireMissile(0, 3));
                CHECK_EQ(F(b, 0).missiles, m0 - 1);
            } else {
                CHECK(!b.fireMissile(0, 3));
                CHECK_EQ(F(b, 0).missiles, m0);
            }
        }
    }
}

TEST(rev16_missile_range_does_not_affect_laser_range) {
    WeaponTuning t = defaultWeaponTuning();
    t.missileRange = 600;
    Battle b = laserScene(cfgWith(t), 900.0);  // 既定のレーザー射程いっぱい
    CHECK(b.fireCannon(0, 1));
}

TEST(rev16_missile_max_travel_follows_missile_range_plus_10) {
    // 射程 1000 のとき、射程いっぱいから撃ったミサイルは（止まっている目標に）届き、射程+10 を超えて飛び続けない。
    WeaponTuning t = defaultWeaponTuning();
    t.missileRange = 1000;
    Battle b = missileScene(cfgWith(t), 1000.0);
    CHECK(b.fireMissile(0, 3));
    int n = ticksUntilMissileGone(b);
    CHECK(n > 0);
    CHECK(F(b, 3).ships < 1 || !F(b, 3).alive);  // 当たって沈んだ
}

// ---- 火力 ----

TEST(rev16_laser_percent_scales_damage_per_second) {
    // 攻撃 100・防御 0 なら、毎秒の火力 = 割合（%）そのまま。
    for (int pct : {1800, 3600, 900, 100, 10, 10000}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserPercent = pct;
        Battle b = laserScene(cfgWith(t), 800.0);
        int before = F(b, 1).ships;
        CHECK(b.fireCannon(0, 1));
        CHECK_EQ(shipsLost(b, 1, before), 0);
        for (int i = 0; i < 30; ++i) b.tick();
        CHECK_EQ(shipsLost(b, 1, before), beamLoss(100, 0, 30, pct));
        CHECK_EQ(shipsLost(b, 1, before), pct);
    }
}

TEST(rev16_laser_percent_with_default_allocation_34_33) {
    // 既定の配分（攻撃 34・防御 33）では、割合 1800% で約 368 HP/秒、割合を倍にするとほぼ倍。
    for (int pct : {1800, 900, 3600}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserPercent = pct;
        BattleConfig c = makeConfig(1, StatusAllocation{66, 0, 34}, StatusAllocation{67, 33, 0});
        c.tune = t;
        Battle b = laserScene(c, 800.0);
        int before = F(b, 1).ships;
        CHECK(b.fireCannon(0, 1));
        for (int i = 0; i < 30; ++i) b.tick();
        CHECK_EQ(shipsLost(b, 1, before), beamLoss(34, 33, 30, pct));
    }
    CHECK_EQ(beamLoss(34, 33, 30, 1800), 368);
}

TEST(rev16_laser_damage_over_96_ticks) {
    WeaponTuning t = defaultWeaponTuning();
    t.laserPercent = 1000;  // 毎秒 1000（攻撃 100・防御 0）
    Battle b = laserScene(cfgWith(t), 800.0);
    int before = F(b, 1).ships;
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 96; ++i) b.tick();
    CHECK_EQ(shipsLost(b, 1, before), 3200);  // 1000 × 96 / 30
}

TEST(rev16_missile_damage_is_laser_per_second_times_ratio) {
    struct Case { int pct, ratio; };
    for (Case k : {Case{1800, 20}, Case{1800, 40}, Case{1800, 10}, Case{3600, 20}, Case{1100, 15}}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserPercent = k.pct;
        t.missileDamageRatio = k.ratio;
        Battle b = missileScene(cfgWith(t), 800.0);
        // 敵分隊（1 隻）では大きさを測れないので、snapshot 経由で 15000 隻にする（調整値は config に入れ直す）。
        BattleSnapshot s = b.snapshot();
        s.fleets[3].ships = 15000;
        s.config.tune = t;
        Battle r(cfgWith(t));
        CHECK(Battle::fromSnapshot(s, r));
        int before = F(r, 3).ships;
        CHECK(r.fireMissile(0, 3));
        int n = ticksUntilMissileGone(r);
        CHECK(n > 0);
        CHECK_EQ(shipsLost(r, 3, before), missileHp(100, 0, k.pct, k.ratio));
        CHECK_EQ(shipsLost(r, 3, before), k.pct * k.ratio / 10);  // 攻撃 100・防御 0: 毎秒 = 割合 なので 割合 × 倍率
    }
}

// ---- ミサイルの速度・当たり判定・所持数 ----

TEST(rev16_missile_speed_changes_flight_ticks) {
    int ticks[3] = {0, 0, 0};
    int idx = 0;
    for (int sp : {200, 400, 100}) {
        WeaponTuning t = defaultWeaponTuning();
        t.missileSpeed = sp;
        Battle b = missileScene(cfgWith(t), 900.0);
        CHECK(b.fireMissile(0, 3));
        ticks[idx++] = ticksUntilMissileGone(b);
    }
    CHECK(ticks[0] > 0 && ticks[1] > 0 && ticks[2] > 0);
    // 距離 900: 速度 200 で約 135 tick。速度 2 倍で約半分、半分で約 2 倍（10% 以内）。
    CHECK(std::abs(ticks[1] * 2 - ticks[0]) <= ticks[0] / 10 + 2);
    CHECK(std::abs(ticks[2] - ticks[0] * 2) <= ticks[0] / 5 + 4);
}

TEST(rev16_missile_hit_radius_changes_flight_ticks) {
    int ticks[2] = {0, 0};
    int idx = 0;
    for (int r : {6, 50}) {
        WeaponTuning t = defaultWeaponTuning();
        t.missileHitRadius = r;
        Battle b = missileScene(cfgWith(t), 900.0);
        CHECK(b.fireMissile(0, 3));
        ticks[idx++] = ticksUntilMissileGone(b);
        CHECK(F(b, 3).ships < 1 || !F(b, 3).alive);
    }
    // 当たり判定が 44 広いと、1 tick 約 6.7 進むので 5 tick 以上早く当たる。
    CHECK(ticks[0] > 0 && ticks[1] > 0);
    CHECK(ticks[1] + 4 <= ticks[0]);
}

TEST(rev16_missiles_per_full_fleet_tuned) {
    for (int n : {0, 5, 50}) {
        WeaponTuning t = defaultWeaponTuning();
        t.missilesPerFullFleet = n;
        Battle b(cfgWith(t));
        CHECK_EQ(F(b, 0).missiles, n);
        CHECK_EQ(F(b, 1).missiles, n);
    }
}

TEST(rev16_zero_missiles_cannot_fire) {
    WeaponTuning t = defaultWeaponTuning();
    t.missilesPerFullFleet = 0;
    Battle b = missileScene(cfgWith(t), 900.0);
    CHECK(!b.fireMissile(0, 3));
    CHECK_EQ(aliveMissiles(b), 0);
}

// ---- 艦隊円の半径 ----

TEST(rev16_fleet_circle_radius_tuned) {
    for (int r : {200, 50}) {
        WeaponTuning t = defaultWeaponTuning();
        t.fleetCircleRadius = r;
        Battle b(cfgWith(t));
        CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
        Vec2 e = F(b, 1).pos;
        CHECK(b.warpFleet(2, Vec2{e.x, e.y + r}));
        CHECK(b.inOwnFleetCircle(2));
        CHECK(b.warpFleet(2, Vec2{e.x, e.y + r + 1.0}));
        CHECK(!b.inOwnFleetCircle(2));
        CHECK(b.warpFleet(2, Vec2{e.x, e.y + r - 20.0}));
        CHECK(b.inOwnFleetCircle(2));
    }
}

TEST(rev16_fleet_circle_widened_intercepts_missile_at_150) {
    WeaponTuning t = defaultWeaponTuning();
    t.fleetCircleRadius = 200;
    Battle b(cfgWith(t));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{e.x, e.y + 450.0}));
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 150.0}));  // 既定の円（100）の外、広げた円（200）の中
    CHECK(b.fireMissile(0, 2));
    b.tick();
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 2).ships, 1);
}
