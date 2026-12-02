// 段階 24・30・41: レーザー（砲撃）の射程 1800 と、autoFireFor。仕様は docs/plans/14-weapons-circles.md の core 1・2。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
bool noBeams(const Battle& b) {
    for (const Fleet& f : b.fleets())
        if (f.beamTarget != -1) return false;
    return true;
}

using Ids = std::vector<int>;

// 味方（攻撃 100）と敵（防御 0）。発射間隔なし。
BattleConfig cfg() { return makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}); }

// 敵旗艦 id 1 (1000,400)。味方旗艦 id 0 を (1000, 400+d) に、味方分隊 id 2 (500 隻) を (1000,700) に置く
// （分隊が敵を 300 で見ているので、旗艦が遠くても敵は見える）。
Battle farDuel(double d) {
    Battle b(cfg());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + 300.0}));
    CHECK(b.warpFleet(0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + d}));
    return b;
}

// 味方 id 0 (1000,650) と分隊 id 2, 3（1000 隻 = 2 発、同じ位置）。敵旗艦 id 1 (1000,400)。
Battle squads(int interval = 0) {
    BattleConfig c = cfg();
    c.missileIntervalTicks = interval;
    Battle b(c);
    CHECK(b.splitSquadron(0, 2));
    for (int id : {0, 2, 3}) CHECK(b.warpFleet(id, Vec2{2500.0, 1250.0}));
    // 段階 41: ミサイルの目標は分隊だけ。敵分隊 id 4（15000 隻・敵旗艦の円の外）を敵旗艦の横に置く。
    CHECK_EQ(squadInPlaceOf(b, 1, 120.0), 4);
    return withShips(b, 4, 15000);
}
}  // namespace

// ---- 定数 ----

TEST(weapons_laser_range_is_1800_and_other_constants_unchanged) {
    CHECK(near(kLaserRange, 1800.0));
    CHECK_EQ(kLaserBaseDamage, 100);
    CHECK_EQ(kCannonIntervalTicks, 8);
    CHECK(near(kMissileRange, 1800.0));
    CHECK(near(kMissileSpeed, 200.0));
}

TEST(weapons_laser_vs_missile_relations) {
    CHECK(kLaserBaseDamage < kMissileBaseDamage);                 // 火力 レーザー < ミサイル
    CHECK(laserDamage(50, 50) < missileDamage(50, 50));
    CHECK(near(kLaserRange, kMissileRange));                       // 射程は同じ（段階 41: どちらも 9 マス）
    CHECK(kCannonIntervalTicks < kDefaultMissileIntervalTicks);   // CT レーザー < ミサイル
}

// ---- fireCannon の射程 ----

TEST(weapons_fireCannon_succeeds_for_visible_enemy_up_to_1800) {
    for (double d : {350.0, 351.0, 900.0, 1799.0, 1800.0}) {
        Battle b = farDuel(d);
        CHECK(b.isVisible(0, 1));
        CHECK(b.fireCannon(0, 1));
        CHECK_EQ(F(b, 0).beamTarget, 1);
        CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    }
}

TEST(weapons_fireCannon_fails_beyond_1800_and_changes_nothing) {
    for (double d : {1801.0, 1850.0, 2500.0}) {
        Battle b = farDuel(d);
        CHECK(b.isVisible(0, 1));
        CHECK(!b.fireCannon(0, 1));
        CHECK(noBeams(b));
        CHECK_EQ(F(b, 0).cannonCooldown, 0);
    }
}

// ---- autoFireFor ----

TEST(autoFireFor_empty_lists_fire_nothing) {
    Battle b = squads();
    autoFireFor(b, Ids{}, Ids{}, simtest::L(1));
    autoFireFor(b, Ids{}, Ids{}, simtest::L(-1));
    CHECK(noBeams(b));
    CHECK_EQ(aliveMissiles(b), 0);
    for (const Fleet& f : b.fleets()) CHECK_EQ(f.cannonCooldown, 0);
}

TEST(autoFireFor_laser_only) {
    Battle b = squads();
    int m0 = F(b, 0).missiles;
    autoFireFor(b, Ids{0}, Ids{}, simtest::L(1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 0).missiles, m0);
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    CHECK_EQ(F(b, 2).cannonCooldown, 0);  // 入れていない艦隊は撃たない
}

