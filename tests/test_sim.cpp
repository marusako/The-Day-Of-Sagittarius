// 段階 2: 定数・自由関数・Battle の生成・移動・tick。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(tuning_constants) {
    CHECK_EQ(kTicksPerSec, 30);
    CHECK(near(mapWidthFor(1), 4000.0));
    CHECK(near(mapHeightFor(1), 7200.0));
    CHECK(near(kSearchRadius, 300.0));
    CHECK(near(kMissileRange, 900.0));
    CHECK(near(kMissileSpeed, 200.0));
}

TEST(fleetSpeed_values) {
    CHECK(near(fleetSpeed(0, 0), 0.0));
    CHECK(near(fleetSpeed(0, 100), 0.0));
    CHECK(near(fleetSpeed(4, 34), 4 * (10.0 + 34 * 0.4) * kSpeedScale));
    CHECK(near(fleetSpeed(1, 0), 10.0 * kSpeedScale));
    CHECK(near(fleetSpeed(2, 50), 2 * 30.0 * kSpeedScale));
}

TEST(fleetSpeed_proportional_to_level_and_monotone_in_stat) {
    CHECK(near(fleetSpeed(4, 30), 2 * fleetSpeed(2, 30)));
    CHECK(near(fleetSpeed(3, 30), 3 * fleetSpeed(1, 30)));
    for (int s = 0; s < 100; ++s) CHECK(fleetSpeed(4, s + 1) > fleetSpeed(4, s));
    for (int l = 0; l < 4; ++l) CHECK(fleetSpeed(l + 1, 34) > fleetSpeed(l, 34));
}

TEST(fleetSpeed_level_is_clamped) {
    CHECK(near(fleetSpeed(9, 34), fleetSpeed(kMaxSpeed, 34)));
    CHECK(near(fleetSpeed(-3, 34), 0.0));
}

// 段階 142: laserPerSecond(attack, defense, multiplier) = attack × max(0, 200 − attack) × multiplier × defenseFactorPermille(defense) / 200000（long long、切り捨て、HP/秒）。
// （段階 46 の旧式は attack × multiplier × (200 − defense) / 200。新式の詳しい確認は test_revision68.cpp）
TEST(laserPerSecond_values) {
    CHECK_EQ(laserPerSecond(100, 0, 1), 50);    // 攻撃 100・防御 0・×1 で 50 HP/秒（100 × 100 / 200）
    CHECK_EQ(laserPerSecond(100, 100, 1), 12);  // 防御 100 で 1/4（12.5 → 12）
    CHECK_EQ(laserPerSecond(34, 33, 10), 189);  // 既定の配分と倍率 10（ゲームの既定は倍率 15 で 283）
    CHECK_EQ(laserPerSecond(34, 33, 15), 283);
    CHECK_EQ(laserPerSecond(100, 0, 10), 500);
    CHECK_EQ(laserPerSecond(100, 50, 10), 250);
    CHECK_EQ(laserPerSecond(40, 30, 10), 224);
    CHECK_EQ(laserPerSecond(100, 0, 100), 5000);
    CHECK_EQ(laserPerSecond(1, 100, 1), 0);     // 切り捨てで 0 になる小ささ（1×199×250/200000）
    CHECK_EQ(laserPerSecond(20, 100, 1), 4);    // 20×180×250/200000 = 4.5 → 4
    CHECK_EQ(laserPerSecond(0, 0, 10), 0);
}

TEST(laserPerSecond_zero_attack_is_zero) {
    for (int d : {0, 33, 100})
        for (int m : {1, 10, 100}) CHECK_EQ(laserPerSecond(0, d, m), 0);
}

TEST(laserPerSecond_proportional_to_multiplier_and_monotone) {
    for (int m : {1, 2, 10, 50, 100}) CHECK_EQ(laserPerSecond(100, 0, m), 50 * m);  // 防御 0・攻撃 100 なら倍率 × 50
    CHECK_EQ(laserPerSecond(100, 0, 10), 2 * laserPerSecond(100, 0, 5));
    CHECK_EQ(laserPerSecond(40, 30, 10), 2 * laserPerSecond(40, 30, 5));
    for (int a = 0; a < 100; ++a) CHECK(laserPerSecond(a + 1, 33, 10) >= laserPerSecond(a, 33, 10));
    CHECK(laserPerSecond(100, 33, 10) > laserPerSecond(0, 33, 10));
    for (int d = 0; d < 100; ++d) CHECK(laserPerSecond(33, d + 1, 10) <= laserPerSecond(33, d, 10));
    CHECK(laserPerSecond(33, 100, 10) < laserPerSecond(33, 0, 10));
    for (int m = 1; m < 100; ++m) CHECK(laserPerSecond(34, 33, m + 1) >= laserPerSecond(34, 33, m));
}

