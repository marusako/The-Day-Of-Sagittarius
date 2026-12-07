// 段階 115（修正 54）: 分隊の複数操作（艦隊と分隊は同時に操作しない）と、命令後に親の艦隊へ戻る先。
// 仕様は docs/plans/65-revision54.md。
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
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

// 段階 115: 集合は、もう一度押すとキャンセルできる。キャンセルすると集合前の指示・行動に戻る。
namespace {
Battle farSquadsWithOrders() {
    Battle b = withSquads();  // 旗艦 0、分隊 2, 3, 4
    for (int id : {2, 3, 4}) CHECK(b.warpFleet(id, Vec2{F(b, 0).pos.x + 50.0 * id, F(b, 0).pos.y - 500.0}));
    CHECK(b.setDestination(2, Vec2{1000.0, 2000.0}));
    b.setOrdered(2, true);  // ユーザーが移動を指示した分隊
    CHECK(b.setDestination(3, Vec2{1500.0, 2200.0}));  // CPU が決めた行き先（ordered でない）
    return b;
}
}  // namespace

TEST(rev54b_cancelGather_restores_the_order_before_gathering) {
    Battle b = farSquadsWithOrders();
    CHECK(b.orderGather(2));
    CHECK(F(b, 2).gathering);
    CHECK(b.cancelGather(2));
    CHECK(!F(b, 2).gathering);
    CHECK(F(b, 2).hasDest);
    CHECK(near(F(b, 2).dest.x, 1000.0) && near(F(b, 2).dest.y, 2000.0));
    CHECK(F(b, 2).ordered);
}

TEST(rev54b_cancelGather_gives_a_cpu_squad_back_to_the_cpu) {
    Battle b = farSquadsWithOrders();
    CHECK(b.orderGather(3));
    b.setOrdered(3, true);  // 集合の指示（orderGatherFor と同じ）
    CHECK(b.cancelGather(3));
    CHECK(!F(b, 3).gathering);
    CHECK(!F(b, 3).ordered);  // 指示が無かったので CPU に戻る
    CHECK(F(b, 3).hasDest);
    CHECK(near(F(b, 3).dest.x, 1500.0));
}

TEST(rev54b_cancelGather_for_an_idle_squad_stops_it_in_place) {
    Battle b = farSquadsWithOrders();
    CHECK(b.orderGather(4));
    for (int i = 0; i < 20; ++i) b.tick();
    const Vec2 here = F(b, 4).pos;
    CHECK(b.cancelGather(4));
    CHECK(!F(b, 4).gathering);
    CHECK(!F(b, 4).hasDest);
    for (int i = 0; i < 10; ++i) b.tick();
    CHECK(near(F(b, 4).pos.x, here.x, 1e-6) && near(F(b, 4).pos.y, here.y, 1e-6));
}

TEST(rev54b_cancelGather_fails_when_not_gathering) {
    Battle b = farSquadsWithOrders();
    CHECK(!b.cancelGather(2));
    CHECK(!b.cancelGather(0));   // 旗艦
    CHECK(!b.cancelGather(99));
}

TEST(rev54b_toggleGatherFor_gathers_then_cancels_on_the_second_press) {
    Battle b = farSquadsWithOrders();
    CHECK(toggleGatherFor(b, {0}));  // 旗艦を選んでいる: 全分隊が集合
    for (int id : {2, 3, 4}) CHECK(F(b, id).gathering);
    CHECK(!toggleGatherFor(b, {0}));  // もう一度: キャンセル
    for (int id : {2, 3, 4}) CHECK(!F(b, id).gathering);
    CHECK(near(F(b, 2).dest.x, 1000.0));
    CHECK(F(b, 2).ordered);
    CHECK(!F(b, 3).ordered);
}

TEST(rev54b_toggleGatherFor_gathers_again_when_only_some_are_gathering) {
    Battle b = farSquadsWithOrders();
    CHECK(b.orderGather(2));
    CHECK(toggleGatherFor(b, {2, 3}));  // 一部だけ集合中: キャンセルではなく、全員を集合
    CHECK(F(b, 2).gathering && F(b, 3).gathering);
}

// 段階 115: CPU の分隊は、敵旗艦の見張りを優先しつつ、手の空いている攻撃用の分隊が、見えている敵の分隊を追従して捕捉し続ける。
namespace {
// 1v1。初動を終わらせた時刻から、CPU（敵）の分隊を全員その場で止めた状態で始める。味方旗艦 id 0 は遠く（敵旗艦から見えない）。
Battle cpuScene(AiRunner& r) {
    Battle b(makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33}));
    r.update(b);  // CPU が分隊を出す
    BattleSnapshot s = b.snapshot();
    s.tickCount = 600 * kTicksPerSec - (600 * kTicksPerSec) % kAiIntervalTicks;
    Battle later(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, later));
    for (const Fleet& f : later.fleets())
        if (f.alive && f.team == 1 && f.index >= 2) CHECK(later.warpFleet(f.id, f.pos));
    return later;
}
int humanSquadNear(Battle& b, Vec2 where) {
    CHECK(b.splitSquadron(0, 1));
    const int id = b.fleets().back().id;
    CHECK(b.warpFleet(id, where));
    return id;
}
}  // namespace

TEST(rev54b_cpu_attack_squad_follows_a_visible_enemy_squad_when_the_flagship_is_unknown) {
    SetupConfig sc;
    sc.enemyAi = 2;
    AiRunner r(sc);
    Battle b = cpuScene(r);
    CHECK(b.warpFleet(0, Vec2{500.0, 6500.0}));  // 敵旗艦から遠い
    const Vec2 cpu = F(b, 1).pos;
    const int mine = humanSquadNear(b, Vec2{cpu.x, cpu.y + 250.0});  // CPU の旗艦の視界の外・分隊のどれかの視界の中
    bool seen = false;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 1 && f.index >= 2 && b.isVisible(1, mine)) seen = true;
    CHECK(seen);
    r.update(b);
    bool followed = false;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 1 && f.index >= 2 && f.followTarget == mine) followed = true;
    CHECK(followed);
}

TEST(rev54b_cpu_squads_do_not_chase_squads_while_the_enemy_flagship_is_in_sight) {
    SetupConfig sc;
    sc.enemyAi = 2;
    AiRunner r(sc);
    Battle b = cpuScene(r);
    const Vec2 cpu = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{cpu.x, cpu.y + 150.0}));  // 敵旗艦が見えている（旗艦が優先）
    humanSquadNear(b, Vec2{cpu.x + 60.0, cpu.y + 150.0});
    r.update(b);
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 1 && f.index >= 2) CHECK_EQ(f.followTarget, -1);
}
