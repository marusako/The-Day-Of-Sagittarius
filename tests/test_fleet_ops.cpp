// 段階 2: 視界・ミサイル・分隊・勝敗。
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 1 対 1。味方の艦隊 0 を敵（id 1, 位置 (1000,400)）の真下 gap の位置へ動かす。
void approach(Battle& b, double gap) { CHECK(moveTo(b, 0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + gap})); }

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
    CHECK(near(searchRadiusFor(3), 325.0));
    CHECK(near(searchRadiusFor(2), 350.0));
    CHECK(near(searchRadiusFor(1), 375.0));
    CHECK(near(searchRadiusFor(0), 400.0));
    CHECK(near(searchRadiusFor(4), kSearchRadius));
    CHECK(near(kSearchSlowBonusPerLevel, 1.0 / 12.0));
}

TEST(searchRadiusFor_clamps_level_to_0_to_4) {
    CHECK(near(searchRadiusFor(9), 300.0));
    CHECK(near(searchRadiusFor(5), 300.0));
    CHECK(near(searchRadiusFor(-1), 400.0));
    CHECK(near(searchRadiusFor(-100), 400.0));
}

TEST(isVisible_speed0_sees_400_but_speed4_does_not) {
    Battle b(fastConfig());
    approach(b, 400.0);
    CHECK_EQ(F(b, 0).speedLevel, 4);
    CHECK(!b.isVisible(0, 1));  // 速度 4 は半径 300
    CHECK(b.setSpeed(0, 0));
    CHECK(b.isVisible(0, 1));   // 速度 0 は半径 400（境界は含む）
    CHECK(b.setSpeed(0, 4));
    CHECK(!b.isVisible(0, 1));  // 速度を戻せば見えなくなる
}

TEST(isVisible_speed0_boundary_400_inclusive_401_hidden) {
    Battle b(fastConfig());
    approach(b, 401.0);
    CHECK(b.setSpeed(0, 0));
    CHECK(!b.isVisible(0, 1));
    Battle c(fastConfig());
    approach(c, 400.0);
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
    CHECK(b.splitSquadron(0, 1));  // id 2（速度 4）
    CHECK(moveTo(b, 2, Vec2{2500.0, 1250.0}));  // 敵まで 250
    CHECK_EQ(F(b, 2).speedLevel, 0);  // 分隊は到着すると速度 0。視界は 300 固定なので 250 先の敵が見える
    CHECK(b.isVisible(0, 1));
    CHECK(!b.setSpeed(2, 3));  // 分隊の速度は変えられない
    CHECK(b.isVisible(0, 1));
    CHECK(b.setSpeed(0, 0));  // 遠い親を遅くしても、親は離れていて自分では見えない（分隊は見える）
    CHECK(b.isVisible(0, 1));
}

TEST(isVisible_seen_by_any_fleet_of_the_team) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{2500.0, 1300.0}));
    CHECK(b.isVisible(0, 1));  // 親は遠いままでも、分隊が見ていれば見える
    CHECK(near(F(b, 0).pos.y, allyBaseYFor(1)));
}

TEST(nearestVisibleEnemy_picks_closest_visible_in_range) {
    Battle b(fastConfig(3));  // 味方 id 0..2、敵 id 3..5（x=500,1000,1500、y=400）
    CHECK(b.warpFleet(4, Vec2{mapWidthFor(3) / 2.0 - 500.0, enemyBaseYFor(3)}));  // 敵 p2 を敵 p1 の 500 西へ
    CHECK(moveTo(b, 1, Vec2{mapWidthFor(3) / 2.0 - 280.0, enemyBaseYFor(3) + 20.0}));
    // 敵 p2=id 4(500,400) まで約 221、敵 p1=id 3(1000,400) まで約 281、どちらも視界内
    CHECK(b.isVisible(0, 3));
    CHECK(b.isVisible(0, 4));
    CHECK(!b.isVisible(0, 5));
    CHECK_EQ(b.nearestVisibleEnemy(1), 4);  // 初期配置: 敵 p2(id 4) が x=500
    CHECK_EQ(b.nearestVisibleEnemy(0), -1);  // 艦隊 0 は遠く、射程内に敵がいない
}

TEST(nearestVisibleEnemy_respects_missile_range) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{2500.0, 1300.0}));
    CHECK(moveTo(b, 0, Vec2{2500.0, 1900.0}));  // 敵まで 900（境界）
    CHECK_EQ(b.nearestVisibleEnemy(0), 1);
    CHECK(moveTo(b, 0, Vec2{2500.0, 1901.0}));  // 901、敵は見えているが射程外
    CHECK(b.isVisible(0, 1));
    CHECK_EQ(b.nearestVisibleEnemy(0), -1);
}

// ---- ミサイル発射 ----

TEST(fireMissile_fails_when_enemy_not_visible_and_changes_nothing) {
    Battle b(fastConfig());
    CHECK(!b.fireTorpid(0, 1));
    CHECK(b.torpids().empty());
    approach(b, 301.0);  // 射程内だが見えない
    CHECK(!b.fireTorpid(0, 1));
    CHECK(b.torpids().empty());
}

TEST(fireMissile_rejects_friendly_self_and_unknown_ids) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2（味方）
    approach(b, 200.0);
    CHECK(!b.fireTorpid(0, 2));
    CHECK(!b.fireTorpid(0, 0));
    CHECK(!b.fireTorpid(0, 99));
    CHECK(!b.fireTorpid(0, -1));
    CHECK(!b.fireTorpid(99, 1));
    CHECK(!b.fireTorpid(-1, 1));
    CHECK(b.torpids().empty());
}

