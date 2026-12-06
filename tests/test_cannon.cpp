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
// 250 下 (2000,1050) に置く。見えていて、レーザーの射程（900）にもミサイルの射程（900）にも入っている。
// 発射間隔はテストごとに決める（makeConfig の既定は 0 = 間隔なし）。
Battle duel(int missileInterval = 0, StatusAllocation a0 = StatusAllocation{0, 0, 100}, StatusAllocation a1 = StatusAllocation{100, 0, 0}) {
    BattleConfig c = makeConfig(1, a0, a1);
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
Battle duelSq(int missileInterval = 0, StatusAllocation a0 = StatusAllocation{0, 0, 100}, StatusAllocation a1 = StatusAllocation{100, 0, 0}) {
    Battle b = duel(missileInterval, a0, a1);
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
           a.missileCooldown == b.missileCooldown && a.beamCarry == b.beamCarry;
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
    CHECK(near(kLaserRange, 900.0));
    CHECK_EQ(kDefaultLaserMultiplier, 10);  // レーザー火力の整数倍
    CHECK_EQ(kDefaultMissileIntervalTicks, 60);
}

// ---- レーザーの毎秒火力（配分で増減する）----

namespace {
// 攻撃側（味方 id 0）の攻撃が atk、受ける側（敵旗艦 id 1）の防御が def の 1 対 1。250 離れて見えている。
Battle allocDuel(int atk, int def) {
    BattleConfig c = makeConfig(1, StatusAllocation{100 - atk, 0, atk}, StatusAllocation{100 - def, def, 0});
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    return b;
}
}  // namespace

TEST(laser_30_ticks_take_the_per_second_damage_by_allocation) {
    struct Case { int atk, def, expect; };
    // 毎 tick 攻撃 × 10 × (200−防御) / 200 を整数割り算し、端数は繰り越す。30 tick でほぼ毎秒の値。
    // (100,100) は毎秒 500。(34,33) は 34×10×167/200 = 283（切り捨て）。
    for (Case k : {Case{0, 0, 0}, Case{50, 0, 500}, Case{100, 0, 1000}, Case{0, 100, 0}, Case{100, 50, 750}, Case{100, 100, 500},
                   Case{34, 33, 283}, Case{20, 0, 200}}) {
        Battle b = allocDuel(k.atk, k.def);
        CHECK(b.fireCannon(0, 1));
        tickN(b, 30);
        CHECK_EQ(15000 - F(b, 1).ships, k.expect);
        CHECK_EQ(15000 - F(b, 1).ships, beamLoss(k.atk, k.def, 30));  // 自前の式とも一致
        CHECK_EQ(F(b, 0).ships, 15000);
    }
}

TEST(laser_with_zero_attack_does_no_damage) {
    for (int def : {0, 50, 100}) {
        Battle b = allocDuel(0, def);
        CHECK(b.fireCannon(0, 1));
        tickN(b, 90);
        CHECK_EQ(F(b, 1).ships, 15000);
    }
}

TEST(laser_30_ticks_at_initial_allocation_is_283) {
    Battle b = allocDuel(34, 33);
    CHECK(b.fireCannon(0, 1));
    tickN(b, 30);
    CHECK_EQ(15000 - F(b, 1).ships, 283);  // laserPerSecond(34, 33, 10) = 283
}

TEST(laser_damage_increases_with_attack_and_decreases_with_defense) {
    int prev = -1;
    for (int atk : {0, 20, 40, 60, 80, 100}) {
        Battle b = allocDuel(atk, 33);
        CHECK(b.fireCannon(0, 1));
        tickN(b, 30);
        int lost = 15000 - F(b, 1).ships;
        CHECK(lost > prev);
        prev = lost;
    }
    prev = 1 << 30;
    for (int def : {0, 20, 40, 60, 80, 100}) {
        Battle b = allocDuel(33, def);
        CHECK(b.fireCannon(0, 1));
        tickN(b, 30);
        int lost = 15000 - F(b, 1).ships;
        CHECK(lost < prev);
        CHECK(lost >= 1);
        prev = lost;
    }
}

// ---- ミサイルの発射間隔 ----

TEST(missileInterval_config_default_and_fleet_initial_cooldowns) {
    BattleConfig c;
    CHECK_EQ(c.missileIntervalTicks, kDefaultMissileIntervalTicks);
    Battle b(c);
    for (const Fleet& f : b.fleets()) {
        CHECK_EQ(f.missileCooldown, 0);
        CHECK_EQ(f.beamCarry, 0);
    }
    for (const Fleet& f : b.fleets()) CHECK_EQ(f.beamTarget, -1);
}

TEST(missileCooldown_blocks_second_shot_until_interval_has_passed) {
    Battle b = duelSq(60);
    CHECK(b.splitSquadron(1, 1));  // 1 発目で目標が沈むので、次の目標 id 4
    CHECK(b.warpFleet(4, Vec2{2370.0, 1030.0}));
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    int ammo = F(b, 0).missiles;
    size_t n = b.missiles().size();
    CHECK(!b.fireMissile(0, 4));  // 失敗は何も変えない
    CHECK_EQ(F(b, 0).missiles, ammo);
    CHECK_EQ(b.missiles().size(), n);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    tickN(b, 59);
    CHECK_EQ(F(b, 0).missileCooldown, 1);
    CHECK(!b.fireMissile(0, 4));
    b.tick();
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    CHECK(b.fireMissile(0, 4));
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
// duel(): 味方 id 0（攻撃 100）が敵旗艦 id 1（防御 0）の 250 下。毎秒の火力は laserPerSecond(100, 0, 10) = 1000。
// fireCannon は線をつなぐだけで、ダメージは次の tick から入る。

TEST(fireCannon_success_connects_beam_without_instant_damage) {
    Battle b = duel();
    CHECK_EQ(F(b, 0).beamTarget, -1);  // 既定
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(F(b, 1).ships, 15000);  // その場ではダメージなし
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 1).beamTarget, -1);  // 相手は撃っていない
    b.tick();
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 1));  // 次の tick から
}

