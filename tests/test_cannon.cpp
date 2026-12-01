// 段階 16: ミサイルの発射間隔、砲撃（Shell）、runAutoFire。仕様は docs/plans/08-revision4.md の段階 16。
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
// 250 下 (1000,650) に置く。見えていて、砲撃の射程（600）にもミサイルの射程にも入っている。
// 発射間隔はテストごとに決める（makeConfig の既定は 0 = 間隔なし）。
Battle duel(int missileInterval = 0) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = missileInterval;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    return b;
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
    CHECK(near(kShellSpeed, 400.0));
    CHECK(near(kShellRange, 600.0));
    CHECK(near(kShellHitRadius, 10.0));
    CHECK_EQ(kShellBaseDamage, 200);
    CHECK_EQ(kCannonIntervalTicks, 15);
    CHECK_EQ(kDefaultMissileIntervalTicks, 60);
    CHECK(kShellSpeed > kMissileSpeed);
}

// ---- shellDamage ----

TEST(shellDamage_values) {
    CHECK_EQ(shellDamage(0, 0), kShellBaseDamage);
    CHECK_EQ(shellDamage(50, 0), kShellBaseDamage * 2);
    CHECK_EQ(shellDamage(100, 0), kShellBaseDamage * 3);
    CHECK_EQ(shellDamage(34, 33), kShellBaseDamage * 84 / 83);  // 整数計算（切り捨て）
    CHECK_EQ(shellDamage(0, 100), kShellBaseDamage * 50 / 150);
    CHECK_EQ(shellDamage(100, 50), kShellBaseDamage * 150 / 100);
}

TEST(shellDamage_monotone_and_at_least_one) {
    for (int a = 0; a < 100; ++a) CHECK(shellDamage(a + 1, 33) >= shellDamage(a, 33));
    CHECK(shellDamage(100, 33) > shellDamage(0, 33));
    for (int d = 0; d < 100; ++d) CHECK(shellDamage(33, d + 1) <= shellDamage(33, d));
    CHECK(shellDamage(33, 100) < shellDamage(33, 0));
    for (int a = 0; a <= 100; a += 10)
        for (int d = 0; d <= 100; d += 10) CHECK(shellDamage(a, d) >= 1);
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
    CHECK(b.shells().empty());
}

TEST(missileCooldown_blocks_second_shot_until_interval_has_passed) {
    Battle b = duel(60);
    CHECK(b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    int ammo = F(b, 0).missiles;
    size_t n = b.missiles().size();
    CHECK(!b.fireMissile(0, 1));  // 失敗は何も変えない
    CHECK_EQ(F(b, 0).missiles, ammo);
    CHECK_EQ(b.missiles().size(), n);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    tickN(b, 59);
    CHECK_EQ(F(b, 0).missileCooldown, 1);
    CHECK(!b.fireMissile(0, 1));
    b.tick();
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    CHECK(b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
}

TEST(missileCooldown_counts_down_one_per_tick_and_stops_at_zero) {
    Battle b = duel(5);
    CHECK(b.fireMissile(0, 1));
    for (int expect = 4; expect >= 0; --expect) {
        b.tick();
        CHECK_EQ(F(b, 0).missileCooldown, expect);
    }
    tickN(b, 10);
    CHECK_EQ(F(b, 0).missileCooldown, 0);  // 負にならない
}

TEST(missileInterval_zero_or_negative_means_no_interval) {
    for (int interval : {0, -1, -100}) {
        Battle b = duel(interval);
        CHECK(b.fireMissile(0, 1));
        CHECK_EQ(F(b, 0).missileCooldown, 0);
        CHECK(b.fireMissile(0, 1));
        CHECK(b.fireMissile(0, 1));
        CHECK_EQ(F(b, 0).missiles, 30 - 3);
    }
}

TEST(missileCooldown_is_per_fleet) {
    Battle b = duel(60);
    CHECK(b.splitSquadron(0, 1000, 1));  // 味方分隊 id 2（旗艦と同じ位置、2 発持つ）
    CHECK(b.fireMissile(0, 1));
    CHECK(!b.fireMissile(0, 1));
    CHECK(b.fireMissile(2, 1));  // 別の艦隊は撃てる
    CHECK_EQ(F(b, 2).missileCooldown, 60);
}

TEST(missileCooldown_not_set_when_firing_fails_for_other_reasons) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    b.fireMissile(0, 1);  // 遠くて見えない（既定のこの設定は間隔 0）
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = 60;
    Battle d(c);
    CHECK(!d.fireMissile(0, 1));
    CHECK_EQ(F(d, 0).missileCooldown, 0);
    CHECK(d.warpFleet(0, Vec2{1000.0, 650.0}));
    CHECK(d.fireMissile(0, 1));  // 失敗のあとでも撃てる
}

TEST(missileCooldown_other_team_has_its_own_cooldown) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
    c.missileIntervalTicks = 60;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    CHECK(b.fireMissile(0, 1));
    CHECK(b.fireMissile(1, 0));
    CHECK(!b.fireMissile(0, 1));
    CHECK(!b.fireMissile(1, 0));
}

