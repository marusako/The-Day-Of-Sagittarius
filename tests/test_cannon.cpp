// 段階 16: ミサイルの発射間隔、レーザー（線方式）、runAutoFire。仕様は docs/plans/08-revision4.md の段階 16。
#include <vector>

#include "core/ai.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 味方（team 0）は攻撃 100・動かない、敵（team 1）は防御 0。味方旗艦 id 0 を敵旗艦 id 1 (1000,400) の
// 250 下 (2000,1050) に置く。見えていて、レーザーの射程（1800）にもミサイルの射程（1800）にも入っている。
// 発射間隔はテストごとに決める（makeConfig の既定は 0 = 間隔なし）。
Battle duel(int missileInterval = 0) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = missileInterval;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    return b;
}

// 段階 41: ミサイルは分隊しか撃てない。duel() に敵分隊 id 2 (2630,1030) と味方分隊 id 3 (2630,1220) を足す。
// どちらも相手側の旗艦から見え、自分側の旗艦の艦隊円（半径 100）の外にいる（迎撃されない）。
// ミサイルは (0, 2)（味方旗艦 → 敵分隊）、(1, 3)（敵旗艦 → 味方分隊）で撃つ。
constexpr int kEnemySquad = 2;
constexpr int kAllySquad = 3;
Battle duelSq(int missileInterval = 0) {
    Battle b = duel(missileInterval);
    CHECK(b.splitSquadron(1, 1));
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(kEnemySquad, Vec2{2630.0, 1030.0}));
    CHECK(b.warpFleet(kAllySquad, Vec2{2630.0, 1220.0}));
    return withShips(withShips(b, kEnemySquad, 15000), kAllySquad, 15000);  // 1 発目で沈まない大きさ（弾は 0 発のまま）
}

void tickN(Battle& b, int n) {
    for (int i = 0; i < n; ++i) b.tick();
}

bool vecNear(Vec2 a, double x, double y, double eps = 1e-6) { return near(a.x, x, eps) && near(a.y, y, eps); }

bool sameFleetState(const Fleet& a, const Fleet& b) {
    return a.id == b.id && a.ships == b.ships && near(a.pos.x, b.pos.x) && near(a.pos.y, b.pos.y) &&
           a.hasDest == b.hasDest && near(a.dest.x, b.dest.x) && near(a.dest.y, b.dest.y) &&
           a.speedLevel == b.speedLevel && a.missiles == b.missiles && a.alive == b.alive &&
           a.missileCooldown == b.missileCooldown && a.cannonCooldown == b.cannonCooldown;
}

int totalMissilesOf(const Battle& b, int team, int player) {
    int n = 0;
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == player) n += f.missiles;
    return n;
}
}  // namespace

// ---- tuning ----

TEST(cannon_tuning_constants) {
    CHECK(near(kLaserRange, 1800.0));
    CHECK_EQ(kLaserBaseDamage, 100);
    CHECK_EQ(kCannonIntervalTicks, 8);
    CHECK_EQ(kDefaultMissileIntervalTicks, 60);
}

// ---- laserDamage ----

TEST(laserDamage_values) {
    CHECK_EQ(laserDamage(0, 0), kLaserBaseDamage);
    CHECK_EQ(laserDamage(50, 0), kLaserBaseDamage * 2);
    CHECK_EQ(laserDamage(100, 0), kLaserBaseDamage * 3);
    CHECK_EQ(laserDamage(34, 33), kLaserBaseDamage * 84 / 83);  // 整数計算（切り捨て）
    CHECK_EQ(laserDamage(0, 100), kLaserBaseDamage * 50 / 150);
    CHECK_EQ(laserDamage(100, 50), kLaserBaseDamage * 150 / 100);
}