TEST(fireCannon_zero_distance_still_hits_from_next_tick) {
    Battle b = duel();
    CHECK(b.warpFleet(1, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 1).ships, 15000);
    b.tick();
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 1));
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

TEST(fireCannon_has_no_cooldown_and_can_be_called_repeatedly) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(b.fireCannon(0, 1));  // つながっている最中でも、続けて呼べる
    CHECK_EQ(F(b, 1).ships, 15000);  // 失敗も二重のダメージも無い
    CHECK_EQ(F(b, 0).beamTarget, 1);
    tickN(b, 3);
    b.stopCannon(0);
    CHECK(b.fireCannon(0, 1));  // 切った直後でも待たずに撃てる
    CHECK_EQ(F(b, 0).beamTarget, 1);
    b.stopCannon(0);
    b.stopCannon(0);
    CHECK(b.fireCannon(0, 1));
}

TEST(fireCannon_is_independent_of_missile_cooldown) {
    Battle b = duelSq(60);
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK(!b.fireMissile(0, kEnemySquad));  // ミサイルは間隔で止まる
    CHECK(b.fireCannon(0, 1));              // レーザーは止まらない
}

TEST(fireCannon_range_boundary_900_inclusive) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});  // 撃つ敵も攻撃 100
    c.enemyCheat = true;  // 敵側から味方が見える（距離に依らず）
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1900.0}));  // 距離 900
    CHECK(b.fireCannon(1, 0));
    CHECK_EQ(F(b, 1).beamTarget, 0);
    tickN(b, 30);
    CHECK_EQ(F(b, 0).ships, 15000 - beamLoss(100, 0, 30));
    Battle d(c);
    CHECK(d.warpFleet(0, Vec2{2500.0, 1901.0}));  // 距離 901
    CHECK(d.isVisible(1, 0));
    CHECK(!d.fireCannon(1, 0));
    CHECK_EQ(F(d, 1).beamTarget, -1);
    CHECK_EQ(F(d, 0).ships, 15000);
    tickN(d, 30);
    CHECK_EQ(F(d, 0).ships, 15000);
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
    CHECK_EQ(F(b, 0).beamCarry, 0);
    CHECK_EQ(F(b, 1).ships, 15000);
}

TEST(fireCannon_dead_shooter_or_target_is_rejected) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 1200.0}));
    CHECK(b.warpFleet(1, Vec2{1500.0, 1000.0}));  // 敵分隊を安全圏の外にする
    CHECK(b.fireMissile(0, 2));
    runSeconds(b, 3.0);  // attack 100・防御 0 の 1 発 = 2250 で分隊 500 隻は沈む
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

