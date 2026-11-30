// 段階 2: 視界・ミサイル・分隊・勝敗。
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 1 対 1。味方の艦隊 0 を敵（id 1, 位置 (1000,400)）の真下 gap の位置へ動かす。
void approach(Battle& b, double gap) { CHECK(moveTo(b, 0, Vec2{1000.0, 400.0 + gap})); }

// 損害が大きい設定（双方 attack 100 / defense 0 の対称）。
BattleConfig bloodyConfig() {
    return makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
}
}  // namespace

// ---- 視界 ----

TEST(isVisible_own_team_always_enemy_far_is_hidden) {
    Battle b(fastConfig());
    CHECK(b.isVisible(0, 0));
    CHECK(b.isVisible(1, 1));
    CHECK(!b.isVisible(0, 1));
    CHECK(!b.isVisible(1, 0));
    CHECK_EQ(b.nearestVisibleEnemy(0), -1);
    CHECK_EQ(b.nearestVisibleEnemy(1), -1);
}

TEST(isVisible_search_radius_boundary_inclusive) {
    Battle b(fastConfig());
    approach(b, 300.0);  // ちょうど kSearchRadius
    CHECK(b.isVisible(0, 1));
    CHECK(b.isVisible(1, 0));  // 敵側からも見える
    Battle c(fastConfig());
    approach(c, 301.0);
    CHECK(!c.isVisible(0, 1));
    CHECK(!c.isVisible(1, 0));
}

// ---- 索敵半径は速度で変わる（遅いほど広い）----

TEST(searchRadiusFor_by_speed_level) {
    CHECK(near(searchRadiusFor(4), 300.0));
    CHECK(near(searchRadiusFor(3), 330.0));
    CHECK(near(searchRadiusFor(2), 360.0));
    CHECK(near(searchRadiusFor(1), 390.0));
    CHECK(near(searchRadiusFor(0), 420.0));
    CHECK(near(searchRadiusFor(4), kSearchRadius));
    CHECK(near(kSearchSlowBonusPerLevel, 0.1));
}

TEST(searchRadiusFor_clamps_level_to_0_to_4) {
    CHECK(near(searchRadiusFor(9), 300.0));
    CHECK(near(searchRadiusFor(5), 300.0));
    CHECK(near(searchRadiusFor(-1), 420.0));
    CHECK(near(searchRadiusFor(-100), 420.0));
}

TEST(isVisible_speed0_sees_420_but_speed4_does_not) {
    Battle b(fastConfig());
    approach(b, 420.0);
    CHECK_EQ(F(b, 0).speedLevel, 4);
    CHECK(!b.isVisible(0, 1));  // 速度 4 は半径 300
    CHECK(b.setSpeed(0, 0));
    CHECK(b.isVisible(0, 1));   // 速度 0 は半径 420（境界は含む）
    CHECK(b.setSpeed(0, 4));
    CHECK(!b.isVisible(0, 1));  // 速度を戻せば見えなくなる
}

TEST(isVisible_speed0_boundary_420_inclusive_421_hidden) {
    Battle b(fastConfig());
    approach(b, 421.0);
    CHECK(b.setSpeed(0, 0));
    CHECK(!b.isVisible(0, 1));
    Battle c(fastConfig());
    approach(c, 420.0);
    CHECK(c.setSpeed(0, 0));
    CHECK(c.isVisible(0, 1));
}

TEST(isVisible_boundary_for_each_speed_level) {
    for (int level = 0; level <= 4; ++level) {
        double r = searchRadiusFor(level);
        Battle in(fastConfig());
        approach(in, r);
        CHECK(in.setSpeed(0, level));
        CHECK(in.isVisible(0, 1));
        Battle out(fastConfig());
        approach(out, r + 1.0);
        CHECK(out.setSpeed(0, level));
        CHECK(!out.isVisible(0, 1));
    }
}

TEST(isVisible_speed4_unchanged_300_boundary) {
    Battle b(fastConfig());
    approach(b, 300.0);
    CHECK(b.isVisible(0, 1));
    Battle c(fastConfig());
    approach(c, 301.0);
    CHECK(!c.isVisible(0, 1));
}