TEST(laserDamage_monotone_and_at_least_one) {
    for (int a = 0; a < 100; ++a) CHECK(laserDamage(a + 1, 33) >= laserDamage(a, 33));
    CHECK(laserDamage(100, 33) > laserDamage(0, 33));
    for (int d = 0; d < 100; ++d) CHECK(laserDamage(33, d + 1) <= laserDamage(33, d));
    CHECK(laserDamage(33, 100) < laserDamage(33, 0));
    for (int a = 0; a <= 100; a += 10)
        for (int d = 0; d <= 100; d += 10) CHECK(laserDamage(a, d) >= 1);
}

// ---- ミサイルの発射間隔 ----

TEST(missileInterval_config_default_and_fleet_initial_cooldowns) {
    BattleConfig c;
    CHECK_EQ(c.missileIntervalTicks, kDefaultMissileIntervalTicks);
    Battle b(c);
    for (const Fleet& f : b.fleets()) {
        CHECK_EQ(f.missileCooldown, 0);
        CHECK_EQ(f.cannonCooldown, 0);
    }
    for (const Fleet& f : b.fleets()) CHECK_EQ(f.beamTarget, -1);
}

TEST(missileCooldown_blocks_second_shot_until_interval_has_passed) {
    Battle b = duelSq(60);
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    int ammo = F(b, 0).missiles;
    size_t n = b.missiles().size();
    CHECK(!b.fireMissile(0, kEnemySquad));  // 失敗は何も変えない
    CHECK_EQ(F(b, 0).missiles, ammo);
    CHECK_EQ(b.missiles().size(), n);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    tickN(b, 59);
    CHECK_EQ(F(b, 0).missileCooldown, 1);
    CHECK(!b.fireMissile(0, kEnemySquad));
    b.tick();
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
}

TEST(missileCooldown_counts_down_one_per_tick_and_stops_at_zero) {
    Battle b = duelSq(5);
    CHECK(b.fireMissile(0, kEnemySquad));
    for (int expect = 4; expect >= 0; --expect) {
        b.tick();
        CHECK_EQ(F(b, 0).missileCooldown, expect);
    }
    tickN(b, 10);
    CHECK_EQ(F(b, 0).missileCooldown, 0);  // 負にならない
}

TEST(missileInterval_zero_or_negative_means_no_interval) {
    for (int interval : {0, -1, -100}) {
        Battle b = duelSq(interval);
        CHECK(b.fireMissile(0, kEnemySquad));
        CHECK_EQ(F(b, 0).missileCooldown, 0);
        CHECK(b.fireMissile(0, kEnemySquad));
        CHECK(b.fireMissile(0, kEnemySquad));
        CHECK_EQ(F(b, 0).missiles, 20 - 3);
    }
}

TEST(missileCooldown_is_per_fleet) {
    Battle b = duelSq(60);
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK(!b.fireMissile(0, kEnemySquad));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK(b.fireMissile(1, kAllySquad));  // 敵側の旗艦は自分のクールタイムで撃てる
    CHECK_EQ(F(b, 1).missileCooldown, 60);
}

TEST(missileCooldown_not_set_when_firing_fails_for_other_reasons) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    b.fireMissile(0, 2);  // 遠くて見えない（既定のこの設定は間隔 0）
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = 60;
    Battle d(c);
    CHECK(d.splitSquadron(1, 1));
    CHECK(d.warpFleet(2, Vec2{2630.0, 1030.0}));
    CHECK(!d.fireMissile(0, 2));
    CHECK_EQ(F(d, 0).missileCooldown, 0);
    CHECK(!d.fireMissile(0, 1));  // 旗艦へは撃てない（段階 41）。失敗はクールタイムを動かさない
    CHECK_EQ(F(d, 0).missileCooldown, 0);
    CHECK(d.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(d.fireMissile(0, 2));  // 失敗のあとでも撃てる
}

TEST(missileCooldown_other_team_has_its_own_cooldown) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
    c.missileIntervalTicks = 60;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 3
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    CHECK(b.warpFleet(3, Vec2{2630.0, 1220.0}));
    CHECK(b.fireMissile(0, 2));
    CHECK(b.fireMissile(1, 3));
    CHECK(!b.fireMissile(0, 2));
    CHECK(!b.fireMissile(1, 3));
}