// ---- fireCannon ----

TEST(fireCannon_success_adds_shell_and_sets_cooldown) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    CHECK_EQ(b.shells().size(), 1u);
    const Shell& s = b.shells()[0];
    CHECK_EQ(s.team, 0);
    CHECK(vecNear(s.pos, 1000.0, 650.0));
    CHECK(vecNear(s.dir, 0.0, -1.0));
    CHECK(near(s.travelled, 0.0));
    CHECK(s.alive);
}

TEST(fireCannon_dir_is_unit_vector_toward_target_current_position) {
    Battle b = duel();
    CHECK(b.warpFleet(1, Vec2{1160.0, 530.0}));  // 撃つ側 (1000,650) から (160,-120)、距離 200
    CHECK(b.fireCannon(0, 1));
    const Shell& s = b.shells()[0];
    CHECK(vecNear(s.dir, 0.8, -0.6));
    CHECK(near(std::hypot(s.dir.x, s.dir.y), 1.0, 1e-9));
    CHECK(vecNear(s.pos, 1000.0, 650.0));
}

TEST(fireCannon_zero_distance_uses_dir_up) {
    Battle b = duel();
    CHECK(b.warpFleet(1, Vec2{1000.0, 650.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK(vecNear(b.shells()[0].dir, 0.0, -1.0));
}

TEST(fireCannon_does_not_consume_missiles_and_works_with_zero_missiles) {
    Battle b = duel();
    int before = F(b, 0).missiles;
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).missiles, before);
    CHECK_EQ(aliveMissiles(b), 0);
    for (int i = 0; i < before; ++i) CHECK(b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 0);
    tickN(b, kCannonIntervalTicks);
    CHECK(b.fireCannon(0, 1));  // 弾切れでも砲撃は撃てる
    CHECK_EQ(F(b, 0).missiles, 0);
}

TEST(fireCannon_cooldown_blocks_until_15_ticks_have_passed) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(!b.fireCannon(0, 1));
    CHECK_EQ(b.shells().size(), 1u);
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    tickN(b, kCannonIntervalTicks - 1);
    CHECK_EQ(F(b, 0).cannonCooldown, 1);
    CHECK(!b.fireCannon(0, 1));
    b.tick();
    CHECK_EQ(F(b, 0).cannonCooldown, 0);
    CHECK(b.fireCannon(0, 1));
    tickN(b, 100);
    CHECK_EQ(F(b, 0).cannonCooldown, 0);  // 負にならない
}

TEST(fireCannon_cooldown_is_independent_of_missile_cooldown) {
    Battle b = duel(60);
    CHECK(b.fireMissile(0, 1));
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    tickN(b, kCannonIntervalTicks);
    CHECK(b.fireCannon(0, 1));  // 砲撃だけ先に回復
    CHECK(!b.fireMissile(0, 1));
}

TEST(fireCannon_range_boundary_600_inclusive) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.enemyCheat = true;  // 敵側から味方が見える（距離に依らず）
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{1000.0, 1000.0}));  // 距離 600
    CHECK(b.fireCannon(1, 0));
    Battle d(c);
    CHECK(d.warpFleet(0, Vec2{1000.0, 1001.0}));  // 距離 601
    CHECK(d.isVisible(1, 0));
    CHECK(!d.fireCannon(1, 0));
    CHECK(d.shells().empty());
    CHECK_EQ(F(d, 1).cannonCooldown, 0);
}

TEST(fireCannon_requires_visibility_and_changes_nothing_on_failure) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.warpFleet(0, Vec2{1000.0, 900.0}));  // 距離 500（射程内）だが見えない（索敵 300）
    CHECK(!b.isVisible(0, 1));
    Fleet f0 = F(b, 0), f1 = F(b, 1);
    CHECK(!b.fireCannon(0, 1));
    CHECK(b.shells().empty());
    CHECK(sameFleetState(f0, F(b, 0)));
    CHECK(sameFleetState(f1, F(b, 1)));
}