// ---- ミサイルの飛行と命中 ----

// ---- 分隊 ----

TEST(split_by_2_success) {
    Battle b(BattleConfig{});
    CHECK(b.setSpeed(0, 2));
    CHECK(b.setDestination(0, Vec2{2000.0, 6600.0}));
    runSeconds(b, 1);  // 位置を初期位置からずらす
    Vec2 p = F(b, 0).pos;
    CHECK(b.splitSquadron(0, 2));
    CHECK_EQ(b.fleets().size(), 4u);
    CHECK_EQ(F(b, 0).ships, 15000);  // 親は減らない
    for (int i = 2; i <= 3; ++i) {
        const Fleet& s = b.fleets()[static_cast<size_t>(i)];
        CHECK_EQ(s.id, i);
        CHECK_EQ(s.team, 0);
        CHECK_EQ(s.player, 1);
        CHECK_EQ(s.index, i);  // 既存最大 index 1 の次から 2, 3
        CHECK_EQ(s.ships, kSquadHp);
        CHECK_EQ(s.speedLevel, 0);  // 発艦直後の分隊は 0
        CHECK(!s.hasDest);
        CHECK(s.alive);
        CHECK(dist(s.pos, p) <= kFleetCircleRadius + 1e-6);  // 親の円の中
    }
    CHECK(F(b, 0).hasDest);  // 親の目的地はそのまま
    // 続けて切り出すと index は 4 から
    CHECK(b.splitSquadron(0, 1));
    CHECK_EQ(F(b, 4).index, 4);
    CHECK_EQ(F(b, 4).id, 4);
}

TEST(split_enemy_team_and_other_player_numbering) {
    BattleConfig c;
    c.playersPerTeam = 3;
    Battle b(c);  // 味方 0..2、敵 3..5
    CHECK(b.splitSquadron(4, 1));  // 敵 player 2
    CHECK_EQ(b.fleets().size(), 7u);
    const Fleet& s = F(b, 6);
    CHECK_EQ(s.team, 1);
    CHECK_EQ(s.player, 2);
    CHECK_EQ(s.index, 2);
    CHECK_EQ(s.ships, kSquadHp);
    CHECK_EQ(F(b, 4).ships, 15000);
}

TEST(split_rejects_bad_sizes_and_changes_nothing) {
    Battle b(BattleConfig{});
    CHECK(!b.splitSquadron(0, 0));
    CHECK(!b.splitSquadron(0, -1));
    CHECK(!b.splitSquadron(0, 20));  // 上限超え
    CHECK(!b.splitSquadron(-1, 1));
    CHECK(!b.splitSquadron(99, 1));
    CHECK_EQ(b.fleets().size(), 2u);
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(split_does_not_depend_on_parent_ship_count) {
    Battle b(BattleConfig{});
    CHECK(b.splitSquadron(0, 1));
    CHECK(!b.splitSquadron(2, 2));  // 分隊（index >= 2）からは発艦できない
    CHECK_EQ(aliveFleets(b, 0, 1), 2);
}

TEST(split_fleet_cap_is_20_alive_fleets_per_player) {
    BattleConfig c;
    c.playersPerTeam = 3;
    Battle b(c);
    CHECK(!b.splitSquadron(0, 20));   // 1 + 20 > 20
    CHECK_EQ(aliveFleets(b, 0, 1), 1);
    CHECK(b.splitSquadron(0, 19));    // ちょうど 20
    CHECK_EQ(aliveFleets(b, 0, 1), kMaxFleets);
    CHECK(!b.splitSquadron(0, 1));    // 21 個目は不可
    CHECK_EQ(aliveFleets(b, 0, 1), kMaxFleets);
    CHECK_EQ(F(b, 0).ships, 15000);
    // 上限は player ごと。別の player は切り出せる
    CHECK(b.splitSquadron(1, 1));
    CHECK_EQ(aliveFleets(b, 0, 2), 2);
}

// ---- 勝敗 ----

TEST(leader_destroyed_makes_other_team_win) {
    // 段階 41: 旗艦はレーザーで沈める。味方 attack 100、敵 defense 0 の線が続けて当たる。
    Battle c(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(moveTo(c, 0, Vec2{2500.0, 1200.0}));
    CHECK(c.fireCannon(0, 1));
    runSeconds(c, 60);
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
    CHECK(moveTo(b, 0, Vec2{2500.0, 1200.0}));
    CHECK(b.fireCannon(1, 0));
    runSeconds(b, 60);
    CHECK(!F(b, 0).alive);
    CHECK_EQ(b.winner(), 1);
}

TEST(both_leaders_die_in_same_tick_returns_team_0) {
    Battle b(bloodyConfig());  // 完全に対称
    CHECK(moveTo(b, 0, Vec2{2500.0, 1200.0}));
    // 段階 41: 旗艦はレーザーで撃ち合う。線は fleet id の順に当たるので、同じ回の最後の一撃は味方（id 0）が先に当たり、
    // 敵旗艦が沈んだ時点で敵の線は切れる。どちらにせよ決着は team 0 の勝ちで、敵旗艦は沈む。
    CHECK(b.fireCannon(0, 1));
    CHECK(b.fireCannon(1, 0));
    runSeconds(b, 60);
    CHECK(!F(b, 1).alive);
    CHECK_EQ(b.winner(), 0);
}