// ---- fireCannon（線方式）----
// duel(): 味方 id 0（攻撃 100）が敵旗艦 id 1（防御 0）の 250 下。1 回のダメージは laserDamage(100, 0) = 300。

TEST(fireCannon_success_connects_beam_hits_once_and_sets_cooldown) {
    Battle b = duel();
    CHECK_EQ(F(b, 0).beamTarget, -1);  // 既定
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));  // その場で 1 回
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 1).beamTarget, -1);  // 相手は撃っていない
}

TEST(fireCannon_zero_distance_still_hits) {
    Battle b = duel();
    CHECK(b.warpFleet(1, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));
}

TEST(fireCannon_does_not_consume_missiles_and_works_with_zero_missiles) {
    Battle b = duelSq();
    int before = F(b, 0).missiles;
    for (int i = 0; i < before; ++i) CHECK(b.fireMissile(0, kEnemySquad));
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK(b.fireCannon(0, 1));  // 弾切れでもレーザーは撃てる
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK_EQ(F(b, 0).beamTarget, 1);
}

TEST(fireCannon_cooldown_blocks_until_beam_is_cut_and_8_ticks_have_passed) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(!b.fireCannon(0, 1));
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));  // 失敗は何も変えない
    tickN(b, kCannonIntervalTicks - 1);
    CHECK_EQ(F(b, 0).cannonCooldown, 1);
    CHECK(!b.fireCannon(0, 1));
    b.stopCannon(0);
    b.tick();
    CHECK_EQ(F(b, 0).cannonCooldown, 0);
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));  // 切ったので 2 回目は無い
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 1).ships, 15000 - 2 * laserDamage(100, 0));
    b.stopCannon(0);
    tickN(b, 100);
    CHECK_EQ(F(b, 0).cannonCooldown, 0);  // 負にならない
}

TEST(fireCannon_cooldown_is_independent_of_missile_cooldown) {
    Battle b = duelSq(60);
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    b.stopCannon(0);
    tickN(b, kCannonIntervalTicks);
    CHECK(b.fireCannon(0, 1));  // レーザーだけ先に回復
    CHECK(!b.fireMissile(0, kEnemySquad));
}

TEST(fireCannon_range_boundary_1800_inclusive) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.enemyCheat = true;  // 敵側から味方が見える（距離に依らず）
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 2800.0}));  // 距離 1800
    CHECK(b.fireCannon(1, 0));
    CHECK_EQ(F(b, 1).beamTarget, 0);
    CHECK_EQ(F(b, 0).ships, 15000 - laserDamage(0, 0));
    Battle d(c);
    CHECK(d.warpFleet(0, Vec2{2500.0, 2801.0}));  // 距離 1801
    CHECK(d.isVisible(1, 0));
    CHECK(!d.fireCannon(1, 0));
    CHECK_EQ(F(d, 1).beamTarget, -1);
    CHECK_EQ(F(d, 0).ships, 15000);
    CHECK_EQ(F(d, 1).cannonCooldown, 0);
}

TEST(fireCannon_requires_visibility_and_changes_nothing_on_failure) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1500.0}));  // 距離 500（射程内）だが見えない（索敵 300）
    CHECK(!b.isVisible(0, 1));
    Fleet f0 = F(b, 0), f1 = F(b, 1);
    CHECK(!b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK(sameFleetState(f0, F(b, 0)));
    CHECK(sameFleetState(f1, F(b, 1)));
}

TEST(fireCannon_rejects_friendly_self_unknown_and_dead) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 1));  // id 2（味方）
    CHECK(!b.fireCannon(0, 2));   // 味方
    CHECK(!b.fireCannon(0, 0));   // 自分
    CHECK(!b.fireCannon(0, 99));
    CHECK(!b.fireCannon(0, -1));
    CHECK(!b.fireCannon(99, 1));
    CHECK(!b.fireCannon(-1, 1));
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(F(b, 0).cannonCooldown, 0);
    CHECK_EQ(F(b, 1).ships, 15000);
}