TEST(beam_damage_accumulates_every_tick_with_integer_carry) {
    Battle b = allocDuel(34, 33);  // 毎秒 283。1 tick の累計 = 9, 18, 28, 37 ...（端数 13, 26, 9, 22 を繰り越す）
    CHECK(b.fireCannon(0, 1));
    int expect[] = {9, 18, 28, 37};
    for (int k = 0; k < 4; ++k) {
        b.tick();
        CHECK_EQ(15000 - F(b, 1).ships, expect[k]);
    }
    for (int k = 5; k <= 90; ++k) {
        b.tick();
        CHECK_EQ(15000 - F(b, 1).ships, beamLoss(34, 33, k));
        CHECK_EQ(F(b, 0).beamTarget, 1);
    }
    CHECK_EQ(15000 - F(b, 1).ships, 3 * 283);  // 30 tick ごとにちょうど 283
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(beam_carry_is_deterministic_remainder_of_ticks_per_second) {
    Battle b = allocDuel(34, 33);  // 毎秒 283
    CHECK_EQ(F(b, 0).beamCarry, 0);
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamCarry, 0);  // つないだだけでは動かない
    b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 9);  // 283 / 30 = 9 余り 13
    CHECK_EQ(F(b, 0).beamCarry, 13);
    b.tick();
    CHECK_EQ(15000 - F(b, 1).ships, 18);  // 296 / 30 = 9 余り 26
    CHECK_EQ(F(b, 0).beamCarry, 26);
    tickN(b, 28);
    CHECK_EQ(15000 - F(b, 1).ships, 283);
    CHECK_EQ(F(b, 0).beamCarry, 0);  // 283 × 30 は 30 で割り切れる
    // 同じ入力なら同じ結果
    Battle c = allocDuel(34, 33);
    CHECK(c.fireCannon(0, 1));
    tickN(c, 30);
    CHECK_EQ(F(c, 1).ships, F(b, 1).ships);
    CHECK_EQ(F(c, 0).beamCarry, F(b, 0).beamCarry);
}

TEST(beam_continues_without_any_further_calls) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    tickN(b, 80);
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 80));
}

TEST(beam_damage_uses_attacker_attack_and_victim_defense) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{50, 50, 0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    tickN(b, 30);
    CHECK_EQ(F(b, 1).ships, 15000 - 750);  // 毎秒 100 × 10 × (200 − 50) / 200 = 750
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(beam_from_enemy_team_hits_ally) {
    // 味方 speed 100（防御 0・攻撃 0）、敵は攻撃 100
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 0, 100}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(1, 0));
    CHECK_EQ(F(b, 1).beamTarget, 0);
    tickN(b, 30);
    CHECK_EQ(F(b, 0).ships, 15000 - 1000);
}

TEST(beam_never_misses_a_moving_target_that_stays_visible_and_in_range) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{2700.0, 1100.0}));  // 射線から外れる（距離 250、視界内）
    tickN(b, 8);
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 8));
    CHECK(b.warpFleet(1, Vec2{2300.0, 1100.0}));
    tickN(b, 8);
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 16));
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
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});  // 撃つ敵も攻撃 100
    c.enemyCheat = true;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1500.0}));  // 距離 500
    CHECK(b.fireCannon(1, 0));
    tickN(b, 10);
    CHECK_EQ(F(b, 0).ships, 15000 - beamLoss(100, 0, 10));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1901.0}));  // 距離 901（見えてはいる）
    CHECK(b.isVisible(1, 0));
    tickN(b, 2);
    CHECK_EQ(F(b, 1).beamTarget, -1);
    const int after = F(b, 0).ships;
    CHECK(after >= 15000 - beamLoss(100, 0, 12));  // 切れた tick で止まる（増えない）
    tickN(b, 60);
    CHECK_EQ(F(b, 0).ships, after);
}

TEST(beam_is_cut_when_target_becomes_invisible) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    tickN(b, 10);
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 10));
    CHECK(b.warpFleet(1, Vec2{2500.0, 949.0}));  // 距離 301（索敵 300 の外）
    CHECK(!b.isVisible(0, 1));
    tickN(b, 2);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    const int after = F(b, 1).ships;
    CHECK(after >= 15000 - beamLoss(100, 0, 12));
    // 見える位置に戻っても自動ではつながらない
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    tickN(b, 60);
    CHECK_EQ(F(b, 1).ships, after);
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

TEST(beam_is_cut_when_target_dies_and_ships_never_go_negative) {
    // 段階 41: レーザーは旗艦だけ撃つので、敵旗艦を 100 隻にする。毎 tick 37〜38 で 3 tick 目に沈む。
    Battle b = withShips(duel(), 1, 100);
    CHECK(b.fireCannon(0, 1));
    CHECK(F(b, 1).alive);  // つないだだけでは減らない
    tickN(b, 3);
    CHECK(!F(b, 1).alive);
    CHECK_EQ(F(b, 1).ships, 0);
    tickN(b, 90);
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
    tickN(b, 90);
    CHECK_EQ(F(b, 1).ships, before);
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

TEST(beam_kills_flagship_and_decides_winner_without_negative_ships) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 60 * kTicksPerSec && F(b, 1).alive; ++i) b.tick();
    CHECK(!F(b, 1).alive);
    CHECK_EQ(F(b, 1).ships, 0);
    CHECK_EQ(b.winner(), 0);
    tickN(b, 90);
    CHECK_EQ(F(b, 1).ships, 0);
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