TEST(fireCannon_rejects_friendly_self_unknown_and_dead) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 500, 1));  // id 2（味方）
    CHECK(!b.fireCannon(0, 2));   // 味方
    CHECK(!b.fireCannon(0, 0));   // 自分
    CHECK(!b.fireCannon(0, 99));
    CHECK(!b.fireCannon(0, -1));
    CHECK(!b.fireCannon(99, 1));
    CHECK(!b.fireCannon(-1, 1));
    CHECK(b.shells().empty());
    CHECK_EQ(F(b, 0).cannonCooldown, 0);
}

TEST(fireCannon_dead_shooter_or_target_is_rejected) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 500, 1));  // 敵の分隊 id 2
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    CHECK(b.warpFleet(2, Vec2{1000.0, 600.0}));
    CHECK(b.fireMissile(0, 2));
    runSeconds(b, 3.0);  // attack 100・防御 0 の 1 発 = 900 で分隊 500 隻は沈む
    CHECK(!F(b, 2).alive);
    CHECK(!b.fireCannon(0, 2));  // 死んだ目標
    CHECK(!b.fireCannon(2, 0));  // 死んだ射手
    CHECK(b.shells().empty());
}

// ---- tick と Shell ----

TEST(shell_moves_straight_by_speed_per_tick) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    b.tick();
    CHECK_EQ(b.shells().size(), 1u);
    double step = kShellSpeed / kTicksPerSec;
    CHECK(vecNear(b.shells()[0].pos, 1000.0, 650.0 - step));
    CHECK(near(b.shells()[0].travelled, step));
    CHECK(vecNear(b.shells()[0].dir, 0.0, -1.0));
    b.tick();
    CHECK(vecNear(b.shells()[0].pos, 1000.0, 650.0 - 2 * step));
    CHECK(near(b.shells()[0].travelled, 2 * step));
}

TEST(shell_hits_enemy_within_radius_and_is_removed) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    tickN(b, 17);  // 移動量 226.7: 敵まで 23.3 でまだ当たらない
    CHECK_EQ(b.shells().size(), 1u);
    CHECK_EQ(F(b, 1).ships, 15000);
    tickN(b, 2);   // 19 tick で 253.3 → 命中
    CHECK_EQ(F(b, 1).ships, 15000 - shellDamage(100, 0));
    CHECK(b.shells().empty());  // 消えた Shell は alive=false のまま残さず取り除く
    tickN(b, 60);
    CHECK_EQ(F(b, 1).ships, 15000 - shellDamage(100, 0));  // 二重に当たらない
}

TEST(shell_damage_uses_attacker_attack_and_victim_defense) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{50, 50, 0}));
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    CHECK(b.fireCannon(0, 1));
    tickN(b, 20);
    CHECK_EQ(F(b, 1).ships, 15000 - shellDamage(100, 50));
    CHECK_EQ(F(b, 1).ships, 15000 - kShellBaseDamage * 150 / 100);
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(shell_from_enemy_team_hits_ally) {
    Battle b(fastConfig());  // 味方 speed 100（防御 0）、敵は防御 100・攻撃 0
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    CHECK(b.fireCannon(1, 0));
    CHECK_EQ(b.shells()[0].team, 1);
    CHECK(vecNear(b.shells()[0].dir, 0.0, 1.0));
    tickN(b, 20);
    CHECK_EQ(F(b, 0).ships, 15000 - shellDamage(0, 0));
    CHECK(b.shells().empty());
}

