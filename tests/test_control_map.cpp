// 段階 26: マップ拡大（mapWidthFor(1)/mapHeightFor(1)/enemyBaseYFor(1)/allyBaseYFor(1)）と ordered（人間の指示中フラグ）、セーブ版 4。
// 仕様は docs/plans/16-control-and-map.md の core 1〜3。
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/save.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
bool anyOrdered(const Battle& b) {
    for (const Fleet& f : b.fleets())
        if (f.ordered) return true;
    return false;
}

SaveData mk(const BattleSnapshot& snap) {
    SaveData d;
    d.setup.playersChoice = 1;
    d.setup.nagatoMode = false;
    d.setup.allyAi = 0;
    d.setup.enemyAi = 0;
    d.setup.allocation = StatusAllocation{20, 30, 50};
    d.battle = snap;
    d.selectedFleetId = 0;
    d.lastSquadronId = 0;
    d.cameraCenter = Vec2{100.0, 200.0};
    d.cameraLocked = false;
    return d;
}
}  // namespace

// ---- 1. マップ ----

TEST(map_constants) {
    CHECK(near(mapWidthFor(1), 5000.0));
    CHECK(near(mapHeightFor(1), 10000.0));
    CHECK(near(mapHeightFor(1), mapWidthFor(1) * 2.0));
    CHECK(near(enemyBaseYFor(1), mapHeightFor(1) * 0.1));
    CHECK(near(allyBaseYFor(1), mapHeightFor(1) * 0.9));
    CHECK(near(enemyBaseYFor(1), 1000.0));
    CHECK(near(allyBaseYFor(1), 9000.0));
}

TEST(map_initial_y_follows_base_constants) {
    for (int n : {1, 3, 5}) {
        Battle b(makeConfig(n, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
        for (const Fleet& f : b.fleets()) {
            CHECK(near(f.pos.y, f.team == 0 ? allyBaseYFor(n) : enemyBaseYFor(n)));
            CHECK(f.pos.x >= 0.0 && f.pos.x <= mapWidthFor(n));
        }
    }
}

TEST(map_ai_scouts_head_to_the_other_base_in_y) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    runAi(b, 1, 1);
    for (const Fleet& f : b.fleets()) {
        CHECK(f.hasDest);
        CHECK(near(f.dest.y, f.team == 0 ? enemyBaseYFor(1) : allyBaseYFor(1)));
        CHECK(f.dest.x >= 0.0 && f.dest.x <= mapWidthFor(1));
    }
}

// ---- 2. ordered ----

TEST(ordered_default_false_everywhere) {
    Battle b(fastConfig());
    for (const Fleet& f : b.fleets()) CHECK(!f.ordered);
    CHECK(b.splitSquadron(0, 2));
    for (const Fleet& f : b.fleets()) CHECK(!f.ordered);
}

TEST(ordered_setOrdered_toggles_alive_fleets_only) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    b.setOrdered(2, true);
    CHECK(F(b, 2).ordered);
    CHECK(!F(b, 0).ordered);
    b.setOrdered(2, false);
    CHECK(!F(b, 2).ordered);
    b.setOrdered(-1, true);  // 無効な id は何も起きない
    b.setOrdered(99, true);
    CHECK(!anyOrdered(b));
    BattleSnapshot s = b.snapshot();
    s.fleets[2].alive = false;
    s.fleets[2].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    r.setOrdered(2, true);  // 死んだ艦隊には立たない
    CHECK(!F(r, 2).ordered);
}

TEST(ordered_orderMoveFor_sets_flag_on_listed_fleets_only) {
    Battle b(makeConfig(3, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(1, 1));  // player 2 の分隊 id 6
    orderMoveFor(b, std::vector<int>{1, 6}, Vec2{2000.0, 6600.0});
    CHECK(F(b, 1).ordered);
    CHECK(F(b, 6).ordered);
    CHECK(F(b, 1).hasDest);
    CHECK(!F(b, 0).ordered);
    CHECK(!F(b, 2).ordered);
    CHECK(!F(b, 3).ordered);
}

TEST(ordered_setSpeedFor_does_not_set_flag) {
    Battle b(fastConfig());
    setSpeedFor(b, std::vector<int>{0}, 2);
    CHECK(!F(b, 0).ordered);
    CHECK_EQ(F(b, 0).speedLevel, 2);
}

TEST(ordered_direct_setDestination_and_orderGather_do_not_set_flag) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.setDestination(0, Vec2{2000.0, 6600.0}));
    CHECK(b.warpFleet(2, Vec2{2000.0, allyBaseYFor(1) - 500.0}));
    CHECK(b.orderGather(2));
    CHECK(!F(b, 0).ordered);
    CHECK(!F(b, 2).ordered);
}

TEST(ordered_orderGatherFor_sets_flag_on_gathering_squadrons_not_on_main) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 500.0}));
    CHECK(b.warpFleet(3, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 600.0}));
    orderGatherFor(b, std::vector<int>{0});  // 主艦隊を含めると同じ player の分隊が全員集合する
    CHECK(F(b, 2).gathering);
    CHECK(F(b, 3).gathering);
    CHECK(F(b, 2).ordered);
    CHECK(F(b, 3).ordered);
    CHECK(!F(b, 0).ordered);  // 集合を命じたのは分隊だけ
}

TEST(ordered_cleared_on_arrival_at_end_of_tick) {
    Battle b(fastConfig());
    Vec2 d{F(b, 0).pos.x, F(b, 0).pos.y - 50.0};
    orderMoveFor(b, std::vector<int>{0}, d);
    CHECK(F(b, 0).ordered);
    b.tick();
    CHECK(F(b, 0).hasDest);  // まだ着いていない間は立ったまま
    CHECK(F(b, 0).ordered);
    for (int i = 0; i < 60 * kTicksPerSec && F(b, 0).hasDest; ++i) {
        CHECK(F(b, 0).ordered);
        b.tick();
    }
    CHECK(!F(b, 0).hasDest);
    CHECK(!F(b, 0).ordered);
}