TEST(isVisible_enemy_side_speed_widens_enemy_view_only) {
    Battle b(fastConfig());
    approach(b, 400.0);
    CHECK(!b.isVisible(0, 1));
    CHECK(!b.isVisible(1, 0));
    CHECK(b.setSpeed(1, 0));        // 敵艦隊 id 1 を速度 0 に
    CHECK(b.isVisible(1, 0));       // 敵からは見える
    CHECK(!b.isVisible(0, 1));      // 味方（速度 4）からはまだ見えない
}

TEST(isVisible_each_fleet_uses_its_own_speed) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));  // id 2（速度 4）
    CHECK(moveTo(b, 2, Vec2{1000.0, 800.0}));  // 敵まで 400
    CHECK(!b.isVisible(0, 1));
    CHECK(b.setSpeed(0, 0));  // 遠い親を遅くしても、親は 3200 離れていて見えない
    CHECK(!b.isVisible(0, 1));
    CHECK(b.setSpeed(2, 0));  // 近い分隊が遅くなると見える
    CHECK(b.isVisible(0, 1));
    CHECK(b.setSpeed(2, 3));  // 半径 330 < 400
    CHECK(!b.isVisible(0, 1));
}

TEST(fireMissile_follows_speed_dependent_visibility) {
    Battle b(fastConfig());
    approach(b, 420.0);  // 射程 500 内
    CHECK(!b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 30);
    CHECK(b.setSpeed(0, 0));
    CHECK(b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 29);
}

TEST(isVisible_seen_by_any_fleet_of_the_team) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{1000.0, 700.0}));
    CHECK(b.isVisible(0, 1));  // 親は遠いままでも、分隊が見ていれば見える
    CHECK(near(F(b, 0).pos.y, 3600.0));
}

TEST(nearestVisibleEnemy_picks_closest_visible_in_range) {
    Battle b(fastConfig(3));  // 味方 id 0..2、敵 id 3..5（x=500,1000,1500、y=400）
    CHECK(moveTo(b, 1, Vec2{720.0, 420.0}));
    // 敵 p2=id 4(500,400) まで約 221、敵 p1=id 3(1000,400) まで約 281、どちらも視界内
    CHECK(b.isVisible(0, 3));
    CHECK(b.isVisible(0, 4));
    CHECK(!b.isVisible(0, 5));
    CHECK_EQ(b.nearestVisibleEnemy(1), 4);  // 初期配置: 敵 p2(id 4) が x=500
    CHECK_EQ(b.nearestVisibleEnemy(0), -1);  // 艦隊 0 は遠く、射程内に敵がいない
}

TEST(nearestVisibleEnemy_respects_missile_range) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{1000.0, 700.0}));
    CHECK(moveTo(b, 0, Vec2{1000.0, 900.0}));  // 敵まで 500（境界）
    CHECK_EQ(b.nearestVisibleEnemy(0), 1);
    CHECK(moveTo(b, 0, Vec2{1000.0, 901.0}));  // 501、敵は見えているが射程外
    CHECK(b.isVisible(0, 1));
    CHECK_EQ(b.nearestVisibleEnemy(0), -1);
}

// ---- ミサイル発射 ----

TEST(fireMissile_success_consumes_ammo_and_adds_missile) {
    Battle b(fastConfig());
    approach(b, 200.0);
    CHECK(b.missiles().empty());
    CHECK(b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 29);
    CHECK_EQ(b.missiles().size(), 1u);
    const Missile& m = b.missiles()[0];
    CHECK_EQ(m.team, 0);
    CHECK_EQ(m.targetFleetId, 1);
    CHECK(m.alive);
}

TEST(fireMissile_fails_when_enemy_not_visible_and_changes_nothing) {
    Battle b(fastConfig());
    CHECK(!b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 30);
    CHECK(b.missiles().empty());
    approach(b, 301.0);  // 射程内だが見えない
    CHECK(!b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 30);
    CHECK(b.missiles().empty());
}

TEST(fireMissile_out_of_range_even_if_visible) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));  // id 2 が視界を作る
    CHECK(moveTo(b, 2, Vec2{1000.0, 700.0}));
    CHECK(moveTo(b, 0, Vec2{1000.0, 901.0}));
    CHECK(b.isVisible(0, 1));
    size_t before = b.missiles().size();
    CHECK(!b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 30);  // 500 隻の分隊は 0 発なので親は 30 のまま
    CHECK_EQ(b.missiles().size(), before);
    CHECK(moveTo(b, 0, Vec2{1000.0, 900.0}));  // ちょうど 500 は撃てる
    CHECK(b.fireMissile(0, 1));
}