TEST(fireCannon_dead_shooter_or_target_is_rejected) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 1200.0}));
    CHECK(b.fireMissile(0, 2));
    runSeconds(b, 3.0);  // attack 100・防御 0 の 1 発 = 900 で分隊 500 隻は沈む
    CHECK(!F(b, 2).alive);
    CHECK(!b.fireCannon(0, 2));  // 死んだ目標
    CHECK(!b.fireCannon(2, 0));  // 死んだ射手
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

TEST(fireCannon_squadron_cannot_fire) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2（撃てない）
    CHECK(!b.fireCannon(2, 1));
    CHECK_EQ(F(b, 2).beamTarget, -1);
    CHECK_EQ(F(b, 1).ships, 15000);
}

// ---- tick と線 ----

TEST(beam_hits_every_8_ticks_with_the_same_damage) {
    Battle b = duel();
    const int dmg = laserDamage(100, 0);
    CHECK(b.fireCannon(0, 1));
    for (int k = 1; k <= 5; ++k) {
        tickN(b, kCannonIntervalTicks - 1);
        CHECK_EQ(F(b, 1).ships, 15000 - k * dmg);  // 8 tick 目の直前まで増えない
        CHECK_EQ(F(b, 0).beamTarget, 1);
        b.tick();
        CHECK_EQ(F(b, 1).ships, 15000 - (k + 1) * dmg);  // 8 tick ごとにちょうど 1 回
    }
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(beam_continues_without_any_further_calls) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    tickN(b, kCannonIntervalTicks * 10);
    CHECK_EQ(F(b, 1).ships, 15000 - 11 * laserDamage(100, 0));
}

TEST(beam_damage_uses_attacker_attack_and_victim_defense) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{50, 50, 0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    tickN(b, kCannonIntervalTicks);
    CHECK_EQ(F(b, 1).ships, 15000 - 2 * laserDamage(100, 50));
    CHECK_EQ(laserDamage(100, 50), kLaserBaseDamage * 150 / 100);
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(beam_from_enemy_team_hits_ally) {
    Battle b(fastConfig());  // 味方 speed 100（防御 0）、敵は防御 100・攻撃 0
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(1, 0));
    CHECK_EQ(F(b, 1).beamTarget, 0);
    tickN(b, kCannonIntervalTicks);
    CHECK_EQ(F(b, 0).ships, 15000 - 2 * laserDamage(0, 0));
}

TEST(beam_never_misses_a_moving_target_that_stays_visible_and_in_range) {
    Battle b = duel();
    const int dmg = laserDamage(100, 0);
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{2700.0, 1100.0}));  // 射線から外れる（距離 250、視界内）
    tickN(b, kCannonIntervalTicks);
    CHECK_EQ(F(b, 1).ships, 15000 - 2 * dmg);
    CHECK(b.warpFleet(1, Vec2{2300.0, 1100.0}));
    tickN(b, kCannonIntervalTicks);
    CHECK_EQ(F(b, 1).ships, 15000 - 3 * dmg);
    CHECK_EQ(F(b, 0).beamTarget, 1);
}

TEST(beam_only_hits_its_target_not_fleets_near_the_line) {
    Battle b = duel();
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(2, Vec2{2500.0, 1150.0}));  // 線の真ん中
    CHECK(b.fireCannon(0, 1));
    tickN(b, 30);
    CHECK(F(b, 2).alive);
    CHECK_EQ(F(b, 2).ships, 1);
    CHECK(F(b, 1).ships < 15000);
}

TEST(beam_is_cut_when_target_leaves_range) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.enemyCheat = true;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1800.0}));  // 距離 800
    CHECK(b.fireCannon(1, 0));
    CHECK(b.warpFleet(0, Vec2{2500.0, 2801.0}));  // 距離 1801（見えてはいる）
    CHECK(b.isVisible(1, 0));
    tickN(b, kCannonIntervalTicks);
    CHECK_EQ(F(b, 1).beamTarget, -1);
    CHECK_EQ(F(b, 0).ships, 15000 - laserDamage(0, 0));  // 最初の 1 回だけ
    tickN(b, 40);
    CHECK_EQ(F(b, 0).ships, 15000 - laserDamage(0, 0));
}

