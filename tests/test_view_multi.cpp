// 段階 20: ビュー層の複数艦隊版（orderGatherFor / orderMoveFor / setSpeedFor / orderTorpidFor / orderCannonFor）。
// 仕様は docs/plans/10-revision5.md の「5. ビュー層」。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方 player 1 に分隊 id 4, 5（1000 隻 = 2 発ずつ）、player 2 に分隊 id 6。2 対 2: 味方 id 0,1、敵 id 2,3。
Battle twoPlayersWithSquads() {
    Battle b(makeConfig(2, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 2));  // id 4, 5
    CHECK(b.splitSquadron(1, 1));  // id 6
    CHECK(b.warpFleet(4, Vec2{2500.0, 2600.0}));
    CHECK(b.warpFleet(5, Vec2{2700.0, 2600.0}));
    CHECK(b.warpFleet(6, Vec2{2000.0, 2600.0}));
    return b;
}

// 味方 id 0 (1000,650)・分隊 id 2, 3（旗艦と同じ位置）と敵 id 1 (1000,400)。見えていて射程内。
Battle duelWithSquads() {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(0, 2));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(3, Vec2{2500.0, 1250.0}));
    // 段階 41: ミサイルの目標は分隊だけ。敵分隊 id 4（15000 隻・敵旗艦の円の外）を敵旗艦の横に置く。
    CHECK_EQ(squadInPlaceOf(b, 1, 120.0), 4);
    return withShips(b, 4, 15000);
}
}  // namespace

TEST(orderGatherFor_main_included_gathers_all_squadrons_of_same_player_only) {
    Battle b = twoPlayersWithSquads();
    orderGatherFor(b, std::vector<int>{0});
    CHECK(F(b, 4).gathering);
    CHECK(F(b, 5).gathering);
    CHECK(!F(b, 6).gathering);  // 別の player の分隊
    CHECK(!F(b, 0).gathering);
    CHECK(!F(b, 1).gathering);
}

TEST(orderGatherFor_main_with_others_selected_still_gathers_all_squadrons) {
    Battle b = twoPlayersWithSquads();
    orderGatherFor(b, std::vector<int>{0, 4});  // 5 は選んでいないが主艦隊が含まれる
    CHECK(F(b, 4).gathering);
    CHECK(F(b, 5).gathering);
    CHECK(!F(b, 6).gathering);
}

TEST(orderGatherFor_squadrons_only_gathers_just_those) {
    Battle b = twoPlayersWithSquads();
    orderGatherFor(b, std::vector<int>{4});
    CHECK(F(b, 4).gathering);
    CHECK(!F(b, 5).gathering);
    Battle c = twoPlayersWithSquads();
    orderGatherFor(c, std::vector<int>{4, 6});
    CHECK(c.fleets()[4].gathering);
    CHECK(c.fleets()[6].gathering);
    CHECK(!c.fleets()[5].gathering);
}

TEST(orderGatherFor_empty_list_changes_nothing) {
    Battle b = twoPlayersWithSquads();
    orderGatherFor(b, std::vector<int>{});
    for (const Fleet& f : b.fleets()) CHECK(!f.gathering);
}

TEST(orderMoveFor_sets_destination_of_every_listed_fleet_only) {
    Battle b = twoPlayersWithSquads();
    orderMoveFor(b, std::vector<int>{4, 5}, Vec2{1200.0, 1700.0});
    for (int id : {4, 5}) {
        CHECK(F(b, id).hasDest);
        CHECK(near(F(b, id).dest.x, 1200.0));
        CHECK(near(F(b, id).dest.y, 1700.0));
    }
    CHECK(!F(b, 6).hasDest);
    CHECK(!F(b, 0).hasDest);
}

TEST(orderMoveFor_clears_gathering) {
    Battle b = twoPlayersWithSquads();
    orderGatherFor(b, std::vector<int>{4, 5});
    orderMoveFor(b, std::vector<int>{4}, Vec2{1200.0, 1700.0});
    CHECK(!F(b, 4).gathering);
    CHECK(F(b, 5).gathering);
}

TEST(setSpeedFor_sets_speed_of_every_listed_fleet_only) {
    Battle b = twoPlayersWithSquads();
    setSpeedFor(b, std::vector<int>{0, 4}, 2);
    CHECK_EQ(F(b, 0).speedLevel, 2);
    CHECK_EQ(F(b, 4).speedLevel, 0);  // 分隊の速度は固定（止まっていれば 0）
    CHECK_EQ(F(b, 5).speedLevel, 0);
    CHECK_EQ(F(b, 6).speedLevel, 0);
    CHECK_EQ(F(b, 1).speedLevel, 4);  // 選んでいない艦隊
}

TEST(orderTorpidFor_fires_one_missile_from_each_listed_fleet) {
    Battle b = duelWithSquads();
    int m0 = F(b, 0).missiles, m2 = F(b, 2).missiles, m3 = F(b, 3).missiles;
    orderTorpidFor(b, std::vector<int>{0, 2});
    CHECK_EQ(F(b, 0).missiles, m0 - 1);
    CHECK_EQ(F(b, 2).missiles, m2);  // 分隊は撃てない
    CHECK_EQ(F(b, 3).missiles, m3);  // 選んでいない
    CHECK_EQ(aliveMissiles(b), 1);
}

TEST(orderCannonFor_connects_one_beam_from_each_listed_fleet) {
    Battle b = duelWithSquads();
    int c3 = F(b, 3).cannonCooldown, c2 = F(b, 2).cannonCooldown;
    orderCannonFor(b, std::vector<int>{0, 3}, simtest::L(1));
    CHECK_EQ(F(b, 0).beamTarget, 1);  // 旗艦はレーザーを撃つ
    CHECK_EQ(F(b, 3).beamTarget, -1);  // 分隊 3 は撃てない
    CHECK_EQ(F(b, 0).cannonCooldown, kCannonIntervalTicks);
    CHECK_EQ(F(b, 3).cannonCooldown, c3);
    CHECK_EQ(F(b, 2).cannonCooldown, c2);
}

TEST(single_versions_remain_available) {
    Battle b = duelWithSquads();
    CHECK(orderTorpid(b, 0));
    CHECK(orderCannon(b, 0, simtest::L(1)));
}
