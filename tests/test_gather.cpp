// 段階 20: 分隊集合（Battle::orderGather と gathering 中の動き）。仕様は docs/plans/10-revision5.md の「4. 分隊集合」。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方旗艦 id 0 (1000,3600)、分隊 id 2（1 隻）を (1000,2000) に置いた 1 対 1。敵 id 1 は遠い。
Battle oneSquad() {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{2000.0, 2400.0}));
    return b;
}

}  // namespace

TEST(gather_constants) { CHECK(near(kFleetCircleRadius, 100.0)); }

TEST(gather_default_is_false) {
    Battle b = oneSquad();
    for (const Fleet& f : b.fleets()) CHECK(!f.gathering);
}

TEST(gather_order_on_squadron_succeeds_and_sets_flag) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    CHECK(F(b, 2).gathering);
    CHECK(!F(b, 0).gathering);
}

TEST(gather_order_rejected_for_flagship_and_invalid_ids_without_change) {
    Battle b = oneSquad();
    CHECK(!b.orderGather(0));  // 主艦隊そのもの
    CHECK(!F(b, 0).gathering);
    CHECK(!b.orderGather(1));  // 敵の主艦隊
    CHECK(!b.orderGather(-1));
    CHECK(!b.orderGather(99));
    CHECK(!F(b, 1).gathering);
}

TEST(gather_order_rejected_for_dead_squadron) {
    Battle b = oneSquad();
    BattleSnapshot s = b.snapshot();
    s.fleets[2].alive = false;
    s.fleets[2].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(!r.orderGather(2));
    CHECK(!F(r, 2).gathering);
}

TEST(gather_order_rejected_when_main_is_dead) {
    Battle b(makeConfig(3, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(1, 1));  // 味方 player 2 の分隊 id 6
    BattleSnapshot s = b.snapshot();
    s.fleets[1].alive = false;
    s.fleets[1].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(!r.orderGather(6));
    CHECK(!F(r, 6).gathering);
}

TEST(gather_squadron_dest_is_main_position_and_it_moves_toward_it) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    double d0 = dist(F(b, 2).pos, F(b, 0).pos);
    b.tick();
    CHECK(F(b, 2).hasDest);
    CHECK(near(F(b, 2).dest.x, F(b, 0).pos.x));
    CHECK(near(F(b, 2).dest.y, F(b, 0).pos.y));
    CHECK(dist(F(b, 2).pos, F(b, 0).pos) < d0);
    runSeconds(b, 2.0);
    CHECK(dist(F(b, 2).pos, F(b, 0).pos) < d0 - 1.0);
}

TEST(gather_squadron_chases_a_moving_main) {
    Battle b = oneSquad();
    CHECK(b.setDestination(0, Vec2{2800.0, allyBaseYFor(1)}));
    CHECK(b.orderGather(2));
    const double tol = 2.0 * fleetSpeed(4, 100) / kTicksPerSec + 1e-6;  // 主艦隊の 1〜2 tick ぶんの移動
    for (int i = 0; i < 5 * kTicksPerSec; ++i) {
        b.tick();
        if (!F(b, 2).alive) break;
        CHECK(dist(F(b, 2).dest, F(b, 0).pos) <= tol);
    }
}

TEST(gather_merges_into_main_when_within_circle_without_adding_ships_or_missiles) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1) - 20.0}));  // 主艦隊から 20（40 以下）
    int ships = F(b, 0).ships, missiles = F(b, 0).missiles;
    CHECK(b.orderGather(2));
    for (int i = 0; i < 10 && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 2).ships, 0);
    CHECK_EQ(F(b, 0).ships, ships);
    CHECK_EQ(F(b, 0).missiles, missiles);
    CHECK(F(b, 0).alive);
}

TEST(gather_full_trip_ends_in_merge_and_main_is_unchanged) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    for (int i = 0; i < 120 * kTicksPerSec && F(b, 2).alive; ++i) {
        b.tick();
        CHECK_EQ(F(b, 0).ships, 15000);
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 0).missiles, 20);
}

TEST(gather_two_squadrons_both_merge) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK(b.warpFleet(2, Vec2{2000.0, 6600.0}));
    CHECK(b.warpFleet(3, Vec2{2000.0, 6800.0}));
    CHECK(b.orderGather(2));
    CHECK(b.orderGather(3));
    for (int i = 0; i < 120 * kTicksPerSec && (F(b, 2).alive || F(b, 3).alive); ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK(!F(b, 3).alive);
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(gather_cleared_by_move_order) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    CHECK(b.setDestination(2, Vec2{1500.0, 2400.0}));
    CHECK(!F(b, 2).gathering);
    b.tick();
    CHECK(near(F(b, 2).dest.x, 1500.0));
    CHECK(near(F(b, 2).dest.y, 2400.0));
}

TEST(gather_stops_in_place_when_main_dies) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    BattleSnapshot s = b.snapshot();
    s.fleets[0].alive = false;
    s.fleets[0].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    r.tick();
    CHECK(!F(r, 2).gathering);
    Vec2 p = F(r, 2).pos;
    runSeconds(r, 2.0);
    CHECK(near(F(r, 2).pos.x, p.x));
    CHECK(near(F(r, 2).pos.y, p.y));
    CHECK(F(r, 2).alive);
    CHECK_EQ(F(r, 2).ships, 1);
}

TEST(gather_snapshot_keeps_flag) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    BattleSnapshot s = b.snapshot();
    CHECK(s.fleets[2].gathering);
    CHECK(!s.fleets[0].gathering);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(F(r, 2).gathering);
}