TEST(autoFireFor_missile_only) {
    Battle b = squads();
    int m0 = F(b, 0).missiles;
    autoFireFor(b, Ids{}, Ids{0, 2}, simtest::L(1));
    CHECK(noBeams(b));
    CHECK_EQ(aliveMissiles(b), 1);  // 分隊は撃てない
    CHECK_EQ(F(b, 0).missiles, m0 - 1);
    CHECK_EQ(F(b, 2).missiles, 0);
    CHECK_EQ(F(b, 3).missiles, 0);
}

TEST(autoFireFor_both_lists_fire_both_weapons) {
    Battle b = squads();
    int c2 = F(b, 2).cannonCooldown, c3 = F(b, 3).cannonCooldown;
    autoFireFor(b, Ids{0, 2}, Ids{0, 3}, simtest::L(1));  // 旗艦は両方。分隊 2、3 は入れても撃てない
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    CHECK_EQ(F(b, 2).cannonCooldown, c2);
    CHECK_EQ(F(b, 3).cannonCooldown, c3);
    CHECK_EQ(F(b, 3).missiles, 0);
    CHECK_EQ(F(b, 2).missiles, 0);
}

namespace {
// 味方 id 0 (1000,650)。敵旗艦 id 1 (1000,400) は 250 先、敵分隊 id 2 (1100,600) は約 112 先（最寄り・斜め）。
Battle twoTargets() {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2600.0, 1200.0}));
    return withShips(b, 2, 15000);
}
}  // namespace

TEST(autoFireFor_target_id_is_preferred_over_nearest) {
    Battle b = twoTargets();
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    CHECK_EQ(F(b, 0).beamTarget, 1);  // 指定した旗艦へ（レーザーは旗艦だけ）
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);  // ミサイルは分隊へ（旗艦は指定されても撃てない）
}

TEST(autoFireFor_minus1_uses_nearest_visible_enemy) {
    Battle b = twoTargets();
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(-1));
    CHECK_EQ(F(b, 0).beamTarget, 1);  // レーザーは最寄りの旗艦へ（分隊は撃てない）
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(autoFireFor_unshootable_target_falls_back_to_nearest) {
    Battle b = twoTargets();
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(99));  // 存在しない目標
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(autoFireFor_respects_cooldowns) {
    Battle b = squads(60);
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(aliveMissiles(b), 1);
    int m0 = F(b, 0).missiles;
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(F(b, 0).missiles, m0);
    for (int i = 0; i < kCannonIntervalTicks; ++i) b.tick();  // レーザーだけ先に回復
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK(F(b, 0).cannonCooldown > 0);
    for (int i = 0; i < 60; ++i) b.tick();
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    CHECK_EQ(F(b, 0).missiles, m0 - 1);
}

TEST(autoFireFor_ignores_dead_and_invalid_ids) {
    Battle b = squads();
    BattleSnapshot s = b.snapshot();
    s.fleets[2].alive = false;
    s.fleets[2].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    autoFireFor(r, Ids{2, -1, 99, 0}, Ids{2, -5, 1000, 0}, simtest::L(1));
    CHECK_EQ(F(r, 0).beamTarget, 1);   // 生きている id 0 だけ
    CHECK_EQ(F(r, 2).beamTarget, -1);
    CHECK_EQ(aliveMissiles(r), 1);
    CHECK_EQ(F(r, 2).cannonCooldown, 0);
    CHECK(!F(r, 2).alive);
    autoFireFor(r, Ids{-1, 99}, Ids{-1, 99}, simtest::L(-1));  // 無効 id だけなら何も起きない
    CHECK_EQ(F(r, 0).beamTarget, 1);
}

TEST(autoFireFor_no_visible_enemy_fires_nothing) {
    Battle b(cfg());  // 距離 3200
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(1));
    autoFireFor(b, Ids{0}, Ids{0}, simtest::L(-1));
    CHECK(noBeams(b));
    CHECK_EQ(aliveMissiles(b), 0);
}