TEST(beam_is_cut_when_target_becomes_invisible) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{2500.0, 949.0}));  // 距離 301（索敵 300 の外）
    CHECK(!b.isVisible(0, 1));
    tickN(b, kCannonIntervalTicks);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));
    // 見える位置に戻っても自動ではつながらない
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    tickN(b, 40);
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

TEST(beam_is_cut_when_target_dies_and_ships_never_go_negative) {
    // 段階 41: レーザーは旗艦だけ撃つので、敵旗艦を 100 隻にして 1 回（300）で沈める。
    Battle b = withShips(duel(), 1, 100);
    CHECK(b.fireCannon(0, 1));  // 1 回で沈む
    CHECK(!F(b, 1).alive);
    CHECK_EQ(F(b, 1).ships, 0);
    tickN(b, kCannonIntervalTicks * 3);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(F(b, 1).ships, 0);
}

TEST(beam_stops_when_the_shooter_is_dead) {
    Battle a = duel();
    CHECK(a.fireCannon(0, 1));
    BattleSnapshot s = a.snapshot();
    s.fleets[0].alive = false;
    s.fleets[0].ships = 0;
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, b));
    int before = F(b, 1).ships;
    tickN(b, kCannonIntervalTicks * 3);
    CHECK_EQ(F(b, 1).ships, before);
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

TEST(beam_kills_flagship_and_decides_winner_without_negative_ships) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 60 * kCannonIntervalTicks && F(b, 1).alive; ++i) b.tick();
    CHECK(!F(b, 1).alive);
    CHECK_EQ(F(b, 1).ships, 0);
    CHECK_EQ(b.winner(), 0);
    tickN(b, kCannonIntervalTicks * 3);
    CHECK_EQ(F(b, 1).ships, 0);
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

// ---- stopCannon ----

TEST(stopCannon_cuts_the_beam_and_keeps_the_cooldown_running) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    tickN(b, 3);
    b.stopCannon(0);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    tickN(b, 100);
    CHECK_EQ(F(b, 1).ships, 15000 - laserDamage(100, 0));  // 以後ダメージなし
    CHECK_EQ(F(b, 0).cannonCooldown, 0);
}

TEST(stopCannon_is_harmless_without_a_beam_or_with_bad_ids) {
    Battle b = duel();
    std::vector<Fleet> before = b.fleets();
    b.stopCannon(0);
    b.stopCannon(1);
    b.stopCannon(-1);
    b.stopCannon(99);
    CHECK_EQ(b.fleets().size(), before.size());
    for (size_t i = 0; i < before.size(); ++i) CHECK(sameFleetState(before[i], b.fleets()[i]));
    CHECK(b.fireCannon(0, 1));  // 切った後でも撃てる
}

TEST(stopCannon_cuts_only_the_given_fleets_beam) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.enemyCheat = true;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK(b.fireCannon(1, 0));
    b.stopCannon(0);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(F(b, 1).beamTarget, 0);
}

// ---- snapshot ----

TEST(beam_snapshot_keeps_beamTarget_cooldowns_and_config) {
    Battle b = duelSq(45);
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK(b.fireCannon(0, 1));
    tickN(b, 2);
    BattleSnapshot s = b.snapshot();
    CHECK_EQ(s.fleets[0].beamTarget, 1);
    CHECK_EQ(s.fleets[1].beamTarget, -1);
    CHECK_EQ(s.config.missileIntervalTicks, 45);
    CHECK_EQ(s.fleets[0].missileCooldown, 43);
    CHECK_EQ(s.fleets[0].cannonCooldown, kCannonIntervalTicks - 2);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK_EQ(F(r, 0).beamTarget, 1);
    CHECK_EQ(F(r, 0).missileCooldown, 43);
    CHECK_EQ(F(r, 0).cannonCooldown, kCannonIntervalTicks - 2);
    CHECK_EQ(r.snapshot().config.missileIntervalTicks, 45);
    tickN(b, 30);
    tickN(r, 30);
    CHECK_EQ(F(r, 1).ships, F(b, 1).ships);
    CHECK_EQ(F(r, 0).beamTarget, F(b, 0).beamTarget);
}