TEST(laserPerSecond_defense_100_is_a_quarter_of_defense_0) {
    for (int a : {20, 40, 100})
        for (int m : {1, 10, 100}) CHECK_EQ(laserPerSecond(a, 100, m), laserPerSecond(a, 0, m) / 4);
}

TEST(laserPerSecond_does_not_overflow_in_32_bits) {
    // 攻撃 100 × 残り 100 × 倍率 × 1000 は、倍率が大きいと int に収まらない。long long で計算されて切り捨てが正しい。
    CHECK_EQ(laserPerSecond(100, 0, 1000000), 50000000);
    CHECK_EQ(laserPerSecond(100, 0, 2000000), 100000000);
}

TEST(laserPerSecond_negative_defense_is_clamped_to_zero_and_never_negative) {
    CHECK_EQ(laserPerSecond(100, -50, 1), laserPerSecond(100, 0, 1));  // 防御は 0 未満にならない扱い
    CHECK(laserPerSecond(100, 150, 1) >= 0);
    CHECK(laserPerSecond(100, 300, 1) >= 0);                           // 防御が大きくても負にならない
}

TEST(laserPerSecond_matches_independent_formula) {
    for (int a = 0; a <= 210; a += 7)
        for (int d = 0; d <= 210; d += 9)
            for (int m : {1, 3, 10, 77, 100}) CHECK_EQ(laserPerSecond(a, d, m), beamDps(a, d, m));
}

TEST(battle_initial_layout_1v1) {
    Battle b(BattleConfig{});
    CHECK_EQ(b.fleets().size(), 2u);
    CHECK(b.missiles().empty());
    CHECK_EQ(b.tickCount(), 0);
    CHECK_EQ(b.elapsedSeconds(), 0);
    CHECK_EQ(b.winner(), -1);

    const Fleet& a = b.fleets()[0];
    const Fleet& e = b.fleets()[1];
    CHECK_EQ(a.id, 0);
    CHECK_EQ(a.team, 0);
    CHECK_EQ(a.player, 1);
    CHECK_EQ(a.index, 1);
    CHECK(near(a.pos.x, mapWidthFor(1) / 2.0));
    CHECK(near(a.pos.y, allyBaseYFor(1)));
    CHECK_EQ(e.id, 1);
    CHECK_EQ(e.team, 1);
    CHECK_EQ(e.player, 1);
    CHECK_EQ(e.index, 1);
    CHECK(near(e.pos.x, mapWidthFor(1) / 2.0));
    CHECK(near(e.pos.y, enemyBaseYFor(1)));
    for (const Fleet& f : b.fleets()) {
        CHECK_EQ(f.ships, 15000);
        CHECK_EQ(f.speedLevel, kStartSpeed);
        CHECK(!f.hasDest);
        CHECK(f.alive);
    }
}

TEST(battle_layout_3v3_ids_and_spacing) {
    BattleConfig c;
    c.playersPerTeam = 3;
    Battle b(c);
    CHECK_EQ(b.fleets().size(), 6u);
    // id は team 0 の player 順 -> team 1 の player 順
    for (int i = 0; i < 6; ++i) {
        const Fleet& f = b.fleets()[static_cast<size_t>(i)];
        CHECK_EQ(f.id, i);
        CHECK_EQ(f.team, i / 3);
        CHECK_EQ(f.player, i % 3 + 1);
        CHECK_EQ(f.index, 1);
        // n=3: p1=中央（大将）, p2=幅の 1/4, p3=幅の 3/4。チームごとに同じ規則
        const double expectX[3] = {mapWidthFor(3) / 2.0, mapWidthFor(3) / 4.0, mapWidthFor(3) * 3.0 / 4.0};
        CHECK(near(f.pos.x, expectX[i % 3]));
        CHECK(near(f.pos.y, f.team == 0 ? allyBaseYFor(3) : enemyBaseYFor(3)));
    }
}

