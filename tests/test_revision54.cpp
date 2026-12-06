// 段階 115（修正 54）: 分隊の複数操作（艦隊と分隊は同時に操作しない）と、命令後に親の艦隊へ戻る先。
// 仕様は docs/plans/65-revision54.md。
#include <vector>

#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方の旗艦 id 0 に分隊 id 2, 3, 4。敵旗艦は id 1。
Battle withSquads() {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 3));
    return b;
}
}  // namespace

TEST(rev54b_shift_click_squad_while_fleet_selected_drops_the_fleet) {
    Battle b = withSquads();
    const Selection s = shiftClickSelect(b, Selection{0, {}}, 2);
    CHECK_EQ(s.main, 2);
    CHECK(s.group.empty());
}

TEST(rev54b_shift_click_squad_adds_it_to_the_multi_selection) {
    Battle b = withSquads();
    Selection s = shiftClickSelect(b, Selection{2, {}}, 3);
    CHECK_EQ(s.main, 2);
    CHECK_EQ(s.group.size(), 1u);
    CHECK_EQ(s.group[0], 3);
    s = shiftClickSelect(b, s, 4);
    CHECK_EQ(s.group.size(), 2u);
}

TEST(rev54b_shift_click_again_removes_it) {
    Battle b = withSquads();
    Selection s{2, {3, 4}};
    s = shiftClickSelect(b, s, 3);
    CHECK_EQ(s.main, 2);
    CHECK_EQ(s.group.size(), 1u);
    CHECK_EQ(s.group[0], 4);
}

TEST(rev54b_removing_the_main_squad_promotes_the_next_one) {
    Battle b = withSquads();
    Selection s = shiftClickSelect(b, Selection{2, {3, 4}}, 2);
    CHECK_EQ(s.main, 3);
    CHECK_EQ(s.group.size(), 1u);
    CHECK_EQ(s.group[0], 4);
    s = shiftClickSelect(b, s, 3);  // 1 隻に減ったら単体操作
    CHECK_EQ(s.main, 4);
    CHECK(s.group.empty());
}

TEST(rev54b_shift_click_on_a_fleet_changes_nothing) {
    Battle b = withSquads();
    Selection s = shiftClickSelect(b, Selection{2, {3}}, 0);  // 分隊を選んでいる間の旗艦
    CHECK_EQ(s.main, 2);
    CHECK_EQ(s.group.size(), 1u);
    s = shiftClickSelect(b, Selection{0, {}}, 0);              // 旗艦を選んでいる間の旗艦
    CHECK_EQ(s.main, 0);
    CHECK(s.group.empty());
}

TEST(rev54b_shift_click_ignores_dead_enemy_and_invalid_ids) {
    Battle b = withSquads();
    BattleSnapshot snap = b.snapshot();
    snap.fleets[3].alive = false;
    snap.fleets[3].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(snap, r));
    Selection s{2, {}};
    for (int id : {3, 1, 99, -1}) {  // 死んだ分隊・敵・範囲外
        const Selection t = shiftClickSelect(r, s, id);
        CHECK_EQ(t.main, 2);
        CHECK(t.group.empty());
    }
}

TEST(rev54b_releaseTarget_is_the_parent_fleet) {
    Battle b = withSquads();
    CHECK_EQ(releaseTarget(b, 2), 0);
    CHECK_EQ(releaseTarget(b, 4), 0);
    CHECK_EQ(releaseTarget(b, 0), 0);
    CHECK_EQ(releaseTarget(b, 99), -1);
}

TEST(rev54b_releaseTarget_is_minus_one_when_the_parent_is_dead) {
    Battle b = withSquads();
    BattleSnapshot snap = b.snapshot();
    snap.fleets[0].alive = false;
    snap.fleets[0].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(snap, r));
    CHECK_EQ(releaseTarget(r, 2), -1);
}

// G（集合）: 旗艦を選んでいればその艦隊の全分隊、分隊だけを選んでいれば選んだ分隊だけ。
TEST(rev54b_gather_targets_only_the_chosen_squads) {
    Battle b = withSquads();
    orderGatherFor(b, {2, 3});
    CHECK(b.fleets()[2].gathering);
    CHECK(b.fleets()[3].gathering);
    CHECK(!b.fleets()[4].gathering);
    Battle c = withSquads();
    orderGatherFor(c, {0});
    for (int id : {2, 3, 4}) CHECK(c.fleets()[static_cast<size_t>(id)].gathering);
}
