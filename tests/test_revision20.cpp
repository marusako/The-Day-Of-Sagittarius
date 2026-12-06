// 段階 46（修正 20）: 戦闘の途中で Battle::setTune を呼ぶと、次の tick から新しい値で判定される。
// 仕様は docs/plans/31-revision20.md の「2. バグ修正」。実際のシミュレーションの動き（円の内外・射程・視界・ミサイルの速さ）で確かめる。
// レーザー式そのものは test_sim.cpp / test_revision19.cpp、設定の保存は test_settings_tune.cpp にある。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 味方（攻撃 100）と敵（防御 0）。発射間隔なし。
BattleConfig cfg() { return makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}); }

// 味方旗艦 id 0 を (2500,3000)、敵旗艦 id 1 を d だけ南に置く。味方分隊 id 2 を敵の手前に置いて視界を作る。
Battle laserScene(double d) {
    Battle b(cfg());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + d}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 3000.0 + d - 150.0}));
    CHECK(b.isVisible(0, 1));
    return b;
}

// 味方分隊 id 2（視界）、味方旗艦 id 0 を敵分隊 id 3 から d 離して置く。敵旗艦は遠く（艦隊円の外）。
Battle missileScene(double d) {
    Battle b(cfg());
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

// 敵分隊 id 3 を敵旗艦 id 1 から offset だけ離して置く場面（味方旗艦 id 0 が 700 離れて狙える。視界用の味方分隊 id 2 付き）。
// 敵分隊は 15000 隻にして、1 発で沈まないようにする。
Battle squadCircleScene(double offset) {
    Battle b(cfg());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.splitSquadron(1, 1));  // id 3
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    CHECK(b.warpFleet(3, Vec2{2500.0, 1000.0 + offset}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 1000.0 + offset + 150.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1000.0 + offset + 700.0}));
    CHECK(b.isVisible(0, 3));
    return withShips(b, 3, 15000);
}

}  // namespace

// ---- setTune そのもの ----

TEST(rev20_setTune_replaces_tune_returned_by_tune) {
    Battle b(cfg());
    CHECK_EQ(b.tune().laserMultiplier, 10);
    WeaponTuning t = defaultWeaponTuning();
    t.laserMultiplier = 37;
    t.laserRange = 1200;
    t.torpidRange = 1300;
    t.torpidSpeed = 321;
    t.fleetCircleRadius = 250;
    t.fleetSearchMin = 350;
    t.fleetSearchMax = 650;
    t.squadSearchRadius = 450;
    b.setTune(t);
    CHECK_EQ(b.tune().laserMultiplier, 37);
    CHECK_EQ(b.tune().laserRange, 1200);
    CHECK_EQ(b.tune().torpidRange, 1300);
    CHECK_EQ(b.tune().torpidSpeed, 321);
    CHECK_EQ(b.tune().fleetCircleRadius, 250);
    CHECK_EQ(b.tune().fleetSearchMin, 350);
    CHECK_EQ(b.tune().fleetSearchMax, 650);
    CHECK_EQ(b.tune().squadSearchRadius, 450);
    b.setTune(defaultWeaponTuning());
    CHECK_EQ(b.tune().laserMultiplier, 10);
    CHECK_EQ(b.tune().laserRange, 900);
}

// ---- 安全圏（段階 50 から自軍旗艦の視界半径）----

// ---- 射程 ----

TEST(rev20_setTune_laser_range_cuts_and_reconnects_beam) {
    Battle b = laserScene(800.0);
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 1000);
    CHECK_EQ(F(b, 0).beamTarget, 1);

    WeaponTuning shortRange = defaultWeaponTuning();
    shortRange.laserRange = 700;  // 距離 800 は射程外
    b.setTune(shortRange);
    b.tick();
    CHECK_EQ(F(b, 0).beamTarget, -1);  // 次の tick で切れる
    int after = F(b, 1).ships;
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(F(b, 1).ships, after);    // もう減らない
    CHECK(!b.fireCannon(0, 1));

    b.setTune(defaultWeaponTuning());  // 射程を戻すと撃ち直せる
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
}

TEST(rev20_setTune_laser_range_extended_allows_firing_beyond_default) {
    Battle b = laserScene(1000.0);
    CHECK(!b.fireCannon(0, 1));  // 既定の射程 900 の外
    WeaponTuning t = defaultWeaponTuning();
    t.laserRange = 1100;
    b.setTune(t);
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 1000);
}

// ---- 視界円 ----

TEST(rev20_setTune_fleet_search_radius_changes_visibility) {
    Battle b(cfg());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3500.0}));  // 距離 500（既定の視界 300〜400 の外）
    CHECK(!b.isVisible(0, 1));
    WeaponTuning t = defaultWeaponTuning();
    t.fleetSearchMin = 600;
    t.fleetSearchMax = 600;
    b.setTune(t);
    CHECK(near(b.searchRadiusOf(0), 600.0));
    CHECK(b.isVisible(0, 1));
    CHECK(b.fireCannon(0, 1));  // 見えたので射程内（500 ≤ 900）の旗艦を撃てる
    WeaponTuning u = defaultWeaponTuning();
    u.fleetSearchMin = 200;
    u.fleetSearchMax = 200;
    b.setTune(u);
    CHECK(near(b.searchRadiusOf(0), 200.0));
    CHECK(!b.isVisible(0, 1));
}

TEST(rev20_setTune_squad_search_radius_changes_visibility) {
    Battle b(cfg());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 4500.0}));  // 旗艦は遠く
    CHECK(b.warpFleet(2, Vec2{2500.0, 1000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 1450.0}));  // 分隊から 450（既定の分隊の視界 300 の外）
    CHECK(near(b.searchRadiusOf(2), 300.0));
    CHECK(!b.isVisible(0, 1));
    WeaponTuning t = defaultWeaponTuning();
    t.squadSearchRadius = 500;
    b.setTune(t);
    CHECK(near(b.searchRadiusOf(2), 500.0));
    CHECK(b.isVisible(0, 1));
    WeaponTuning u = defaultWeaponTuning();
    u.squadSearchRadius = 200;
    b.setTune(u);
    CHECK(!b.isVisible(0, 1));
}

// ---- ミサイルの速さ・当たり判定 ----

// ---- レーザー倍率 ----

TEST(rev20_setTune_laser_multiplier_applies_from_next_tick) {
    Battle b = laserScene(800.0);
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 1000);  // ×10
    WeaponTuning t = defaultWeaponTuning();
    t.laserMultiplier = 20;
    b.setTune(t);
    CHECK_EQ(15000 - F(b, 1).ships, 1000);  // setTune だけでは減らない
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 1000 + 2000);  // ×20 で 30 tick
    t.laserMultiplier = 1;
    b.setTune(t);
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 1000 + 2000 + 100);
}