TEST(fireMissile_visible_via_other_fleet_but_shooter_in_range) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));
    CHECK(moveTo(b, 2, Vec2{1000.0, 700.0}));
    CHECK(moveTo(b, 0, Vec2{1000.0, 850.0}));  // 450、自分の視界外でも仲間が見ている
    CHECK(b.fireMissile(0, 1));
}

TEST(fireMissile_rejects_friendly_self_and_unknown_ids) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));  // id 2（味方）
    approach(b, 200.0);
    CHECK(!b.fireMissile(0, 2));
    CHECK(!b.fireMissile(0, 0));
    CHECK(!b.fireMissile(0, 99));
    CHECK(!b.fireMissile(0, -1));
    CHECK(!b.fireMissile(99, 1));
    CHECK(!b.fireMissile(-1, 1));
    CHECK_EQ(F(b, 0).missiles, 30);
    CHECK(b.missiles().empty());
}

TEST(fireMissile_runs_out_of_ammo) {
    Battle b(fastConfig());
    approach(b, 200.0);
    int fired = F(b, 0).missiles;
    CHECK_EQ(fired, 30);
    for (int i = 0; i < fired; ++i) CHECK(b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK_EQ(b.missiles().size(), 30u);
    CHECK(!b.fireMissile(0, 1));
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK_EQ(b.missiles().size(), 30u);
}

TEST(enemy_team_can_fire_too) {
    Battle b(fastConfig());
    approach(b, 200.0);
    CHECK(b.fireMissile(1, 0));
    CHECK_EQ(F(b, 1).missiles, 29);
    CHECK_EQ(b.missiles()[0].team, 1);
    CHECK_EQ(b.missiles()[0].targetFleetId, 0);
}

// ---- ミサイルの飛行と命中 ----

TEST(missile_homes_in_at_missile_speed) {
    Battle b(fastConfig());
    approach(b, 200.0);
    CHECK(b.fireMissile(0, 1));
    double before = dist(b.missiles()[0].pos, F(b, 1).pos);
    CHECK(before > kMissileSpeed / kTicksPerSec + kMissileHitRadius);
    b.tick();
    double after = dist(b.missiles()[0].pos, F(b, 1).pos);
    CHECK(near(before - after, kMissileSpeed / kTicksPerSec, 1e-6));
    CHECK(b.missiles()[0].alive);
    CHECK_EQ(F(b, 1).ships, 15000);  // まだ当たっていない
}

TEST(missile_hit_reduces_target_ships_by_missileDamage) {
    // 味方 attack 60、敵 defense 100
    Battle b(makeConfig(1, StatusAllocation{40, 0, 60}, StatusAllocation{0, 100, 0}));
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    CHECK(b.fireMissile(0, 1));
    runSeconds(b, 3);
    CHECK_EQ(F(b, 1).ships, 15000 - missileDamage(60, 100));
    CHECK(F(b, 1).alive);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 0).ships, 15000);  // 撃った側は無傷
}

TEST(missile_damage_uses_shooters_attack_and_targets_defense) {
    Battle b(makeConfig(1, StatusAllocation{0, 10, 20}, StatusAllocation{0, 30, 40}));
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    CHECK(b.fireMissile(1, 0));  // 敵が撃つ: 攻撃 40 対 味方の防御 10
    runSeconds(b, 3);
    CHECK_EQ(F(b, 0).ships, 15000 - missileDamage(40, 10));
    CHECK_EQ(F(b, 1).ships, 15000);
}

// ---- 分隊 ----