TEST(battle_layout_5v5_x_by_player_number) {
    BattleConfig c;
    c.playersPerTeam = 5;
    Battle b(c);
    const double d = mapWidthFor(5) / 6.0;
    const double cx = mapWidthFor(5) / 2.0;
    const double expectX[5] = {cx, cx - d, cx + d, cx - 2 * d, cx + 2 * d};
    for (int i = 0; i < 10; ++i) {
        const Fleet& f = b.fleets()[static_cast<size_t>(i)];
        CHECK(near(f.pos.x, expectX[i % 5], 1e-6));
        CHECK(near(f.pos.y, f.team == 0 ? allyBaseYFor(5) : enemyBaseYFor(5)));
    }
}

TEST(battle_layout_2v2_x_by_player_number) {
    BattleConfig c;
    c.playersPerTeam = 2;
    Battle b(c);
    const double cx = mapWidthFor(2) / 2.0;
    const double d = mapWidthFor(2) / 3.0;  // p1=中央, p2=中央-d
    CHECK(near(b.fleets()[0].pos.x, cx));
    CHECK(near(b.fleets()[1].pos.x, cx - d));
    CHECK(near(b.fleets()[2].pos.x, cx));
    CHECK(near(b.fleets()[3].pos.x, cx - d));
}

TEST(battle_layout_5v5_and_player_count_clamped) {
    BattleConfig c;
    c.playersPerTeam = 5;
    Battle b5(c);
    CHECK_EQ(b5.fleets().size(), 10u);
    CHECK(near(b5.fleets()[4].pos.x, mapWidthFor(5) / 2.0 + mapWidthFor(5) / 6.0 * 2));  // p5 = c + 2d

    c.playersPerTeam = 9;
    Battle big(c);
    CHECK_EQ(big.fleets().size(), 10u);
    c.playersPerTeam = 0;
    Battle zero(c);
    CHECK_EQ(zero.fleets().size(), 2u);
    c.playersPerTeam = -4;
    Battle neg(c);
    CHECK_EQ(neg.fleets().size(), 2u);
}

TEST(tick_counts_and_elapsed_seconds) {
    Battle b(BattleConfig{});
    for (int i = 0; i < kTicksPerSec - 1; ++i) b.tick();
    CHECK_EQ(b.tickCount(), kTicksPerSec - 1);
    CHECK_EQ(b.elapsedSeconds(), 0);
    b.tick();
    CHECK_EQ(b.tickCount(), kTicksPerSec);
    CHECK_EQ(b.elapsedSeconds(), 1);
    runSeconds(b, 1.9);
    CHECK_EQ(b.elapsedSeconds(), 2);
    runSeconds(b, 0.1);
    CHECK_EQ(b.elapsedSeconds(), 3);
}

TEST(no_destination_means_no_movement) {
    Battle b(BattleConfig{});
    runSeconds(b, 2);
    CHECK(near(F(b, 0).pos.x, mapWidthFor(1) / 2.0));
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1)));
    CHECK(near(F(b, 1).pos.y, enemyBaseYFor(1)));
}

TEST(setDestination_stores_and_moves_by_fleetSpeed) {
    Battle b(BattleConfig{});  // speed 34, 開始速度（kStartSpeed）
    const double cx = mapWidthFor(1) / 2.0;
    CHECK(b.setDestination(0, Vec2{cx + 300.0, allyBaseYFor(1) - 400.0}));  // 距離 500、方向 (0.6, -0.8)
    CHECK(F(b, 0).hasDest);
    CHECK(near(F(b, 0).dest.x, cx + 300.0));
    CHECK(near(F(b, 0).dest.y, allyBaseYFor(1) - 400.0));
    b.tick();
    double step = fleetSpeed(kStartSpeed, 34) / kTicksPerSec;
    CHECK(near(F(b, 0).pos.x, cx + 0.6 * step));
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1) - 0.8 * step));
    CHECK(F(b, 0).hasDest);
    CHECK(near(F(b, 1).pos.y, enemyBaseYFor(1)));  // 他の艦隊は動かない
}

TEST(setDestination_clamps_to_map) {
    Battle b(BattleConfig{});
    CHECK(b.setDestination(0, Vec2{-50.0, mapHeightFor(1) + 1000.0}));
    CHECK(near(F(b, 0).dest.x, 0.0));
    CHECK(near(F(b, 0).dest.y, mapHeightFor(1)));
    CHECK(F(b, 0).hasDest);
    CHECK(b.setDestination(0, Vec2{mapWidthFor(1) + 9999.0, -1.0}));
    CHECK(near(F(b, 0).dest.x, mapWidthFor(1)));
    CHECK(near(F(b, 0).dest.y, 0.0));
}

