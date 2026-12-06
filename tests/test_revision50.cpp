// 段階 108（修正 50）: 艦隊の速度 0〜4、視界の固定、レーザーの火力の速度倍率、TORPID の最大 2 発、レーザー自動 OFF の判定。
// 仕様は docs/plans/61-revision50.md。拡大は test_revision49.cpp、yuki は test_cheat.cpp、重なる線は test_revision42.cpp。
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "core/rules.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev50_laser_speed_factor_is_1_to_0_8) {
    const double want[] = {1.0, 0.95, 0.9, 0.85, 0.8};
    for (int s = 0; s <= 4; ++s) CHECK(near(laserSpeedFactor(s), want[s], 1e-12));
    CHECK(near(laserSpeedFactor(-3), 1.0, 1e-12));  // 範囲外は端の値
    CHECK(near(laserSpeedFactor(9), 0.8, 1e-12));
}

namespace {
// 味方旗艦 0（攻撃 100）が速度 speed で、近くの敵旗艦 1（防御 0）へ 30 tick 撃ったときの敵の減り。
int loseIn30Ticks(int speed) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    widenSight(c, 1000);
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 2500.0}));
    CHECK(b.setSpeed(0, speed));
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 30; ++i) b.tick();
    return 15000 - F(b, 1).ships;
}
}  // namespace

TEST(rev50_laser_damage_follows_the_shooters_speed) {
    // 攻撃 100・防御 0・倍率 10 で毎秒 1000。速度 0..4 で 1.0 / 0.95 / 0.9 / 0.85 / 0.8 倍。
    const int want[] = {1000, 950, 900, 850, 800};
    for (int s = 0; s <= 4; ++s) CHECK_EQ(loseIn30Ticks(s), want[s]);
}

TEST(rev50_game_default_sight_does_not_change_with_speed) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune = gameDefaultTuning();
    Battle b(c);
    for (int s = 0; s <= kMaxSpeed; ++s) {
        CHECK(b.setSpeed(0, s));
        CHECK(near(b.searchRadiusOf(0), 200.0));  // 直径 2 マス
    }
}

TEST(rev50_fleet_speed_is_0_to_4_and_squad_speed_is_5_and_6) {
    BattleConfig c = movingConfig();
    Battle b(c);
    CHECK(b.setSpeed(0, 9));
    CHECK_EQ(F(b, 0).speedLevel, 4);
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.setDestination(2, Vec2{2500.0, 4000.0}));
    CHECK_EQ(F(b, 2).speedLevel, 5);  // 分隊の移動
    CHECK(b.orderGather(2));
    CHECK_EQ(F(b, 2).speedLevel, 6);  // 集合
}

TEST(rev50_hasVisibleEnemyFlagship) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    CHECK(!hasVisibleEnemyFlagship(b, 0));  // 遠い
    CHECK(b.warpFleet(1, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 200.0}));
    CHECK(hasVisibleEnemyFlagship(b, 0));
    CHECK(b.warpFleet(1, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 2000.0}));
    CHECK(!hasVisibleEnemyFlagship(b, 0));  // 視界の外へ出た
    CHECK(!hasVisibleEnemyFlagship(b, 99));
}

namespace {
// 味方旗艦 0 の近くに敵分隊を n 個、距離 約 100 から 30 ずつ遠くへ置く（ミサイルの射程 900 の中・視界の中）。戻り値は敵分隊の id の並び。
std::vector<int> placeEnemySquads(Battle& b, int n) {
    std::vector<int> ids;
    for (int i = 0; i < n; ++i) {
        CHECK(b.splitSquadron(1, 1));
        const int id = b.fleets().back().id;
        ids.push_back(id);
    }
    for (int i = 0; i < n; ++i) CHECK(b.warpFleet(ids[static_cast<size_t>(i)], Vec2{F(b, 0).pos.x + 20.0 * (n - i), F(b, 0).pos.y - 100.0 - 30.0 * i}));
    CHECK(b.warpFleet(1, Vec2{F(b, 0).pos.x + 800.0, F(b, 0).pos.y - 800.0}));
    return ids;
}
}  // namespace

TEST(rev50_torpid_without_lock_fires_at_the_nearest_two_squads) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    const std::vector<int> ids = placeEnemySquads(b, 4);
    for (int id : ids) CHECK(b.isVisible(0, id));
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(b), 2);  // 3 つ以上いても 2 発まで
    // 撃たれたのは最寄りの 2 つ
    std::vector<std::pair<double, int>> byDist;
    for (int id : ids) byDist.push_back({std::hypot(F(b, 0).pos.x - F(b, id).pos.x, F(b, 0).pos.y - F(b, id).pos.y), id});
    std::sort(byDist.begin(), byDist.end());
    std::vector<int> fired;
    for (const Missile& m : b.missiles())
        if (m.alive) fired.push_back(m.targetFleetId);
    std::sort(fired.begin(), fired.end());
    std::vector<int> nearestTwo = {byDist[0].second, byDist[1].second};
    std::sort(nearestTwo.begin(), nearestTwo.end());
    CHECK(fired == nearestTwo);
}

TEST(rev50_torpid_with_a_usable_lock_fires_only_at_the_lock) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    const std::vector<int> ids = placeEnemySquads(b, 4);
    CHECK(orderTorpidAt(b, 0, std::vector<int>{ids[3]}));
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, ids[3]);
}

TEST(rev50_torpid_with_a_dead_lock_falls_back_to_the_nearest_two) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    const std::vector<int> ids = placeEnemySquads(b, 3);
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(ids[2])].alive = false;
    s.fleets[static_cast<size_t>(ids[2])].ships = 0;
    Battle d(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, d));
    CHECK(orderTorpidAt(d, 0, std::vector<int>{ids[2]}));  // ロックした分隊は沈んでいる
    CHECK_EQ(aliveMissiles(d), 2);
}

TEST(rev50_torpid_with_no_squad_in_range_fires_nothing) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    CHECK(!orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(b), 0);
}