TEST(shell_hits_the_first_enemy_in_its_path_even_if_not_the_target) {
    Battle b = duel();
    CHECK(b.splitSquadron(1, 1000, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(2, Vec2{1000.0, 550.0}));  // 射線上の手前
    CHECK(b.fireCannon(0, 1));
    tickN(b, 30);
    CHECK_EQ(F(b, 2).ships, 1000 - shellDamage(100, 0));
    CHECK_EQ(F(b, 1).ships, 15000 - 1000);  // 本命には届かず消えた
    CHECK(b.shells().empty());
}

TEST(shell_hits_the_nearest_when_several_are_within_radius) {
    Battle b = duel();
    CHECK(b.splitSquadron(1, 1000, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(0, Vec2{1000.0, 655.0}));
    CHECK(b.warpFleet(2, Vec2{1000.0, 402.5}));  // 旗艦 (1000,400) とほぼ同じ場所。旗艦より Shell に近い
    CHECK(b.fireCannon(0, 1));
    tickN(b, 30);
    // 19 tick 目の Shell は y=401.67。旗艦までは 1.67、分隊までは 0.83（両方 10 以内）→ 近い分隊だけ被弾
    CHECK_EQ(F(b, 2).ships, 1000 - shellDamage(100, 0));
    CHECK_EQ(F(b, 1).ships, 15000 - 1000);
    CHECK(b.shells().empty());
}

TEST(shell_passes_through_own_team_fleets) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 500, 1));  // 味方分隊 id 2
    CHECK(b.warpFleet(2, Vec2{1000.0, 550.0}));  // 射線上の味方
    CHECK(b.fireCannon(0, 1));
    tickN(b, 30);
    CHECK_EQ(F(b, 2).ships, 500);
    CHECK_EQ(F(b, 0).ships, 15000 - 500);
    CHECK_EQ(F(b, 1).ships, 15000 - shellDamage(100, 0));
}

TEST(shell_ignores_dead_fleets_and_flies_on) {
    Battle b = duel();
    CHECK(b.splitSquadron(1, 1000, 1));  // 敵分隊 id 2（1000 隻）
    CHECK(b.warpFleet(2, Vec2{1000.0, 550.0}));
    // 1 発 600、2 発で分隊は沈む（0 未満にならない）。3 発目は死んだ分隊を素通りして旗艦に当たる。
    for (int i = 0; i < 3; ++i) {
        CHECK(b.fireCannon(0, 1));
        tickN(b, kCannonIntervalTicks + 10);
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 2).ships, 0);
    CHECK_EQ(F(b, 1).ships, 15000 - 1000 - shellDamage(100, 0));
    CHECK(b.shells().empty());
}

TEST(shell_kills_flagship_and_decides_winner_without_negative_ships) {
    Battle b = duel();
    for (int i = 0; i < 60 && F(b, 1).alive; ++i) {
        b.fireCannon(0, 1);
        tickN(b, kCannonIntervalTicks);
    }
    CHECK(!F(b, 1).alive);
    CHECK_EQ(F(b, 1).ships, 0);
    CHECK_EQ(b.winner(), 0);
}

TEST(shell_is_removed_after_range_when_it_misses) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{1500.0, 400.0}));  // 撃ったあとに目標が逃げる。Shell は誘導されない
    tickN(b, 44);  // 移動量 586.7 < 600
    CHECK_EQ(b.shells().size(), 1u);
    CHECK(b.shells()[0].alive);
    tickN(b, 2);   // 46 tick で 613 >= 600
    CHECK(b.shells().empty());
    CHECK_EQ(F(b, 1).ships, 15000);
}

TEST(shell_does_not_home_in_on_a_moving_target) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{1100.0, 400.0}));  // 射線から 100 横へ
    tickN(b, 10);
    CHECK(vecNear(b.shells()[0].dir, 0.0, -1.0));
    CHECK(near(b.shells()[0].pos.x, 1000.0, 1e-6));
}

TEST(shell_leaving_the_map_is_removed) {
    Battle b = duel();
    CHECK(b.warpFleet(0, Vec2{1000.0, 60.0}));
    CHECK(b.warpFleet(1, Vec2{1000.0, 0.0}));  // マップの上端。撃った時点で距離 60
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{1800.0, 3000.0}));  // 撃ったあと目標は遠くへ
    tickN(b, 3);
    CHECK_EQ(b.shells().size(), 1u);  // y = 20 まだマップ内
    tickN(b, 3);                       // y = -20 : マップ外
    CHECK(b.shells().empty());
}

TEST(shells_accumulate_and_are_removed_individually) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 500, 1));  // 味方分隊 id 2
    CHECK(b.fireCannon(0, 1));
    CHECK(b.fireCannon(2, 1));
    CHECK_EQ(b.shells().size(), 2u);
    tickN(b, 30);
    CHECK(b.shells().empty());
    CHECK_EQ(F(b, 1).ships, 15000 - 2 * shellDamage(100, 0));
}