TEST(position_stays_inside_map_while_moving_to_clamped_dest) {
    Battle b(BattleConfig{});
    b.setDestination(0, Vec2{6000.0, 11000.0});
    for (int i = 0; i < 30 * kTicksPerSec; ++i) {
        b.tick();
        CHECK(F(b, 0).pos.x >= 0.0 && F(b, 0).pos.x <= mapWidthFor(1));
        CHECK(F(b, 0).pos.y >= 0.0 && F(b, 0).pos.y <= mapHeightFor(1));
    }
}

TEST(setDestination_unknown_fleet_is_false) {
    Battle b(BattleConfig{});
    CHECK(!b.setDestination(-1, Vec2{501.0, 201.0}));
    CHECK(!b.setDestination(99, Vec2{501.0, 201.0}));
    CHECK(!b.setSpeed(-1, 2));
    CHECK(!b.setSpeed(99, 2));
}

TEST(arrival_lands_exactly_on_dest_and_clears_hasDest) {
    Battle b(BattleConfig{});  // 1 tick の歩幅は 2.24
    CHECK(b.setDestination(0, Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1) - 1.0}));  // 1.0 先
    b.tick();
    CHECK(near(F(b, 0).pos.x, mapWidthFor(1) / 2.0));
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1) - 1.0));
    CHECK(!F(b, 0).hasDest);
    b.tick();  // 着いた後は動かない
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1) - 1.0));
}

TEST(arrival_not_reached_when_farther_than_one_step) {
    Battle b(BattleConfig{});
    const double step = fleetSpeed(kStartSpeed, 34) / kTicksPerSec;  // 1 tick の移動量（約 1.55）
    const double far = 1.6 * step;                                  // 1 歩より少し先
    CHECK(b.setDestination(0, Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1) - far}));
    b.tick();
    CHECK(F(b, 0).hasDest);
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1) - step));
    b.tick();  // 残りの 0.6 歩 -> 着地
    CHECK(!F(b, 0).hasDest);
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1) - far));
}

TEST(setSpeed_clamps_and_stores) {
    Battle b(BattleConfig{});
    CHECK(b.setSpeed(0, 9));
    CHECK_EQ(F(b, 0).speedLevel, kMaxSpeed);
    CHECK(b.setSpeed(0, 2));
    CHECK_EQ(F(b, 0).speedLevel, 2);
    CHECK(b.setSpeed(0, -5));
    CHECK_EQ(F(b, 0).speedLevel, 0);
}

TEST(speed_level_changes_step_and_zero_stops) {
    Battle b(BattleConfig{});
    b.setDestination(0, Vec2{mapWidthFor(1) / 2.0, 2200.0});
    b.setSpeed(0, 2);
    b.tick();
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1) - fleetSpeed(2, 34) / kTicksPerSec));
    b.setSpeed(0, 0);
    double y = F(b, 0).pos.y;
    runSeconds(b, 2);
    CHECK(near(F(b, 0).pos.y, y));
    CHECK(F(b, 0).hasDest);  // 止まっているだけで目的地は残る
}

TEST(speed_stat_comes_from_each_teams_allocation) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 50, 50}));
    CHECK(b.setSpeed(0, kMaxSpeed));
    CHECK(b.setSpeed(1, kMaxSpeed));
    b.setDestination(0, Vec2{testMapW(1) / 2.0, 4800.0});
    b.setDestination(1, Vec2{testMapW(1) / 2.0, 1200.0});
    b.tick();
    CHECK(near(testAllyBaseY(1) - F(b, 0).pos.y, fleetSpeed(kMaxSpeed, 100) / kTicksPerSec));
    CHECK(near(F(b, 1).pos.y - testEnemyBaseY(1), fleetSpeed(kMaxSpeed, 0) / kTicksPerSec));
}

// ---- 段階 14: warpFleet ----

namespace {
// 味方の分隊 id を敵の近くへ動かして撃破する。撃破できたら true。
bool warpTestKill(Battle& b, int id) {
    if (!b.warpFleet(id, Vec2{testMapW(1) / 2.0, testEnemyBaseY(1) + 300.0})) return false;
    for (int i = 0; i < 40 && F(b, id).alive; ++i) {
        b.fireMissile(1, id);
        runSeconds(b, 3.0);
    }
    return !F(b, id).alive;
}

bool samePos(const Fleet& a, const Fleet& b) { return near(a.pos.x, b.pos.x) && near(a.pos.y, b.pos.y); }
}  // namespace

TEST(warpFleet_success_sets_position_and_destination) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{700.0, 2500.0}));
    CHECK(near(F(b, 0).pos.x, 700.0));
    CHECK(near(F(b, 0).pos.y, 2500.0));
    CHECK(near(F(b, 0).dest.x, 700.0));
    CHECK(near(F(b, 0).dest.y, 2500.0));
}