// ---- stopCannon ----

TEST(stopCannon_cuts_the_beam_and_damage_stops) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    tickN(b, 3);
    b.stopCannon(0);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    tickN(b, 100);
    CHECK_EQ(F(b, 1).ships, 15000 - beamLoss(100, 0, 3));  // 以後ダメージなし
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

TEST(beam_snapshot_keeps_beamTarget_beamCarry_cooldowns_and_config) {
    Battle b = duelSq(45, StatusAllocation{66, 0, 34}, StatusAllocation{67, 33, 0});  // 毎秒 283（端数が出る配分）
    CHECK(b.fireMissile(0, kEnemySquad));
    CHECK(b.fireCannon(0, 1));
    tickN(b, 3);
    BattleSnapshot s = b.snapshot();
    CHECK_EQ(s.fleets[0].beamTarget, 1);
    CHECK_EQ(s.fleets[1].beamTarget, -1);
    CHECK_EQ(s.config.missileIntervalTicks, 45);
    CHECK_EQ(s.fleets[0].missileCooldown, 42);
    CHECK_EQ(s.fleets[0].beamCarry, 9);  // 毎秒 283 の 3 tick 目: 余り 9（13, 26, 9）
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK_EQ(F(r, 0).beamTarget, 1);
    CHECK_EQ(F(r, 0).missileCooldown, 42);
    CHECK_EQ(F(r, 0).beamCarry, 9);
    CHECK_EQ(r.snapshot().config.missileIntervalTicks, 45);
    tickN(b, 30);
    tickN(r, 30);
    CHECK_EQ(F(r, 1).ships, F(b, 1).ships);
    CHECK_EQ(F(r, 0).beamTarget, F(b, 0).beamTarget);
}

// ---- runAutoFire ----

TEST(autoFire_fires_one_missile_per_fleet_in_range_and_does_not_move) {
    Battle b = duelSq(60);
    CHECK(b.warpFleet(kEnemySquad, Vec2{2590.0, 1130.0}));  // 段階 55: 味方旗艦の視界の 6 割より内側（150）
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
    CHECK_EQ(F(b, kAllySquad).speedLevel, 5);  // 目的地ありの分隊は tune.squadSpeed（既定 5）
    // 敵側は触らない
    CHECK_EQ(F(b, 1).missiles, e.missiles);
    CHECK_EQ(F(b, 1).missileCooldown, e.missileCooldown);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK_EQ(b.fleets().size(), 4u);  // 分隊の切り出しなどはしない
}

TEST(autoFire_respects_cooldown) {
    Battle b = duelSq(60);
    CHECK(b.warpFleet(kEnemySquad, Vec2{2590.0, 1130.0}));  // 段階 55: 味方旗艦の視界の 6 割より内側（150）
    CHECK(b.splitSquadron(1, 1));  // 1 発目で目標が沈むので、次の目標 id 4
    CHECK(b.warpFleet(4, Vec2{2370.0, 1030.0}));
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
    CHECK(b.warpFleet(kEnemySquad, Vec2{2590.0, 1130.0}));  // 段階 55: 味方旗艦の視界の 6 割より内側（150）
    for (int i = 0; i < 5; ++i) runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 15);
}

TEST(autoFire_out_of_ammo_does_nothing_and_never_goes_negative) {
    Battle b = duelSq(0);
    CHECK(b.warpFleet(kEnemySquad, Vec2{2590.0, 1130.0}));  // 段階 55: 味方旗艦の視界の 6 割より内側（150）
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
    // 味方分隊 id 3 (2500,1500) が見ていても旗艦の視界外なら撃たない（段階 52）。旗艦の視界に入れば旗艦が撃ち、分隊は撃たない。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 3
    CHECK(b.warpFleet(2, Vec2{2500.0, 1300.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 2000.0}));
    CHECK(b.warpFleet(3, Vec2{2500.0, 1500.0}));
    int m0 = F(b, 0).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, m0);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1450.0}));  // 敵分隊まで 150（段階 55: 視界の 6 割より内側）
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
    CHECK(b.warpFleet(2, Vec2{2590.0, 1130.0}));
    runAutoFire(b, 1, 1);
    CHECK_EQ(F(b, 1).missiles, 19);
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK_EQ(b.missiles().back().team, 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}
