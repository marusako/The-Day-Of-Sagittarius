// 段階 57（修正 31）の core: CONDITION に轟沈した味方を残す。仕様は docs/plans/42-revision31.md の B。
// 公開の API だけで確かめる。WAY の見た目（A）と描画・クリック（win）はここでは扱わない。
#include <string>
#include <vector>

#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

std::string join31(const std::vector<int>& v) {
    std::string r = "[";
    for (int x : v) r += std::to_string(x) + ",";
    return r + "]";
}

#define CHECK_IDS(actual, ...) CHECK_EQ(join31(actual), join31(std::vector<int>{__VA_ARGS__}))

// n 対 n: 味方旗艦 id 0..n-1、敵旗艦 id n..2n-1。
Battle teams31(int n) {
    return Battle(makeConfig(n, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
}

Battle killed31(const Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

}  // namespace

TEST(rev31_condition_keeps_one_dead_ally) {
    Battle k = killed31(teams31(3), 1);
    CHECK(!F(k, 1).alive);
    CHECK(hasAllyFlagships(k, 0));
    CHECK_IDS(conditionIds(k, 0, {}), 1, 2);
}

TEST(rev31_condition_keeps_all_dead_allies) {
    Battle k = killed31(killed31(teams31(3), 1), 2);
    CHECK(!F(k, 1).alive);
    CHECK(!F(k, 2).alive);
    CHECK(hasAllyFlagships(k, 0));
    CHECK_IDS(conditionIds(k, 0, {}), 1, 2);
}

// 味方が全滅しても、ロックした敵（見えている）の一覧へ切り替わらない。
TEST(rev31_condition_dead_allies_are_not_replaced_by_locked_enemies) {
    Battle b = teams31(3);
    CHECK(b.warpFleet(0, Vec2{300.0, b.mapH() - 300.0}));
    CHECK(b.warpFleet(3, Vec2{340.0, b.mapH() - 300.0}));
    Battle k = killed31(killed31(b, 1), 2);
    CHECK(k.isPointVisible(0, F(k, 3).pos));
    CHECK_IDS(conditionIds(k, 0, {3}), 1, 2);
}

// 分隊の操作中も親と同じ扱い。
TEST(rev31_condition_keeps_dead_allies_while_squad_selected) {
    Battle b = teams31(3);
    CHECK(b.splitSquadron(0, 1));  // id 6
    Battle k = killed31(killed31(b, 1), 2);
    CHECK(hasAllyFlagships(k, 6));
    CHECK_IDS(conditionIds(k, 6, {}), 1, 2);
}

// 5v5: 死んだ旗艦も id の順に並び、最大 4 行。
TEST(rev31_condition_dead_allies_stay_in_id_order_max_four) {
    Battle k = killed31(killed31(teams31(5), 0), 3);
    CHECK_IDS(conditionIds(k, 2, {}), 0, 1, 3, 4);
}

// 死んだ味方は旗艦だけが出る。その分隊は、生きていても死んでいても出ない。
TEST(rev31_condition_dead_ally_squads_are_not_listed) {
    Battle b = teams31(3);
    CHECK(b.splitSquadron(1, 2));  // id 6, 7
    Battle k = killed31(killed31(b, 1), 6);
    CHECK(!F(k, 6).alive);
    CHECK(F(k, 7).alive);
    CHECK_IDS(conditionIds(k, 0, {}), 1, 2);
}

// 1v1 は変わらない: 味方の旗艦は無く、ロックした敵の一覧（死んだ敵は出さない）。自分の分隊が沈んでも同じ。
TEST(rev31_condition_duel_is_unchanged) {
    Battle b = teams31(1);
    CHECK(b.splitSquadron(1, 2));  // 敵分隊 id 2, 3
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 4
    CHECK(b.warpFleet(0, Vec2{300.0, b.mapH() - 300.0}));
    for (int i = 1; i <= 3; ++i) CHECK(b.warpFleet(i, Vec2{300.0 + 20.0 * i, b.mapH() - 300.0}));
    Battle k = killed31(killed31(b, 2), 4);
    CHECK(!hasAllyFlagships(k, 0));
    CHECK_IDS(conditionIds(k, 0, {3, 2, 1}), 1, 3);
    CHECK_EQ(join31(conditionIds(k, 0, {})), std::string("[]"));
}