TEST(split_500_by_2_success) {
    Battle b(BattleConfig{});
    CHECK(b.setSpeed(0, 2));
    CHECK(b.setDestination(0, Vec2{1000.0, 3000.0}));
    runSeconds(b, 1);  // 位置を初期位置からずらす
    Vec2 p = F(b, 0).pos;
    CHECK(b.splitSquadron(0, 500, 2));
    CHECK_EQ(b.fleets().size(), 4u);
    CHECK_EQ(F(b, 0).ships, 15000 - 1000);
    CHECK_EQ(F(b, 0).missiles, 30);  // 500 隻の分隊は 0 発なので親の弾は減らない
    for (int i = 2; i <= 3; ++i) {
        const Fleet& s = b.fleets()[static_cast<size_t>(i)];
        CHECK_EQ(s.id, i);
        CHECK_EQ(s.team, 0);
        CHECK_EQ(s.player, 1);
        CHECK_EQ(s.index, i);  // 既存最大 index 1 の次から 2, 3
        CHECK_EQ(s.ships, 500);
        CHECK_EQ(s.missiles, 0);  // min(30, initialMissiles(500)=0)
        CHECK_EQ(s.speedLevel, 2);
        CHECK(!s.hasDest);
        CHECK(s.alive);
        CHECK(near(s.pos.x, p.x));
        CHECK(near(s.pos.y, p.y));
    }
    CHECK(F(b, 0).hasDest);  // 親の目的地はそのまま
    // 続けて切り出すと index は 4 から
    CHECK(b.splitSquadron(0, 500, 1));
    CHECK_EQ(F(b, 4).index, 4);
    CHECK_EQ(F(b, 4).id, 4);
}

TEST(split_enemy_team_and_other_player_numbering) {
    BattleConfig c;
    c.playersPerTeam = 3;
    Battle b(c);  // 味方 0..2、敵 3..5
    CHECK(b.splitSquadron(4, 1000, 1));  // 敵 player 2
    CHECK_EQ(b.fleets().size(), 7u);
    const Fleet& s = F(b, 6);
    CHECK_EQ(s.team, 1);
    CHECK_EQ(s.player, 2);
    CHECK_EQ(s.index, 2);
    CHECK_EQ(s.ships, 1000);
    CHECK_EQ(s.missiles, initialMissiles(1000));  // 2 発
    CHECK_EQ(F(b, 4).ships, 15000 - 1000);
    CHECK_EQ(F(b, 4).missiles, 30 - 2);  // 分隊に移した分だけ親が減る
}

TEST(split_rejects_bad_sizes_and_changes_nothing) {
    Battle b(BattleConfig{});
    CHECK(!b.splitSquadron(0, 501, 1));     // 500 の倍数でない
    CHECK(!b.splitSquadron(0, 0, 1));
    CHECK(!b.splitSquadron(0, -500, 1));
    CHECK(!b.splitSquadron(0, 500, 0));
    CHECK(!b.splitSquadron(0, 500, -1));
    CHECK(!b.splitSquadron(0, 15500, 1));   // 親より大きい
    CHECK(!b.splitSquadron(-1, 500, 1));
    CHECK(!b.splitSquadron(99, 500, 1));
    CHECK_EQ(b.fleets().size(), 2u);
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 0).missiles, 30);
}

TEST(split_must_leave_at_least_one_ship) {
    Battle b(BattleConfig{});
    CHECK(!b.splitSquadron(0, 15500, 1));
    CHECK(b.splitSquadron(0, 14000, 1));     // 1000 隻残る
    CHECK_EQ(F(b, 0).ships, 1000);
    // 分隊 14000 から: 7000×2 = 14000 は親の ships と等しいので不可、7000×1 は可
    CHECK(!b.splitSquadron(2, 7000, 2));
    CHECK(b.splitSquadron(2, 7000, 1));
    CHECK_EQ(F(b, 2).ships, 7000);
    CHECK(!b.splitSquadron(2, 7000, 1));     // 7000 の親から 7000 は不可（等しい）
    CHECK_EQ(F(b, 2).ships, 7000);
    CHECK(b.splitSquadron(2, 500, 1));
    CHECK_EQ(F(b, 2).ships, 6500);
}

TEST(split_missiles_are_min_of_parent_and_initial) {
    Battle b(fastConfig());
    approach(b, 200.0);
    for (int i = 0; i < 29; ++i) CHECK(b.fireMissile(0, 1));  // 親の弾 1 発
    CHECK_EQ(F(b, 0).missiles, 1);
    CHECK(b.splitSquadron(0, 7000, 1));  // initialMissiles(7000) = 14 だが親は 1 発
    CHECK_EQ(F(b, 2).missiles, 1);
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK_EQ(F(b, 0).ships, 8000);
}

