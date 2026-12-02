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
    t.missileRange = 1300;
    t.missileSpeed = 321;
    t.missileHitRadius = 11;
    t.fleetCircleRadius = 250;
    t.fleetSearchMin = 350;
    t.fleetSearchMax = 650;
    t.squadSearchRadius = 450;
    t.lockSquadMax = 3;
    b.setTune(t);
    CHECK_EQ(b.tune().laserMultiplier, 37);
    CHECK_EQ(b.tune().laserRange, 1200);
    CHECK_EQ(b.tune().missileRange, 1300);
    CHECK_EQ(b.tune().missileSpeed, 321);
    CHECK_EQ(b.tune().missileHitRadius, 11);
    CHECK_EQ(b.tune().fleetCircleRadius, 250);
    CHECK_EQ(b.tune().fleetSearchMin, 350);
    CHECK_EQ(b.tune().fleetSearchMax, 650);
    CHECK_EQ(b.tune().squadSearchRadius, 450);
    CHECK_EQ(b.tune().lockSquadMax, 3);
    b.setTune(defaultWeaponTuning());
    CHECK_EQ(b.tune().laserMultiplier, 10);
    CHECK_EQ(b.tune().laserRange, 900);
}

TEST(rev20_setTune_midbattle_keeps_fleets_ships_and_ammo) {
    Battle b = laserScene(800.0);
    for (int i = 0; i < 10; ++i) b.tick();
    int tickBefore = b.tickCount();
    int ships0 = F(b, 0).ships, ships1 = F(b, 1).ships, missiles0 = F(b, 0).missiles;
    size_t n = b.fleets().size();
    WeaponTuning t = defaultWeaponTuning();
    t.missilesPerFullFleet = 60;  // 弾数は開始時に決まる。遡って変えない
    t.fleetCircleRadius = 300;
    b.setTune(t);
    CHECK_EQ(b.tickCount(), tickBefore);
    CHECK_EQ(F(b, 0).ships, ships0);
    CHECK_EQ(F(b, 1).ships, ships1);
    CHECK_EQ(F(b, 0).missiles, missiles0);
    CHECK_EQ(b.fleets().size(), n);
}

// ---- 艦隊円 ----

TEST(rev20_setTune_fleet_circle_radius_changes_inside_outside) {
    Battle b = squadCircleScene(150.0);  // 敵分隊は敵旗艦から 150（既定の円 100 の外）
    CHECK(!b.inOwnFleetCircle(3));
    WeaponTuning big = defaultWeaponTuning();
    big.fleetCircleRadius = 200;
    b.setTune(big);
    CHECK(b.inOwnFleetCircle(3));  // 円を広げたので中
    b.tick();
    CHECK(b.inOwnFleetCircle(3));  // 次の tick でも新しい値のまま（分隊は動かない）
    WeaponTuning small = defaultWeaponTuning();
    small.fleetCircleRadius = 50;
    b.setTune(small);
    CHECK(!b.inOwnFleetCircle(3));
    b.setTune(defaultWeaponTuning());
    Battle c = squadCircleScene(80.0);  // 既定の円（100）の内側
    CHECK(c.inOwnFleetCircle(3));
    c.setTune(small);
    CHECK(!c.inOwnFleetCircle(3));  // 狭めたので外
}

TEST(rev20_setTune_fleet_circle_enlarged_during_flight_intercepts_missile) {
    // 円の外の敵分隊（旗艦から 150）に撃ったミサイルが、飛行中に円を広げると迎撃されて、分隊は無傷になる。
    // 比較対象（setTune しない）では当たる。
    Battle control = squadCircleScene(150.0);
    CHECK(control.fireMissile(0, 3));
    CHECK(ticksUntilMissileGone(control) > 0);
    int hit = 15000 - F(control, 3).ships;
    CHECK_EQ(hit, missileHp(100, 0));

    Battle b = squadCircleScene(150.0);
    CHECK(b.fireMissile(0, 3));
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK(aliveMissiles(b) == 1);
    WeaponTuning big = defaultWeaponTuning();
    big.fleetCircleRadius = 200;
    b.setTune(big);
    CHECK(ticksUntilMissileGone(b) > 0);
    CHECK_EQ(F(b, 3).ships, 15000);  // 迎撃された
}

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