// ---- runAutoFire ----

TEST(autoFire_fires_one_missile_per_fleet_in_range_and_does_not_move) {
    Battle b = duelSq(60);
    CHECK(b.setDestination(0, Vec2{2000.0, 1900.0}));
    CHECK(b.setSpeed(0, 3));
    CHECK(b.setDestination(kAllySquad, Vec2{2200.0, 1300.0}));
    CHECK(!b.setSpeed(kAllySquad, 1));  // 分隊の速度は変えられない
    Fleet f0 = F(b, 0), f2 = F(b, kAllySquad), e = F(b, 1);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, f0.missiles - 1);
    CHECK_EQ(F(b, kAllySquad).missiles, f2.missiles);  // 分隊は撃たない
    CHECK_EQ(aliveMissiles(b), 1);
    for (const Missile& m : b.missiles()) {
        CHECK_EQ(m.team, 0);
        CHECK_EQ(m.targetFleetId, kEnemySquad);
    }
    // 目的地・速度・位置は変えない
    CHECK(F(b, 0).hasDest == f0.hasDest);
    CHECK(near(F(b, 0).dest.x, f0.dest.x) && near(F(b, 0).dest.y, f0.dest.y));
    CHECK_EQ(F(b, 0).speedLevel, 3);
    CHECK(near(F(b, 0).pos.x, f0.pos.x) && near(F(b, 0).pos.y, f0.pos.y));
    CHECK(F(b, kAllySquad).hasDest == f2.hasDest);
    CHECK(near(F(b, kAllySquad).dest.x, f2.dest.x) && near(F(b, kAllySquad).dest.y, f2.dest.y));
    CHECK_EQ(F(b, kAllySquad).speedLevel, 4);  // 目的地ありの分隊は 4
    // 敵側は触らない
    CHECK_EQ(F(b, 1).missiles, e.missiles);
    CHECK_EQ(F(b, 1).missileCooldown, e.missileCooldown);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK_EQ(b.fleets().size(), 4u);  // 分隊の切り出しなどはしない
}

TEST(autoFire_respects_cooldown) {
    Battle b = duelSq(60);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 19);
    runAutoFire(b, 0, 1);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 19);
    tickN(b, 59);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 19);
    b.tick();
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 18);
}

TEST(autoFire_without_interval_fires_every_call) {
    Battle b = duelSq(0);
    for (int i = 0; i < 5; ++i) runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 15);
}

TEST(autoFire_out_of_ammo_does_nothing_and_never_goes_negative) {
    Battle b = duelSq(0);
    for (int i = 0; i < 40; ++i) runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 0);
    size_t n = b.missiles().size();
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK_EQ(b.missiles().size(), n);
}

TEST(autoFire_no_visible_enemy_does_nothing) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    std::vector<Fleet> before = b.fleets();
    runAutoFire(b, 0, 1);
    CHECK_EQ(b.fleets().size(), before.size());
    for (size_t i = 0; i < before.size(); ++i) CHECK(sameFleetState(before[i], b.fleets()[i]));
    CHECK(b.missiles().empty());
}