TEST(ordered_setOrdered_on_idle_fleet_is_cleared_by_next_tick) {
    Battle b(fastConfig());
    b.setOrdered(0, true);
    CHECK(F(b, 0).ordered);
    b.tick();
    CHECK(!F(b, 0).ordered);
}

TEST(ordered_cleared_when_gathering_squadron_merges) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 200.0}));
    orderGatherFor(b, std::vector<int>{2});
    CHECK(F(b, 2).ordered);
    for (int i = 0; i < 120 * kTicksPerSec && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
    b.tick();
    CHECK(!F(b, 2).ordered);
}

TEST(ordered_cleared_when_gather_target_disappears) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 300.0}));
    orderGatherFor(b, std::vector<int>{2});
    BattleSnapshot s = b.snapshot();
    s.fleets[0].alive = false;
    s.fleets[0].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    r.tick();
    CHECK(!F(r, 2).gathering);
    CHECK(!F(r, 2).ordered);
}

TEST(ordered_stays_while_travelling) {
    Battle b(fastConfig());
    orderMoveFor(b, std::vector<int>{0}, Vec2{1500.0, 6600.0});
    runSeconds(b, 2.0);
    CHECK(F(b, 0).hasDest);
    CHECK(F(b, 0).ordered);
}

// ---- runAi と ordered ----

TEST(ordered_runAi_does_not_change_destination_or_speed_of_ordered_fleet) {
    Battle b(BattleConfig{});
    orderMoveFor(b, std::vector<int>{0}, Vec2{1500.0, 7600.0});
    CHECK(b.setSpeed(0, 3));
    Fleet before = F(b, 0);
    for (int i = 0; i < 5; ++i) runAi(b, 0, 1);
    CHECK(F(b, 0).ordered);
    CHECK(F(b, 0).hasDest == before.hasDest);
    CHECK(near(F(b, 0).dest.x, before.dest.x));
    CHECK(near(F(b, 0).dest.y, before.dest.y));
    CHECK_EQ(F(b, 0).speedLevel, 3);
}

TEST(ordered_runAi_still_changes_destination_or_speed_when_not_ordered) {
    Battle b(BattleConfig{});
    CHECK(b.setDestination(0, Vec2{1500.0, 7600.0}));
    CHECK(b.setSpeed(0, 3));
    runAi(b, 0, 1);
    CHECK(!(near(F(b, 0).dest.x, 500.0) && near(F(b, 0).dest.y, 4000.0)) || F(b, 0).speedLevel != 3);
}

TEST(ordered_runAi_still_fires_for_ordered_fleet) {
    Battle b(BattleConfig{});
    CHECK(b.warpFleet(0, Vec2{F(b, 1).pos.x, F(b, 1).pos.y + 250.0}));
    CHECK(b.setDestination(0, Vec2{F(b, 1).pos.x + 1000.0, F(b, 1).pos.y + 250.0}));
    b.setOrdered(0, true);
    CHECK(b.isVisible(0, 1));
    Vec2 dest = F(b, 0).dest;
    runAi(b, 0, 1);
    CHECK(F(b, 0).beamTarget >= 0 || aliveMissiles(b) > 0);
    CHECK(near(F(b, 0).dest.x, dest.x));
    CHECK(near(F(b, 0).dest.y, dest.y));
}

TEST(ordered_runAi_still_launches_scouts_for_ordered_lone_flagship) {
    Battle b(BattleConfig{});
    b.setOrdered(0, true);
    runAi(b, 0, 1);
    CHECK_EQ(aliveFleets(b, 0, 1), 1 + kAiScoutCount);
}

// ---- 3. セーブ版 4 ----

TEST(save4_first_line_and_ordered_roundtrip) {
    Battle b(makeConfig(3, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(1, 1));
    orderMoveFor(b, std::vector<int>{1, 6}, Vec2{1800.0, 6600.0});
    CHECK(F(b, 1).ordered);
    BattleSnapshot s = b.snapshot();
    CHECK(s.fleets[1].ordered);
    CHECK(s.fleets[6].ordered);
    CHECK(!s.fleets[0].ordered);
    std::string t = serializeSave(mk(s));
    CHECK(t.rfind("TDOS-SAVE 7\n", 0) == 0);
    SaveData p;
    std::string err;
    CHECK(parseSave(t, p, &err));
    CHECK(p.battle.fleets[1].ordered);
    CHECK(p.battle.fleets[6].ordered);
    CHECK(!p.battle.fleets[0].ordered);
    CHECK(!p.battle.fleets[2].ordered);
    CHECK(serializeSave(p) == t);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, r));
    CHECK(F(r, 1).ordered);
    CHECK(F(r, 6).ordered);
    CHECK(!F(r, 0).ordered);
}

TEST(save4_old_versions_rejected) {
    Battle b(BattleConfig{});
    std::string t = serializeSave(mk(b.snapshot()));
    size_t nl = t.find('\n');
    CHECK(nl != std::string::npos);
    for (const char* v : {"TDOS-SAVE 5", "TDOS-SAVE 4", "TDOS-SAVE 3", "TDOS-SAVE 2", "TDOS-SAVE 1"}) {
        SaveData p;
        std::string err;
        CHECK(!parseSave(std::string(v) + t.substr(nl), p, &err));
        CHECK(err.find("旧形式のセーブデータです（この版では読めません）") != std::string::npos);
    }
}
