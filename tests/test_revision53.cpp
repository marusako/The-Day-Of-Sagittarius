// 段階 113（修正 53）: ロックなしの TORPID が迎撃される分隊を選んで不発にならない、launchLimit、SquadronChange。
// 仕様は docs/plans/64-revision53.md。
#include <set>
#include <vector>

#include "core/ai.h"
#include "core/setup.h"

#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 敵旗艦 1 (2500,3500)。敵分隊 id 2 は敵旗艦の艦隊円（既定 100）の中、敵分隊 id 3 は円の外。
// 味方旗艦 0 (2700,3900) から見て、2 のほうが近い。視界は 400 に広げてある。
Battle guardedScene() {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    widenSight(c, 400);
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2700.0, 3900.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3500.0}));
    CHECK(b.splitSquadron(1, 2));  // 敵分隊 id 2, 3
    CHECK(b.warpFleet(2, Vec2{2500.0, 3580.0}));
    CHECK(b.warpFleet(3, Vec2{2900.0, 3600.0}));
    return b;
}
}  // namespace

TEST(rev53_unlocked_torpid_fires_at_squads_inside_the_fleet_circle_too) {
    // 段階 139c: 自動選びは、艦隊円の中の分隊も外さない（射程内の見える敵分隊すべて）。
    Battle b = guardedScene();
    CHECK(dist(F(b, 2).pos, F(b, 1).pos) <= b.tune().fleetCircleRadius);
    CHECK(dist(F(b, 3).pos, F(b, 1).pos) > b.tune().fleetCircleRadius);
    CHECK(b.isVisible(0, 2) && b.isVisible(0, 3));
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(b), 2);
    CHECK_EQ(b.missiles()[0].targetFleetId, 2);
    CHECK_EQ(b.missiles()[1].targetFleetId, 3);
}

TEST(rev53_unlocked_torpid_still_fires_when_every_candidate_is_inside_the_circle) {
    Battle b = guardedScene();
    BattleSnapshot s = b.snapshot();
    s.fleets[3].alive = false;
    s.fleets[3].ships = 0;
    Battle d(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, d));
    CHECK(orderTorpidAt(d, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(d), 1);
    if (!d.missiles().empty()) CHECK_EQ(d.missiles().back().targetFleetId, 2);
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
    CHECK_EQ(launchLimit(b, 2), 0);  // 分隊からは発艦できない（段階 130）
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

// 段階 114: ユーザーが操作中の味方艦隊（player 2 以降）には、CPU の判断（速度・分隊の出し直し・武器）を一切出さない。
namespace {
int allyFlagId(const Battle& b, int player) {
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 0 && f.player == player && isFlagship(f.index)) return f.id;
    return -1;
}
Battle threeVsThree() { return Battle(makeConfig(3, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33})); }
SetupConfig threeSetup() {
    SetupConfig sc;
    sc.playersChoice = 1;
    return sc;
}
}  // namespace

TEST(rev54_ai_acts_on_ally_cpu_fleet_when_not_controlled) {
    Battle b = threeVsThree();
    const int id = allyFlagId(b, 2);
    CHECK(id >= 0);
    AiRunner(threeSetup()).update(b);
    CHECK(F(b, id).speedLevel > 0);  // CPU が旗艦を動かす
    CHECK(aliveFleets(b, 0, 2) > 1);  // 分隊も出す
}

TEST(rev54_ai_leaves_controlled_ally_flagship_alone_but_squads_stay_cpu) {
    Battle b = threeVsThree();
    const int id = allyFlagId(b, 2);
    CHECK(id >= 0);
    CHECK(b.splitSquadron(id, 4));
    const int before = aliveFleets(b, 0, 2);
    AiRunner(threeSetup()).update(b, std::set<int>{2});
    CHECK_EQ(F(b, id).speedLevel, 0);  // 旗艦は CPU が動かさない
    CHECK(!F(b, id).hasDest);
    CHECK(F(b, id).beamTarget < 0);
    CHECK_EQ(aliveFleets(b, 0, 2), before);
    bool moved = false;  // 分隊は CPU が動かす（行き先を持つ）
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 0 && f.player == 2 && !isFlagship(f.index) && f.hasDest) moved = true;
    CHECK(moved);
    // 操作していない味方の旗艦は今までどおり
    CHECK(F(b, allyFlagId(b, 3)).speedLevel > 0);
}

TEST(rev54_ai_does_not_refill_squads_of_a_controlled_flagship) {
    Battle b = threeVsThree();
    const int before = aliveFleets(b, 0, 2);
    AiRunner(threeSetup()).update(b, std::set<int>{2});
    CHECK_EQ(aliveFleets(b, 0, 2), before);
}