TEST(shell_snapshot_reflects_shells_cooldowns_and_config) {
    Battle b = duel(45);
    CHECK(b.fireMissile(0, 1));
    CHECK(b.fireCannon(0, 1));
    tickN(b, 2);
    BattleSnapshot s = b.snapshot();
    CHECK_EQ(s.shells.size(), 1u);
    CHECK_EQ(s.config.missileIntervalTicks, 45);
    CHECK_EQ(s.fleets[0].missileCooldown, 43);
    CHECK_EQ(s.fleets[0].cannonCooldown, kCannonIntervalTicks - 2);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK_EQ(r.shells().size(), 1u);
    CHECK_EQ(F(r, 0).missileCooldown, 43);
    CHECK_EQ(F(r, 0).cannonCooldown, kCannonIntervalTicks - 2);
    CHECK_EQ(r.snapshot().config.missileIntervalTicks, 45);
    tickN(b, 30);
    tickN(r, 30);
    CHECK_EQ(F(r, 1).ships, F(b, 1).ships);
    CHECK(r.shells().empty() == b.shells().empty());
}

// ---- runAutoFire ----

TEST(autoFire_fires_one_missile_per_fleet_in_range_and_does_not_move) {
    Battle b = duel(60);
    CHECK(b.splitSquadron(0, 1000, 1));  // id 2（旗艦と同じ位置、2 発持つ）
    CHECK(b.setDestination(0, Vec2{1000.0, 1500.0}));
    CHECK(b.setSpeed(0, 3));
    CHECK(b.setDestination(2, Vec2{1200.0, 900.0}));
    CHECK(b.setSpeed(2, 1));
    Fleet f0 = F(b, 0), f2 = F(b, 2), e = F(b, 1);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, f0.missiles - 1);
    CHECK_EQ(F(b, 2).missiles, f2.missiles - 1);
    CHECK_EQ(aliveMissiles(b), 2);
    for (const Missile& m : b.missiles()) {
        CHECK_EQ(m.team, 0);
        CHECK_EQ(m.targetFleetId, 1);
    }
    // 目的地・速度・位置は変えない
    CHECK(F(b, 0).hasDest == f0.hasDest);
    CHECK(near(F(b, 0).dest.x, f0.dest.x) && near(F(b, 0).dest.y, f0.dest.y));
    CHECK_EQ(F(b, 0).speedLevel, 3);
    CHECK(near(F(b, 0).pos.x, f0.pos.x) && near(F(b, 0).pos.y, f0.pos.y));
    CHECK(F(b, 2).hasDest == f2.hasDest);
    CHECK(near(F(b, 2).dest.x, f2.dest.x) && near(F(b, 2).dest.y, f2.dest.y));
    CHECK_EQ(F(b, 2).speedLevel, 1);
    // 敵側は触らない
    CHECK_EQ(F(b, 1).missiles, e.missiles);
    CHECK_EQ(F(b, 1).missileCooldown, e.missileCooldown);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK_EQ(b.fleets().size(), 3u);  // 分隊の切り出しなどはしない
}

TEST(autoFire_respects_cooldown) {
    Battle b = duel(60);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 29);
    runAutoFire(b, 0, 1);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 29);
    tickN(b, 59);
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 29);
    b.tick();
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 28);
}

TEST(autoFire_without_interval_fires_every_call) {
    Battle b = duel(0);
    for (int i = 0; i < 5; ++i) runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, 25);
}

TEST(autoFire_out_of_ammo_does_nothing_and_never_goes_negative) {
    Battle b = duel(0);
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

TEST(autoFire_fleet_beyond_missile_range_does_not_fire_but_others_do) {
    // 敵旗艦 (1000,400)。分隊 id 2 は 250、分隊 id 3 は 600、旗艦 id 0 は 700 離れている。
    // 敵は味方チームの誰かの索敵（300）に入っていれば見える。射程 500 の外の艦隊は撃たない。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(0, 1000, 2));  // id 2, 3（それぞれ 2 発）
    CHECK(b.warpFleet(2, Vec2{1000.0, 650.0}));
    CHECK(b.warpFleet(3, Vec2{1000.0, 1000.0}));
    CHECK(b.warpFleet(0, Vec2{1000.0, 1100.0}));
    CHECK(b.isVisible(0, 1));
    int m0 = F(b, 0).missiles, m3 = F(b, 3).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 2).missiles, 1);       // 分隊の弾 2 発のうち 1 発撃った
    CHECK_EQ(F(b, 3).missiles, m3);
    CHECK_EQ(F(b, 0).missiles, m0);
    CHECK_EQ(aliveMissiles(b), 1);
}