TEST(split_fleet_cap_is_20_alive_fleets_per_player) {
    BattleConfig c;
    c.playersPerTeam = 3;
    Battle b(c);
    CHECK(!b.splitSquadron(0, 500, 20));   // 1 + 20 > 20
    CHECK_EQ(aliveFleets(b, 0, 1), 1);
    CHECK(b.splitSquadron(0, 500, 19));    // ちょうど 20
    CHECK_EQ(aliveFleets(b, 0, 1), kMaxFleets);
    CHECK(!b.splitSquadron(0, 500, 1));    // 21 個目は不可
    CHECK_EQ(aliveFleets(b, 0, 1), kMaxFleets);
    CHECK_EQ(F(b, 0).ships, 15000 - 19 * 500);
    // 上限は player ごと。別の player は切り出せる
    CHECK(b.splitSquadron(1, 500, 1));
    CHECK_EQ(aliveFleets(b, 0, 2), 2);
}

// ---- 勝敗 ----

TEST(winner_is_undecided_at_start_and_while_fighting) {
    Battle b(fastConfig());
    CHECK_EQ(b.winner(), -1);
    approach(b, 200.0);
    CHECK(b.fireMissile(0, 1));
    runSeconds(b, 3);
    CHECK(F(b, 1).alive);
    CHECK_EQ(b.winner(), -1);
}

TEST(leader_destroyed_makes_other_team_win) {
    // 味方 attack 100、敵 defense 0: 1 発 900、30 発で 27000 > 15000
    Battle c(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(moveTo(c, 0, Vec2{1000.0, 600.0}));
    for (int i = 0; i < 30; ++i) CHECK(c.fireMissile(0, 1));
    runSeconds(c, 5);
    CHECK(!F(c, 1).alive);
    CHECK(F(c, 1).ships <= 0);
    CHECK(F(c, 0).alive);
    CHECK_EQ(c.winner(), 0);
    CHECK_EQ(aliveMissiles(c), 0);
    // 決着後も tick は呼べて、勝者は変わらない
    runSeconds(c, 1);
    CHECK_EQ(c.winner(), 0);
}

TEST(leader_destroyed_on_ally_side_makes_enemy_win) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 0, 100}));
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    for (int i = 0; i < 30; ++i) CHECK(b.fireMissile(1, 0));
    runSeconds(b, 5);
    CHECK(!F(b, 0).alive);
    CHECK_EQ(b.winner(), 1);
}

TEST(both_leaders_die_in_same_tick_returns_team_0) {
    Battle b(bloodyConfig());  // 完全に対称
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    for (int i = 0; i < 30; ++i) {
        CHECK(b.fireMissile(0, 1));
        CHECK(b.fireMissile(1, 0));
    }
    runSeconds(b, 5);
    CHECK(!F(b, 0).alive);
    CHECK(!F(b, 1).alive);
    CHECK_EQ(b.winner(), 0);
}

TEST(losing_a_squadron_does_not_decide_the_battle) {
    // 敵の分隊（index 2）を 1 発で沈める: 味方 attack 100、敵 defense 0 -> 900 >= 500
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 500, 1));  // id 2
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    CHECK(b.fireMissile(0, 2));
    CHECK(b.fireMissile(0, 2));  // 同じ分隊へもう 1 発（先に沈めば消える）
    runSeconds(b, 3);
    CHECK(!F(b, 2).alive);
    CHECK(F(b, 2).ships <= 0);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK(F(b, 1).alive);  // リーダーは無事
    CHECK_EQ(b.winner(), -1);
}

TEST(dead_fleet_rejects_all_operations) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 500, 1));  // 敵の分隊 id 2
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    CHECK(b.fireMissile(0, 2));
    runSeconds(b, 3);
    CHECK(!F(b, 2).alive);
    CHECK(!b.setDestination(2, Vec2{10.0, 10.0}));
    CHECK(!b.setSpeed(2, 1));
    CHECK(!b.isVisible(0, 2));   // 近くにいても死んだ艦隊は見えない
    CHECK(!b.isVisible(1, 2));   // 自陣営でも死んでいれば false
    CHECK(!b.fireMissile(2, 0));
    CHECK(!b.fireMissile(0, 2)); // 死んだ目標
    CHECK(!b.splitSquadron(2, 500, 1));
    CHECK_EQ(b.nearestVisibleEnemy(2), -1);
}
