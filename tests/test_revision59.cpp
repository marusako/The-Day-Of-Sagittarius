// 段階 128: プレイヤーの TORPID は、射程内の見える敵分隊すべてへ 1 発ずつ撃つ（それまでは近い 2 つまで）。
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方旗艦 0 を (2500,3000)、敵旗艦 1 を遠く（上）に置く。
Battle scene59() {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 800.0}));
    return b;
}

int addEnemySquad(Battle& b, Vec2 p) {
    CHECK(b.splitSquadron(1, 1));
    const int id = b.fleets().back().id;
    CHECK(b.warpFleet(id, p));
    return id;
}
}  // namespace

TEST(rev59_torpid_hits_every_visible_enemy_squad_in_range) {
    Battle b = scene59();
    for (int i = 0; i < 4; ++i) addEnemySquad(b, Vec2{2400.0 + 60.0 * i, 2900.0});  // 旗艦 0 の近く（視界内・射程内）
    const size_t before = b.missiles().size();
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(b.missiles().size(), before + 4);
}

TEST(rev59_torpid_skips_squads_out_of_range_or_unseen) {
    Battle b = scene59();
    addEnemySquad(b, Vec2{2500.0, 2900.0});   // 射程内・見える
    addEnemySquad(b, Vec2{2500.0, 1500.0});   // 遠い（見えない・射程外）
    const size_t before = b.missiles().size();
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(b.missiles().size(), before + 1);
}

TEST(rev59_torpid_does_not_fire_again_during_the_interval) {
    Battle b = scene59();
    b.setMissileIntervalTicks(100);
    for (int i = 0; i < 3; ++i) addEnemySquad(b, Vec2{2450.0 + 50.0 * i, 2900.0});
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    const size_t after = b.missiles().size();
    CHECK(!orderTorpidAt(b, 0, std::vector<int>{}));  // 間隔待ち
    CHECK_EQ(b.missiles().size(), after);
}
