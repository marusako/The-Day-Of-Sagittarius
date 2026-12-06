// 段階 109（修正 51）: 分隊から分隊を出す、分隊の視界 1.5 マス、敵への追従。仕様は docs/plans/62-revision51.md。
#include <cmath>
#include <vector>

#include "core/save.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev51_squad_can_launch_squads_around_itself) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.warpFleet(2, Vec2{2500.0, 5000.0}));
    CHECK(b.splitSquadron(2, 2));  // id 3, 4 は分隊 2 のまわり
    for (int id : {3, 4}) {
        CHECK_EQ(F(b, id).ships, 1);
        CHECK(F(b, id).index >= 2);
        CHECK(std::hypot(F(b, id).pos.x - 2500.0, F(b, id).pos.y - 5000.0) <= b.tune().fleetCircleRadius + 1e-9);
        CHECK(!F(b, id).hasDest);
        CHECK_EQ(F(b, id).followTarget, -1);
    }
    CHECK_EQ(aliveFleets(b, 0, 1), 4);  // 艦隊 + 分隊 3
}

TEST(rev51_fleet_cap_20_still_applies_to_squads_launching_squads) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.splitSquadron(2, 18));  // 艦隊 + 分隊 1 + 18 = 20
    CHECK_EQ(aliveFleets(b, 0, 1), 20);
    CHECK(!b.splitSquadron(2, 1));
    CHECK(!splitFailureReason(b, 2, 1).empty());
}

TEST(rev51_squad_sight_default_is_1_5_cells) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune = gameDefaultTuning();
    Battle b(c);
    CHECK(b.splitSquadron(0, 1));
    CHECK(near(b.searchRadiusOf(2), 150.0));
}

namespace {
// 味方旗艦 0 のすぐ近くに敵旗艦 1 がいる（互いに見える）。視界は広げておく。
Battle chaseScene() {
    BattleConfig c = movingConfig();
    widenSight(c, 600);
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 4000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3700.0}));
    return b;
}
}  // namespace

TEST(rev51_follow_needs_a_visible_enemy) {
    Battle b = chaseScene();
    CHECK(b.orderFollow(0, 1));
    CHECK(!b.orderFollow(0, 0));  // 自分
    CHECK(b.splitSquadron(0, 1));
    CHECK(!b.orderFollow(2, 0));  // 味方
    CHECK(b.warpFleet(1, Vec2{2500.0, 100.0}));
    CHECK(!b.isVisible(0, 1));
    CHECK(!b.orderFollow(0, 1));  // 見えない
    CHECK(!b.orderFollow(0, 99));
}

TEST(rev51_destination_follows_the_target) {
    Battle b = chaseScene();
    CHECK(b.orderFollow(0, 1));
    CHECK(near(F(b, 0).dest.x, 2500.0) && near(F(b, 0).dest.y, 3700.0));
    CHECK(b.warpFleet(1, Vec2{2700.0, 3600.0}));  // warpFleet は目標側の位置を変えるだけ。追従は 0 側に残る
    b.tick();
    CHECK_EQ(F(b, 0).followTarget, 1);
    CHECK(near(F(b, 0).dest.x, 2700.0) && near(F(b, 0).dest.y, 3600.0));
    CHECK(F(b, 0).hasDest);
}

TEST(rev51_new_orders_cancel_the_follow) {
    Battle b = chaseScene();
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.orderFollow(0, 1));
    CHECK(b.setDestination(0, Vec2{2500.0, 5000.0}));
    CHECK_EQ(F(b, 0).followTarget, -1);
    CHECK(b.orderFollow(0, 1));
    CHECK(b.warpFleet(0, Vec2{2500.0, 4100.0}));
    CHECK_EQ(F(b, 0).followTarget, -1);
    CHECK(b.orderFollow(2, 1));
    CHECK(b.orderGather(2));
    CHECK_EQ(F(b, 2).followTarget, -1);
}

TEST(rev51_follower_closes_in_on_a_moving_target) {
    Battle b = chaseScene();
    CHECK(b.warpFleet(1, Vec2{2500.0, 3500.0}));
    CHECK(b.orderFollow(0, 1));
    const double before = std::hypot(F(b, 0).pos.x - F(b, 1).pos.x, F(b, 0).pos.y - F(b, 1).pos.y);
    for (int i = 0; i < 60; ++i) b.tick();
    const double after = std::hypot(F(b, 0).pos.x - F(b, 1).pos.x, F(b, 0).pos.y - F(b, 1).pos.y);
    CHECK(after < before);
}

TEST(rev51_when_the_target_is_lost_go_to_the_last_seen_place_and_stop) {
    Battle b = chaseScene();
    CHECK(b.orderFollow(0, 1));
    b.tick();
    const Vec2 last = F(b, 1).pos;  // この tick で最後に見えた位置
    CHECK(b.warpFleet(1, Vec2{2500.0, 100.0}));  // 視界の外へ消える
    CHECK(!b.isVisible(0, 1));
    b.tick();
    CHECK_EQ(F(b, 0).followTarget, -1);  // 追従は終わる
    CHECK(near(F(b, 0).dest.x, last.x, 1.0) && near(F(b, 0).dest.y, last.y, 1.0));
    for (int i = 0; i < 20 * kTicksPerSec && F(b, 0).hasDest; ++i) b.tick();
    CHECK(!F(b, 0).hasDest);  // 着いて止まった
    CHECK(near(F(b, 0).pos.x, last.x, 1.0) && near(F(b, 0).pos.y, last.y, 1.0));
}

TEST(rev51_squads_can_follow_too_and_orderFollowFor_applies_to_every_listed_fleet) {
    Battle b = chaseScene();
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    orderFollowFor(b, std::vector<int>{0, 2, 3}, 1);
    for (int id : {0, 2, 3}) {
        CHECK_EQ(F(b, id).followTarget, 1);
        CHECK(F(b, id).ordered);
    }
    CHECK_EQ(orderAllFollow(b, 0, 1, 1), 3);
}

TEST(rev51_follow_survives_the_save_round_trip) {
    Battle b = chaseScene();
    CHECK(b.orderFollow(0, 1));
    SaveData d;
    d.battle = b.snapshot();
    SaveData p;
    std::string err;
    CHECK(parseSave(serializeSave(d), p, &err));
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, r));
    CHECK_EQ(F(r, 0).followTarget, 1);
    CHECK(near(F(r, 0).followLastSeen.x, F(b, 0).followLastSeen.x));
    CHECK(near(F(r, 0).followLastSeen.y, F(b, 0).followLastSeen.y));
}
