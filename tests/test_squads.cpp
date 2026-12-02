// 段階 25: 分隊（HP1・円内ランダム出現・攻撃不可・円内で合流）。仕様は docs/plans/15-squads.md の core 1〜7。
#include <string>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"
#include "core/ai.h"
#include "core/view.h"

using namespace tdos;
using namespace simtest;

TEST(squads_constants) {
    CHECK(near(kFleetCircleRadius, 100.0));
    CHECK_EQ(kMaxFleets, 20);
}

TEST(squads_split_creates_one_ship_squadrons_and_keeps_parent) {
    Battle b(fastConfig());
    int ships = F(b, 0).ships, missiles = F(b, 0).missiles;
    CHECK(b.splitSquadron(0, 3));
    CHECK_EQ(aliveFleets(b, 0, 1), 4);
    CHECK_EQ(F(b, 0).ships, ships);
    CHECK_EQ(F(b, 0).missiles, missiles);
    for (int id = 2; id <= 4; ++id) {
        const Fleet& f = F(b, id);
        CHECK(f.alive);
        CHECK_EQ(f.ships, 1);
        CHECK_EQ(f.missiles, 0);
        CHECK(!f.gathering);
        CHECK(!f.hasDest);
        CHECK_EQ(f.team, F(b, 0).team);
        CHECK_EQ(f.player, F(b, 0).player);
        CHECK_EQ(f.index, id);  // 0 の主艦隊が index 1、2.. と続く（敵 id 1 は別チーム）
    }
}

TEST(squads_split_parent_with_one_ship_still_works) {
    Battle b(fastConfig());
    BattleSnapshot s = b.snapshot();
    s.fleets[0].ships = 1;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(r.splitSquadron(0, 5));
    CHECK_EQ(F(r, 0).ships, 1);
}

TEST(squads_split_from_squadron_parent_is_rejected) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(!b.splitSquadron(2, 2));
    CHECK_EQ(aliveFleets(b, 0, 1), 2);
    CHECK_EQ(F(b, 2).ships, 1);
}

TEST(squads_split_rejects_bad_count_and_cap_without_change) {
    Battle b(fastConfig());
    CHECK(!b.splitSquadron(0, 0));
    CHECK(!b.splitSquadron(0, -1));
    CHECK(!b.splitSquadron(0, 20));
    CHECK(!b.splitSquadron(-1, 1));
    CHECK(!b.splitSquadron(99, 1));
    CHECK_EQ(b.fleets().size(), 2u);
    CHECK(b.splitSquadron(0, 19));
    CHECK_EQ(aliveFleets(b, 0, 1), kMaxFleets);
    CHECK(!b.splitSquadron(0, 1));
    CHECK(b.splitSquadron(1, 19));  // 敵側は別枠
}

TEST(squads_split_rejects_dead_parent) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    BattleSnapshot s = b.snapshot();
    s.fleets[2].alive = false;
    s.fleets[2].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(!r.splitSquadron(2, 1));
}

TEST(squads_spawn_inside_parent_circle_and_dest_equals_pos) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 2900.0}));
    CHECK(b.splitSquadron(0, 10));
    for (int id = 2; id < 12; ++id) {
        CHECK(dist(F(b, id).pos, F(b, 0).pos) <= kFleetCircleRadius + 1e-6);
        CHECK(near(F(b, id).dest.x, F(b, id).pos.x));
        CHECK(near(F(b, id).dest.y, F(b, id).pos.y));
    }
}

TEST(squads_spawn_is_deterministic_and_spread) {
    Battle a(fastConfig()), b(fastConfig());
    CHECK(a.splitSquadron(0, 10));
    CHECK(b.splitSquadron(0, 10));
    bool allSame = true;
    for (int id = 2; id < 12; ++id) {
        CHECK(near(F(a, id).pos.x, F(b, id).pos.x));
        CHECK(near(F(a, id).pos.y, F(b, id).pos.y));
        if (!near(F(a, id).pos.x, F(a, 2).pos.x) || !near(F(a, id).pos.y, F(a, 2).pos.y)) allSame = false;
    }
    CHECK(!allSame);  // 全員が同じ点には出ない
}