TEST(rev20_setTune_missile_range_changes_firing) {
    Battle b = missileScene(1000.0);
    CHECK(!b.fireMissile(0, 3));  // 既定の射程 900 の外
    WeaponTuning t = defaultWeaponTuning();
    t.missileRange = 1100;
    b.setTune(t);
    int m0 = F(b, 0).missiles;
    CHECK(b.fireMissile(0, 3));
    CHECK_EQ(F(b, 0).missiles, m0 - 1);

    Battle c = missileScene(800.0);
    CHECK(c.isVisible(0, 3));
    WeaponTuning s = defaultWeaponTuning();
    s.missileRange = 700;
    c.setTune(s);
    CHECK(!c.fireMissile(0, 3));  // 縮めたので 800 は射程外
    CHECK_EQ(F(c, 0).missiles, m0);
    c.setTune(defaultWeaponTuning());
    CHECK(c.fireMissile(0, 3));
}

TEST(rev20_setTune_laser_range_and_missile_range_are_independent) {
    Battle b = laserScene(800.0);
    WeaponTuning t = defaultWeaponTuning();
    t.missileRange = 300;  // レーザーの射程には効かない
    b.setTune(t);
    CHECK(b.fireCannon(0, 1));
    Battle c = missileScene(800.0);
    WeaponTuning u = defaultWeaponTuning();
    u.laserRange = 300;  // ミサイルの射程には効かない
    c.setTune(u);
    CHECK(c.fireMissile(0, 3));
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

TEST(rev20_setTune_missile_speed_changes_flight_midway) {
    Battle control = missileScene(900.0);
    CHECK(control.fireMissile(0, 3));
    int base = ticksUntilMissileGone(control);
    CHECK(base > 60);

    Battle fast = missileScene(900.0);
    CHECK(fast.fireMissile(0, 3));
    for (int i = 0; i < 20; ++i) fast.tick();
    CHECK_EQ(aliveMissiles(fast), 1);
    WeaponTuning t = defaultWeaponTuning();
    t.missileSpeed = 400;
    fast.setTune(t);
    int rest = ticksUntilMissileGone(fast);
    CHECK(rest > 0);
    CHECK(20 + rest < base - 20);  // 残りを倍の速さで飛ぶので、ずっと早く着く

    Battle slow = missileScene(900.0);
    CHECK(slow.fireMissile(0, 3));
    for (int i = 0; i < 20; ++i) slow.tick();
    WeaponTuning u = defaultWeaponTuning();
    u.missileSpeed = 100;
    slow.setTune(u);
    int rest2 = ticksUntilMissileGone(slow);
    CHECK(rest2 > 0);
    CHECK(20 + rest2 > base + 20);  // 半分の速さなので、ずっと遅れる
}

TEST(rev20_setTune_missile_hit_radius_changes_when_missile_hits) {
    Battle control = missileScene(900.0);
    CHECK(control.fireMissile(0, 3));
    int base = ticksUntilMissileGone(control);
    CHECK(base > 0);

    Battle b = missileScene(900.0);
    CHECK(b.fireMissile(0, 3));
    for (int i = 0; i < 20; ++i) b.tick();
    WeaponTuning t = defaultWeaponTuning();
    t.missileHitRadius = 50;  // 当たり判定を広げると、手前で当たる
    b.setTune(t);
    int rest = ticksUntilMissileGone(b);
    CHECK(rest > 0);
    CHECK(20 + rest < base);
}

// ---- レーザー倍率・ミサイルの HP ----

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

TEST(rev20_setTune_laser_multiplier_changes_missile_hp_of_missiles_fired_after) {
    Battle b = squadCircleScene(600.0);  // 敵分隊は旗艦から 600 離れた円の外
    WeaponTuning t = defaultWeaponTuning();
    t.laserMultiplier = 5;
    b.setTune(t);
    CHECK(b.fireMissile(0, 3));
    CHECK(ticksUntilMissileGone(b) > 0);
    CHECK_EQ(15000 - F(b, 3).ships, missileHp(100, 0, 5));  // 100 × 5 × 2.0 = 1000
    CHECK_EQ(15000 - F(b, 3).ships, 1000);
}

TEST(rev20_setTune_does_not_remove_live_missiles) {
    Battle b = missileScene(900.0);
    CHECK(b.fireMissile(0, 3));
    for (int i = 0; i < 10; ++i) b.tick();
    int alive = aliveMissiles(b);
    CHECK_EQ(alive, 1);
    WeaponTuning t = defaultWeaponTuning();
    t.laserMultiplier = 50;
    t.fleetSearchMin = 500;
    t.fleetSearchMax = 500;
    b.setTune(t);
    CHECK_EQ(aliveMissiles(b), alive);
    CHECK(ticksUntilMissileGone(b) > 0);  // 変えても飛び続けて、最後に当たる
    CHECK(F(b, 3).ships < 1 || !F(b, 3).alive);
}