// Tab で切り替わるのは、操作中の艦隊とその分隊（人間の主艦隊には戻らない）。
TEST(rev54_toggleMainSquadron_works_on_the_operated_players_fleet) {
    Battle b = threeVsThree();
    const int flag2 = allyFlagId(b, 2);
    CHECK(b.splitSquadron(flag2, 2));
    int sq = -1;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 0 && f.player == 2 && !isFlagship(f.index)) { sq = f.id; break; }
    CHECK(sq >= 0);
    CHECK_EQ(toggleMainSquadron(b, 0, 2, flag2, -1), sq);       // 旗艦 → 自分の分隊
    CHECK_EQ(toggleMainSquadron(b, 0, 2, sq, sq), flag2);        // 分隊 → 自分の旗艦
}

// 段階 114: 3 つの艦隊が同じ敵旗艦へレーザーを撃つと、1 つの艦隊の 3 倍の火力が出る。
namespace {
int damageWithShooters(int shooters) {
    BattleConfig c = makeConfig(3, StatusAllocation{0, 0, 100}, StatusAllocation{0, 100, 0});  // {速度, 防御, 攻撃}
    widenSight(c, 400);
    Battle b(c);
    int enemy = -1;
    for (const Fleet& f : b.fleets())
        if (f.team == 1 && f.player == 1 && isFlagship(f.index)) enemy = f.id;
    const Vec2 e = F(b, enemy).pos;
    for (int p = 1; p <= shooters; ++p) {
        const int id = allyFlagId(b, p);
        CHECK(b.warpFleet(id, Vec2{e.x + 40.0 * p, e.y + 200.0}));
        CHECK(b.fireCannon(id, enemy));
    }
    const int before = F(b, enemy).ships;
    for (int i = 0; i < kTicksPerSec; ++i) b.tick();
    return before - F(b, enemy).ships;
}
}  // namespace

TEST(rev54_three_lasers_deal_three_times_the_damage) {
    const int one = damageWithShooters(1);
    CHECK(one > 0);
    CHECK_EQ(damageWithShooters(3), one * 3);
}

// 段階 114・115: 艦隊（旗艦）が沈んだら、その分隊も沈む。2 隻ずつ、kOrphanSinkIntervalTicks ごとに連鎖して沈む。ほかの艦隊の分隊は残る。
TEST(rev54_squads_sink_two_at_a_time_after_their_flagship) {
    Battle b = threeVsThree();
    const int f2 = allyFlagId(b, 2), f3 = allyFlagId(b, 3);
    CHECK(b.splitSquadron(f2, 5));
    CHECK(b.splitSquadron(f3, 2));
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(f2)].alive = false;
    s.fleets[static_cast<size_t>(f2)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    for (int i = 0; i < kOrphanSinkIntervalTicks - 1; ++i) r.tick();
    CHECK_EQ(aliveFleets(r, 0, 2), 5);  // まだ 1 隻も沈まない
    r.tick();
    CHECK_EQ(aliveFleets(r, 0, 2), 3);  // 2 隻
    for (int i = 0; i < kOrphanSinkIntervalTicks; ++i) r.tick();
    CHECK_EQ(aliveFleets(r, 0, 2), 1);
    for (int i = 0; i < kOrphanSinkIntervalTicks; ++i) r.tick();
    CHECK_EQ(aliveFleets(r, 0, 2), 0);
    CHECK_EQ(aliveFleets(r, 0, 3), 3);  // 旗艦 + 分隊 2 は無傷
}

TEST(rev54_orphan_squads_sink_lowest_id_first) {
    Battle b = threeVsThree();
    const int f2 = allyFlagId(b, 2);
    CHECK(b.splitSquadron(f2, 4));
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(f2)].alive = false;
    s.fleets[static_cast<size_t>(f2)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    std::vector<int> ids;
    for (const Fleet& f : r.fleets())
        if (f.alive && f.team == 0 && f.player == 2 && !isFlagship(f.index)) ids.push_back(f.id);
    for (int i = 0; i < kOrphanSinkIntervalTicks; ++i) r.tick();
    CHECK(!r.fleets()[static_cast<size_t>(ids[0])].alive);
    CHECK(!r.fleets()[static_cast<size_t>(ids[1])].alive);
    CHECK(r.fleets()[static_cast<size_t>(ids[2])].alive);
    CHECK(r.fleets()[static_cast<size_t>(ids[3])].alive);
}