TEST(autoFire_flagship_saves_missiles_when_only_a_squadron_is_visible) {
    // 敵分隊 id 2 を (1000,700) に、敵旗艦 id 1 は (1000,400) のまま。
    // 味方旗艦 id 0 (1000,950) は旗艦まで 550 で撃てず、分隊までは 250 だが、旗艦は敵旗艦しか撃たない。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 500, 1));  // 敵分隊 id 2
    CHECK(b.splitSquadron(0, 1000, 1));  // 味方分隊 id 3（2 発）
    CHECK(b.warpFleet(2, Vec2{1000.0, 700.0}));
    CHECK(b.warpFleet(0, Vec2{1000.0, 950.0}));
    CHECK(b.warpFleet(3, Vec2{1000.0, 800.0}));  // 敵分隊まで 100、敵旗艦まで 400
    int m0 = F(b, 0).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, m0);    // 旗艦は撃たない
    CHECK_EQ(F(b, 3).missiles, 1);     // 分隊は撃つ
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(autoFire_flagship_fires_at_enemy_flagship) {
    Battle b = duel(0);
    int m0 = F(b, 0).missiles;
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, m0 - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 1);
}

namespace {
// 3 対 3。味方 id 0..2（player 1..3）、敵 id 3..5。味方 player 1 の分隊 id 6 を (1000,2000) に置く。
// 大将 = 敵 player 1 の旗艦 id 3。旗艦 = id 4, 5。
Battle threeVsThreeWithSquad() {
    Battle b(makeConfig(3, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(0, 1000, 1));  // id 6（2 発）
    CHECK(b.warpFleet(6, Vec2{1000.0, 2000.0}));
    return b;
}
}  // namespace

TEST(autoFire_squadron_prefers_enemy_leader_over_closer_flagships) {
    Battle b = threeVsThreeWithSquad();
    CHECK(b.warpFleet(3, Vec2{1000.0, 2290.0}));  // 大将: 距離 290
    CHECK(b.warpFleet(4, Vec2{1000.0, 2100.0}));  // 旗艦: 距離 100（最寄り）
    CHECK(b.warpFleet(5, Vec2{1000.0, 2200.0}));
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 6).missiles, 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 3);
}

TEST(autoFire_squadron_prefers_flagship_over_closer_squadron_when_no_leader_in_view) {
    Battle b = threeVsThreeWithSquad();  // 大将 id 3 は初期位置 (1000,400) で遠い
    CHECK(b.splitSquadron(4, 500, 1));   // 敵分隊 id 7
    CHECK(b.warpFleet(4, Vec2{1000.0, 2100.0}));
    CHECK(b.warpFleet(5, Vec2{1000.0, 2200.0}));
    CHECK(b.warpFleet(7, Vec2{1000.0, 2020.0}));  // 最寄りだが分隊
    runAutoFire(b, 0, 1);
    CHECK_EQ(aliveMissiles(b), 1);
    int t = b.missiles().back().targetFleetId;
    CHECK(t == 4 || t == 5);
}

TEST(autoFire_squadron_falls_back_to_nearest_visible_when_no_flagship_in_view) {
    Battle b = threeVsThreeWithSquad();
    CHECK(b.splitSquadron(4, 500, 2));  // 敵分隊 id 7, 8
    CHECK(b.warpFleet(7, Vec2{1000.0, 2200.0}));
    CHECK(b.warpFleet(8, Vec2{1000.0, 2100.0}));  // 最寄り
    runAutoFire(b, 0, 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 8);
}

TEST(autoFire_touches_only_given_team_and_player_and_skips_dead) {
    Battle b = threeVsThreeWithSquad();
    CHECK(b.warpFleet(4, Vec2{1000.0, 2100.0}));
    CHECK(b.warpFleet(1, Vec2{1000.0, 2000.0}));  // 味方 player 2 の旗艦も撃てる位置へ
    std::vector<Fleet> before = b.fleets();
    runAutoFire(b, 0, 1);  // player 1 だけ
    for (const Fleet& f : before) {
        if (f.team == 0 && f.player == 1) continue;
        CHECK(sameFleetState(f, F(b, f.id)));
    }
    CHECK_EQ(totalMissilesOf(b, 0, 2), totalMissilesOf(Battle(makeConfig(3, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0})), 0, 2));
    CHECK_EQ(F(b, 6).missiles, 1);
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
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    runAutoFire(b, 1, 1);
    CHECK_EQ(F(b, 1).missiles, 29);
    CHECK_EQ(F(b, 0).missiles, 30);
    CHECK_EQ(b.missiles().back().team, 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 0);
}