TEST(warpFleet_works_for_enemy_fleet_too) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(1, Vec2{300.0, 900.0}));
    CHECK(near(F(b, 1).pos.x, 300.0));
    CHECK(near(F(b, 1).pos.y, 900.0));
}

TEST(warpFleet_clamps_to_map) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{-50.0, testMapH(1) + 1000.0}));
    CHECK(near(F(b, 0).pos.x, 0.0));
    CHECK(near(F(b, 0).pos.y, testMapH(1)));
    CHECK(b.warpFleet(0, Vec2{testMapW(1) + 1000.0, -1.0}));
    CHECK(near(F(b, 0).pos.x, testMapW(1)));
    CHECK(near(F(b, 0).pos.y, 0.0));
    CHECK(near(F(b, 0).dest.x, testMapW(1)));
    CHECK(near(F(b, 0).dest.y, 0.0));
    // ちょうど端はそのまま
    CHECK(b.warpFleet(0, Vec2{testMapW(1), testMapH(1)}));
    CHECK(near(F(b, 0).pos.x, testMapW(1)));
    CHECK(near(F(b, 0).pos.y, testMapH(1)));
    CHECK(b.warpFleet(0, Vec2{0.0, 0.0}));
    CHECK(near(F(b, 0).pos.x, 0.0));
    CHECK(near(F(b, 0).pos.y, 0.0));
}

TEST(warpFleet_fleet_stays_after_tick) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{600.0, 2000.0}));
    runSeconds(b, 5.0);
    CHECK(near(F(b, 0).pos.x, 600.0));
    CHECK(near(F(b, 0).pos.y, 2000.0));
}

TEST(warpFleet_cancels_a_move_in_progress) {
    Battle b(fastConfig());
    CHECK(b.setDestination(0, Vec2{1000.0, 100.0}));
    runSeconds(b, 3.0);
    CHECK(b.warpFleet(0, Vec2{400.0, 3000.0}));
    runSeconds(b, 10.0);
    CHECK(near(F(b, 0).pos.x, 400.0));
    CHECK(near(F(b, 0).pos.y, 3000.0));
}

TEST(warpFleet_invalid_ids_return_false_and_change_nothing) {
    Battle b(fastConfig());
    Vec2 p0 = F(b, 0).pos;
    Vec2 p1 = F(b, 1).pos;
    int tick = b.tickCount();
    CHECK(!b.warpFleet(-1, Vec2{1000.0, 700.0}));
    CHECK(!b.warpFleet(2, Vec2{1000.0, 700.0}));  // 艦隊は 2 つだけ
    CHECK(!b.warpFleet(99, Vec2{1000.0, 700.0}));
    CHECK(near(F(b, 0).pos.x, p0.x) && near(F(b, 0).pos.y, p0.y));
    CHECK(near(F(b, 1).pos.x, p1.x) && near(F(b, 1).pos.y, p1.y));
    CHECK_EQ(b.fleets().size(), 2u);
    CHECK_EQ(b.tickCount(), tick);
}

TEST(warpFleet_dead_fleet_returns_false_and_changes_nothing) {
    Battle b(makeConfig(1, StatusAllocation{50, 0, 50}, StatusAllocation{0, 0, 100}));
    CHECK(b.splitSquadron(0, 2));  // 味方 id 2, 3
    CHECK(warpTestKill(b, 3));
    Fleet before = F(b, 3);
    CHECK(!b.warpFleet(3, Vec2{600.0, 300.0}));
    CHECK(!F(b, 3).alive);
    CHECK(near(F(b, 3).pos.x, before.pos.x));
    CHECK(near(F(b, 3).pos.y, before.pos.y));
    CHECK(near(F(b, 3).dest.x, before.dest.x));
    CHECK(near(F(b, 3).dest.y, before.dest.y));
}

TEST(warpFleet_makes_enemy_visible_by_distance) {
    Battle b(fastConfig());
    CHECK(!b.isVisible(0, 1));
    CHECK(b.warpFleet(0, Vec2{testMapW(1) / 2.0, testEnemyBaseY(1) + 200.0}));  // 敵から 200
    CHECK(b.isVisible(0, 1));
    CHECK(b.warpFleet(0, Vec2{testMapW(1) / 2.0, testAllyBaseY(1) - 600.0}));
    CHECK(!b.isVisible(0, 1));
}

