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
// 味方（攻撃 100）と敵（防御 0）。発射間隔なし。味方旗艦は 15000 隻、既定ではレーザー 1 回で 300 隻減る。
BattleConfig cfgWith(const WeaponTuning& t) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.tune = t;
    return c;
}
BattleConfig cfgDefault() { return cfgWith(defaultWeaponTuning()); }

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
    CHECK_EQ(c.tune.laserRange, 1800);
    CHECK_EQ(c.tune.missileRange, 1800);
    Battle b(c);
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    int before = F(b, 1).ships;
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(shipsLost(b, 1, before), laserDamage(100, 0));
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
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
    Battle b = missileScene(cfgWith(t), 1500.0);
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
    Battle b = laserScene(cfgWith(t), 1500.0);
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

TEST(rev16_laser_damage_scales) {
    int base = 0;
    for (int dmg : {100, 200, 50}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserDamage = dmg;
        Battle b = laserScene(cfgWith(t), 800.0);
        int before = F(b, 1).ships;
        CHECK(b.fireCannon(0, 1));
        int lost = shipsLost(b, 1, before);
        if (dmg == 100) base = lost;
        CHECK(base > 0);
        CHECK(std::abs(lost - base * dmg / 100) <= base / 50 + 1);  // 比例（丸め 2% 以内）
    }
}

TEST(rev16_missile_damage_scales) {
    int base = 0;
    for (int dmg : {750, 1500, 375}) {
        WeaponTuning t = defaultWeaponTuning();
        t.missileDamage = dmg;
        Battle b = missileScene(cfgWith(t), 900.0);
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
        int lost = shipsLost(r, 3, before);
        if (dmg == 750) base = lost;
        CHECK(base > 0);
        CHECK(std::abs(lost - base * dmg / 750) <= base / 50 + 1);
    }
}

// ---- レーザー間隔 ----

TEST(rev16_laser_interval_tuned) {
    for (int iv : {20, 3}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserInterval = iv;
        Battle b = laserScene(cfgWith(t), 800.0);
        CHECK(b.fireCannon(0, 1));
        CHECK_EQ(F(b, 0).cannonCooldown, iv);
    }
}

TEST(rev16_laser_interval_changes_hit_count) {
    int hits[2] = {0, 0};
    int idx = 0;
    for (int iv : {8, 24}) {
        WeaponTuning t = defaultWeaponTuning();
        t.laserInterval = iv;
        Battle b = laserScene(cfgWith(t), 800.0);
        int before = F(b, 1).ships;
        CHECK(b.fireCannon(0, 1));
        for (int i = 0; i < 96; ++i) b.tick();
        hits[idx++] = shipsLost(b, 1, before) / laserDamage(100, 0);
    }
    // 96 tick: 間隔 8 なら約 13 回、24 なら約 5 回。
    CHECK(hits[0] >= 12 && hits[0] <= 14);
    CHECK(hits[1] >= 4 && hits[1] <= 6);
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

// ---- 視界 % ----

TEST(rev16_search_percent_changes_visible_distance) {
    for (int pct : {50, 200}) {
        WeaponTuning t = defaultWeaponTuning();
        t.searchPercent = pct;
        Battle b(cfgWith(t));
        double r = searchRadiusFor(F(b, 0).speedLevel) * pct / 100.0;  // 既定 300 → 150 / 600
        CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
        CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + r - 5.0}));
        CHECK(b.isVisible(0, 1));
        CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + r + 5.0}));
        CHECK(!b.isVisible(0, 1));
    }
}

TEST(rev16_search_percent_default_is_old_radius) {
    Battle b(cfgDefault());
    double r = searchRadiusFor(F(b, 0).speedLevel);
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + r - 5.0}));
    CHECK(b.isVisible(0, 1));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + r + 5.0}));
    CHECK(!b.isVisible(0, 1));
}

// ---- 速度 % ----

TEST(rev16_speed_percent_scales_fleet_movement) {
    double moved[3] = {0, 0, 0};
    int idx = 0;
    for (int pct : {100, 50, 200}) {
        WeaponTuning t = defaultWeaponTuning();
        t.speedPercent = pct;
        Battle b(cfgWith(t));
        CHECK(b.warpFleet(0, Vec2{2500.0, 5000.0}));
        Vec2 p = F(b, 0).pos;
        CHECK(b.setDestination(0, Vec2{2500.0, 9000.0}));
        for (int i = 0; i < 60; ++i) b.tick();
        moved[idx++] = dist(F(b, 0).pos, p);
    }
    CHECK(moved[0] > 10.0);
    CHECK(std::fabs(moved[1] - moved[0] * 0.5) <= moved[0] * 0.03);
    CHECK(std::fabs(moved[2] - moved[0] * 2.0) <= moved[0] * 0.03);
}