TEST(squads_merge_within_circle_does_not_add_ships_or_missiles) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x + kFleetCircleRadius - 5.0, F(b, 0).pos.y}));
    int ships = F(b, 0).ships, missiles = F(b, 0).missiles;
    CHECK(b.orderGather(2));
    for (int i = 0; i < 10 && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 2).ships, 0);
    CHECK_EQ(F(b, 0).ships, ships);
    CHECK_EQ(F(b, 0).missiles, missiles);
}

TEST(squads_gathering_far_squadron_walks_in_then_merges_without_gain) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 300.0}));
    int ships = F(b, 0).ships;
    CHECK(b.orderGather(2));
    for (int i = 0; i < 60 * kTicksPerSec && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK_EQ(F(b, 0).ships, ships);
}

TEST(squads_not_gathering_inside_circle_does_not_merge) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    b.tick();
    CHECK(F(b, 2).alive);
    CHECK_EQ(F(b, 2).ships, 1);
}

TEST(squads_cannot_fire_missile_or_cannon) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 1).pos.x, F(b, 1).pos.y + 100.0}));  // 射程内
    BattleSnapshot s = b.snapshot();
    s.fleets[2].missiles = 5;  // 弾があっても撃てない
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    r.takeEvents();
    CHECK(!r.fireMissile(2, 1));
    CHECK(!r.fireCannon(2, 1));
    CHECK_EQ(aliveMissiles(r), 0);
    CHECK_EQ(F(r, 2).beamTarget, -1);
    CHECK_EQ(F(r, 2).missiles, 5);
    CHECK_EQ(F(r, 2).beamCarry, 0);
    CHECK(r.takeEvents().empty());
    // 主艦隊は撃てる
    CHECK(r.warpFleet(0, Vec2{F(r, 1).pos.x, F(r, 1).pos.y + 100.0}));
    CHECK(r.fireCannon(0, 1));
}

TEST(squads_enemy_ai_squadrons_do_not_fire) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 3));
    for (int id = 2; id < 5; ++id) CHECK(b.warpFleet(id, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 100.0}));
    for (int i = 0; i < 5 * kTicksPerSec; ++i) {
        runAi(b, 1, 0);
        b.tick();
    }
    for (int id = 2; id < 5; ++id) CHECK_EQ(F(b, id).beamTarget, -1);
    for (int id = 2; id < 5; ++id) CHECK_EQ(F(b, id).beamCarry, 0);
}

TEST(squads_splitFailureReason_messages) {
    Battle b(fastConfig());
    CHECK(splitFailureReason(b, 0, 1).empty());
    CHECK(splitFailureReason(b, 0, 19).empty());
    CHECK(!splitFailureReason(b, 99, 1).empty());
    CHECK(splitFailureReason(b, 0, 0).find("分隊の数は 1 以上にしてください") != std::string::npos);
    CHECK(splitFailureReason(b, 0, 20).find("艦隊の数が上限（20）を超えます") != std::string::npos);
}

TEST(squads_ai_scouts_from_lone_flagship_regardless_of_ships) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    CHECK_EQ(aliveFleets(b, 0, 1), 1 + kAiScoutCount);
    CHECK_EQ(F(b, 0).ships, kFleetShips);
    for (const Fleet& f : b.fleets())
        if (f.team == 0 && f.index >= 2) CHECK_EQ(f.ships, 1);

    BattleSnapshot s = Battle(BattleConfig{}).snapshot();
    s.fleets[0].ships = 1;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    runAi(r, 0, 1);
    CHECK_EQ(aliveFleets(r, 0, 1), 1 + kAiScoutCount);
}