TEST(autoFire_fleet_beyond_missile_range_does_not_fire_and_squadrons_never_fire) {
    // 敵旗艦は (2000,800)。分隊 id 2 は 250、分隊 id 3 は 600、旗艦 id 0 は 1000 離れている。
    // 敵は味方の分隊の視界で見えるが、旗艦はミサイルを敵旗艦へ撃てず（段階 41: ミサイルは分隊だけ）、分隊は撃てない。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK(b.warpFleet(2, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(3, Vec2{2500.0, 1600.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 2000.0}));
    CHECK(b.isVisible(0, 1));
    int m0 = F(b, 0).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, m0);
    CHECK_EQ(F(b, 2).missiles, 0);
    CHECK_EQ(F(b, 3).missiles, 0);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(autoFire_flagship_fires_at_visible_squadron_and_squadrons_never_fire) {
    // 段階 41: ミサイルは分隊だけを撃つ。敵分隊 id 2 を (2500,1300) に置く。味方旗艦 id 0 は (2500,2000)（700 先）で、
    // 味方分隊 id 3 (2500,1500) が見ている。旗艦が撃ち、分隊は撃たない。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 3
    CHECK(b.warpFleet(2, Vec2{2500.0, 1300.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 2000.0}));
    CHECK(b.warpFleet(3, Vec2{2500.0, 1500.0}));
    int m0 = F(b, 0).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, m0 - 1);
    CHECK_EQ(F(b, 3).missiles, 0);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(autoFire_flagship_never_fires_missile_at_enemy_flagship) {
    Battle b = duel(0);
    int m0 = F(b, 0).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, m0);
    CHECK_EQ(aliveMissiles(b), 0);
}

namespace {
// 3 対 3。味方 id 0..2（player 1..3）、敵 id 3..5。味方 player 1 の分隊 id 6 を (1000,2000) に置く（分隊は撃てない）。
// 大将 = 敵 player 1 の旗艦 id 3。旗艦 = id 4, 5。
Battle threeVsThreeWithSquad() {
    Battle b(makeConfig(3, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(0, 1));  // id 6（2 発）
    CHECK(b.warpFleet(6, Vec2{2500.0, 2600.0}));
    return b;
}
}  // namespace

TEST(autoFire_squadron_never_fires_even_with_enemy_leader_in_view) {
    Battle b = threeVsThreeWithSquad();
    CHECK(b.warpFleet(3, Vec2{2500.0, 2890.0}));
    CHECK(b.warpFleet(4, Vec2{2500.0, 2700.0}));
    CHECK(b.warpFleet(5, Vec2{2500.0, 2800.0}));
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 6).missiles, 0);
    for (const Missile& m : b.missiles()) CHECK(m.alive);
}

TEST(autoFire_touches_only_given_team_and_player_and_skips_dead) {
    Battle b = threeVsThreeWithSquad();
    CHECK(b.warpFleet(4, Vec2{2500.0, 2700.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 2600.0}));  // 味方 player 2 の旗艦も撃てる位置へ
    std::vector<Fleet> before = b.fleets();
    runAutoFire(b, 0, 1);  // player 1 だけ
    for (const Fleet& f : before) {
        if (f.team == 0 && f.player == 1) continue;
        CHECK(sameFleetState(f, F(b, f.id)));
    }
    CHECK_EQ(totalMissilesOf(b, 0, 2), totalMissilesOf(Battle(makeConfig(3, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0})), 0, 2));
    CHECK_EQ(F(b, 6).missiles, 0);
}

TEST(autoFire_nonexistent_team_or_player_does_nothing) {
    Battle b = duel(0);
    std::vector<Fleet> before = b.fleets();
    runAutoFire(b, 0, 3);
    runAutoFire(b, 1, 0);
    runAutoFire(b, 2, 1);
    runAutoFire(b, -1, 1);
    CHECK_EQ(b.fleets().size(), before.size());
    for (size_t i = 0; i < before.size(); ++i) CHECK(sameFleetState(before[i], b.fleets()[i]));
    CHECK(b.missiles().empty());
}

TEST(autoFire_enemy_team_can_be_driven_too) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2（敵旗艦から見える。味方旗艦の艦隊円の外）
    CHECK(b.warpFleet(2, Vec2{2630.0, 1220.0}));
    runAutoFire(b, 1, 1);
    CHECK_EQ(F(b, 1).missiles, 19);
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK_EQ(b.missiles().back().team, 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}
