// 段階 113（修正 53）: ロックなしの TORPID が迎撃される分隊を選んで不発にならない、launchLimit、SquadronChange。
// 仕様は docs/plans/64-revision53.md。
#include <vector>

#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 敵旗艦 1 (2500,3500)。敵分隊 id 2 は敵旗艦の脇（旗艦の視界の円の中・迎撃で守られる）、敵分隊 id 3 は円の外（撃てる）。
// 味方旗艦 0 (2700,3900) から見て、2 のほうが近い（約 283 と約 360）。視界は 400 に広げてある。
Battle guardedScene() {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    widenSight(c, 400);
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2700.0, 3900.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3500.0}));
    CHECK(b.splitSquadron(1, 2));  // 敵分隊 id 2, 3
    CHECK(b.warpFleet(2, Vec2{2500.0, 3700.0}));
    CHECK(b.warpFleet(3, Vec2{2900.0, 3600.0}));
    return b;
}
}  // namespace

TEST(rev53_unlocked_torpid_skips_squads_that_would_be_intercepted) {
    Battle b = guardedScene();
    CHECK(b.inOwnFleetCircle(2));
    CHECK(!b.inOwnFleetCircle(3));
    CHECK(b.isVisible(0, 2) && b.isVisible(0, 3));
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(b), 1);  // 円の外の 3 へだけ（2 は最寄りでも外す）
    CHECK_EQ(b.missiles().back().targetFleetId, 3);
}

TEST(rev53_unlocked_torpid_fires_nothing_when_every_candidate_is_guarded) {
    Battle b = guardedScene();
    BattleSnapshot s = b.snapshot();
    s.fleets[3].alive = false;
    s.fleets[3].ships = 0;
    Battle d(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, d));
    CHECK(!orderTorpidAt(d, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(d), 0);
}

TEST(rev53_a_locked_guarded_squad_is_still_fired_at) {
    Battle b = guardedScene();
    CHECK(orderTorpidAt(b, 0, std::vector<int>{2}));  // 選んだとおり撃つ（迎撃されるかどうかは選んだ側の判断）
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(rev53_launchLimit_counts_the_remaining_slots_for_fleet_and_squads) {
    Battle b(fastConfig());
    CHECK_EQ(launchLimit(b, 0), 19);
    CHECK(b.splitSquadron(0, 3));  // id 2..4
    CHECK_EQ(launchLimit(b, 0), 16);
    CHECK_EQ(launchLimit(b, 2), 16);  // 分隊の操作中も同じ数え方
    CHECK(b.splitSquadron(0, 16));
    CHECK_EQ(launchLimit(b, 0), 0);
    CHECK_EQ(launchLimit(b, -1), 0);
    CHECK_EQ(launchLimit(b, 99), 0);
    CHECK_EQ(launchLimit(b, 1), 19);  // 敵側は別に数える
}

TEST(rev53_launchLimit_of_a_dead_fleet_is_zero) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    BattleSnapshot s = b.snapshot();
    s.fleets[2].alive = false;
    s.fleets[2].ships = 0;
    Battle d(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, d));
    CHECK_EQ(launchLimit(d, 2), 0);
    CHECK_EQ(launchLimit(d, 0), 19);  // 死んだ分隊は数えない
}

TEST(rev53_squadron_change_replaces_detach_with_the_same_key) {
    const Settings s = defaultSettings();
    CHECK_EQ(static_cast<int>(Action::SquadronChange), 10);  // 旧 SquadronDetach と同じ番号（設定ファイルは変わらない）
    CHECK_EQ(s.keys[static_cast<int>(Action::SquadronChange)], 0x52);  // R
    CHECK(std::string(actionLabel(Action::SquadronChange)) == "分隊設定");
}

// 段階 114: CONDITION の艦隊名に「味方」は付けない（「第2艦隊」「第2艦隊・分隊1」）。自分の艦隊は設定の名前。
TEST(rev54_conditionFleetName_has_no_ally_prefix) {
    Fleet ally2{};
    ally2.team = 0;
    ally2.player = 2;
    ally2.index = 1;
    CHECK_EQ(conditionFleetName(ally2, "ナガト"), std::string("第2艦隊"));
    ally2.index = 3;
    CHECK_EQ(conditionFleetName(ally2, "ナガト"), std::string("第2艦隊・分隊2"));
    Fleet mine{};
    mine.team = 0;
    mine.player = 1;
    mine.index = 1;
    CHECK_EQ(conditionFleetName(mine, "ナガト"), std::string("ナガト"));
    mine.index = 2;
    CHECK_EQ(conditionFleetName(mine, "ナガト"), std::string("ナガト・分隊1"));
}
