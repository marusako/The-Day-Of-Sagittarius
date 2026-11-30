// 段階 20: 分隊集合（Battle::orderGather と gathering 中の動き）。仕様は docs/plans/10-revision5.md の「4. 分隊集合」。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方旗艦 id 0 (1000,3600)、分隊 id 2（500 隻）を (1000,2000) に置いた 1 対 1。敵 id 1 は遠い。
Battle oneSquad() {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 1));
    CHECK(b.warpFleet(2, Vec2{1000.0, 2000.0}));
    return b;
}

// 主艦隊 id 0 の ships を 14500 にして、1000 隻（2 発）の分隊 id 2 を (1000,3000) に置いた状態。
Battle nearlyFullMain() {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1000, 1));
    CHECK(b.warpFleet(2, Vec2{1000.0, 3000.0}));
    BattleSnapshot s = b.snapshot();
    s.fleets[0].ships = 14500;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

void tickUntilSquadStops(Battle& b, int id) {
    for (int i = 0; i < 60 * kTicksPerSec && F(b, id).alive && F(b, id).gathering; ++i) b.tick();
}
}  // namespace

TEST(gather_constants) { CHECK(near(kMergeRadius, 30.0)); }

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
    CHECK(b.splitSquadron(1, 1000, 1));  // 味方 player 2 の分隊 id 6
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
    CHECK(b.setDestination(0, Vec2{1800.0, 3600.0}));
    CHECK(b.orderGather(2));
    const double tol = 2.0 * fleetSpeed(4, 100) / kTicksPerSec + 1e-6;  // 主艦隊の 1〜2 tick ぶんの移動
    for (int i = 0; i < 5 * kTicksPerSec; ++i) {
        b.tick();
        if (!F(b, 2).alive) break;
        CHECK(dist(F(b, 2).dest, F(b, 0).pos) <= tol);
    }
}

TEST(gather_merges_into_main_when_within_radius_adds_ships_and_all_missiles) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1000, 1));  // 親 14000 隻・28 発、分隊 1000 隻・2 発
    CHECK(b.warpFleet(2, Vec2{1000.0, 3600.0 - 20.0}));  // 主艦隊から 20（30 以下）
    CHECK_EQ(F(b, 0).missiles, 28);
    CHECK(b.orderGather(2));
    for (int i = 0; i < 10 && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 0).missiles, 30);
    CHECK(F(b, 0).alive);
}

TEST(gather_full_trip_ends_in_merge_and_main_never_exceeds_15000) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    for (int i = 0; i < 120 * kTicksPerSec && F(b, 2).alive; ++i) {
        b.tick();
        CHECK(F(b, 0).ships <= 15000);
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 0).missiles, 30);
}

TEST(gather_two_squadrons_both_merge) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 500, 2));  // id 2, 3
    CHECK(b.warpFleet(2, Vec2{1000.0, 3000.0}));
    CHECK(b.warpFleet(3, Vec2{1000.0, 3200.0}));
    CHECK(b.orderGather(2));
    CHECK(b.orderGather(3));
    for (int i = 0; i < 120 * kTicksPerSec && (F(b, 2).alive || F(b, 3).alive); ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK(!F(b, 3).alive);
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(gather_partial_merge_when_main_has_little_room) {
    Battle b = nearlyFullMain();  // 主 14500、分隊 1000（2 発）、主の弾は 28
    int mainMissiles = F(b, 0).missiles;
    CHECK(b.orderGather(2));
    tickUntilSquadStops(b, 2);
    CHECK(F(b, 2).alive);
    CHECK(!F(b, 2).gathering);
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 2).ships, 500);
    CHECK_EQ(F(b, 0).missiles, mainMissiles + 1);  // 2 × 500 / 1000 = 1 発
    CHECK_EQ(F(b, 2).missiles, 1);
    // その後は勝手に合体しない・隻数も変わらない
    runSeconds(b, 3.0);
    CHECK_EQ(F(b, 0).ships, 15000);
    CHECK_EQ(F(b, 2).ships, 500);
    CHECK(!F(b, 2).gathering);
}

TEST(gather_cleared_by_move_order) {
    Battle b = oneSquad();
    CHECK(b.orderGather(2));
    CHECK(b.setDestination(2, Vec2{500.0, 2000.0}));
    CHECK(!F(b, 2).gathering);
    b.tick();
    CHECK(near(F(b, 2).dest.x, 500.0));
    CHECK(near(F(b, 2).dest.y, 2000.0));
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
    CHECK_EQ(F(r, 2).ships, 500);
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
