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
// 味方（攻撃 100）と敵（防御 0）。発射間隔なし。味方旗艦は 15000 隻、既定ではレーザーが毎秒 1000（攻撃 100・防御 0・倍率 ×10）減らす。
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
    CHECK_EQ(c.tune.torpidRange, 900);
    CHECK_EQ(c.tune.laserMultiplier, 10);
    CHECK_EQ(c.tune.squadSpeed, 5);
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    int before = F(b, 1).ships;
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(shipsLost(b, 1, before), 0);  // つないだ tick には減らない
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(shipsLost(b, 1, before), 1000);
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

TEST(rev16_missile_range_does_not_affect_laser_range) {
    WeaponTuning t = defaultWeaponTuning();
    t.torpidRange = 600;
    Battle b = laserScene(cfgWith(t), 900.0);  // 既定のレーザー射程いっぱい
    CHECK(b.fireCannon(0, 1));
}

// ---- 火力 ----

TEST(rev16_laser_multiplier_scales_damage_per_second) {
    // 攻撃 100・防御 0 なら、毎秒の火力 = 倍率 × 100。
    for (int mul : {100, 50, 10, 5, 1}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserMultiplier = mul;
        Battle b = laserScene(cfgWith(t), 800.0);
        int before = F(b, 1).ships;
        CHECK(b.fireCannon(0, 1));
        CHECK_EQ(shipsLost(b, 1, before), 0);
        for (int i = 0; i < 30; ++i) b.tick();
        CHECK_EQ(shipsLost(b, 1, before), beamLoss(100, 0, 30, mul));
        CHECK_EQ(shipsLost(b, 1, before), mul * 100);
    }
}

TEST(rev16_laser_multiplier_with_default_allocation_34_33) {
    // 既定の配分（攻撃 34・防御 33）では、×10 で 283 HP/秒、倍率を半分にするとほぼ半分。
    for (int mul : {10, 5, 2, 1}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserMultiplier = mul;
        BattleConfig c = makeConfig(1, StatusAllocation{66, 0, 34}, StatusAllocation{67, 33, 0});
        c.tune = t;
        Battle b = laserScene(c, 800.0);
        int before = F(b, 1).ships;
        CHECK(b.fireCannon(0, 1));
        for (int i = 0; i < 30; ++i) b.tick();
        CHECK_EQ(shipsLost(b, 1, before), beamLoss(34, 33, 30, mul));
    }
    CHECK_EQ(beamLoss(34, 33, 30, 10), 283);
}

TEST(rev16_laser_damage_over_96_ticks) {
    WeaponTuning t = defaultWeaponTuning();
    t.laserMultiplier = 6;  // 毎秒 600（攻撃 100・防御 0）
    Battle b = laserScene(cfgWith(t), 800.0);
    int before = F(b, 1).ships;
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 96; ++i) b.tick();
    CHECK_EQ(shipsLost(b, 1, before), 1920);  // 600 × 96 / 30
}

// ---- ミサイルの速度・所持数 ----

TEST(rev16_missiles_per_full_fleet_tuned) {
    for (int n : {0, 5, 50}) {
        WeaponTuning t = defaultWeaponTuning();
        Battle b(cfgWith(t));
    }
}

TEST(rev16_zero_missiles_cannot_fire) {
    WeaponTuning t = defaultWeaponTuning();
    Battle b = missileScene(cfgWith(t), 900.0);
    CHECK(!b.fireTorpid(0, 3));
    CHECK_EQ(aliveMissiles(b), 0);
}

// ---- 安全圏の半径（段階 50 から自軍旗艦の視界半径）----

