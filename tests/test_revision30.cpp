// 段階 56（修正 30）の core: 味方のほかの旗艦がいるか（1v1 の CONDITION は何も出さない。段階 105 で敵の情報は廃止）。
// 仕様は docs/plans/41-revision30.md。公開の API だけで確かめる。
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

const Vec2 kMe{2500.0, 5000.0};  // 味方の旗艦を置く位置
const Vec2 kFar{4800.0, 300.0};  // 味方から見えない位置

// 1v1: 味方旗艦 id 0 は kMe、敵旗艦 id 1 は見えない kFar。
Battle duel30() {
    Battle b(makeConfig(1, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.warpFleet(0, kMe));
    CHECK(b.warpFleet(1, kFar));
    CHECK(!b.isVisible(0, 1));
    return b;
}

Battle killed30(const Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

}  // namespace

// =============================== hasAllyFlagships ===============================

TEST(rev30_has_ally_flagships_false_in_duel_even_with_squads) {
    Battle b = duel30();
    CHECK(!hasAllyFlagships(b, 0));
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK(!hasAllyFlagships(b, 0));
    CHECK(!hasAllyFlagships(b, 2));
}

TEST(rev30_has_ally_flagships_true_in_3v3) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(hasAllyFlagships(b, 0));
    CHECK(hasAllyFlagships(b, 1));
    CHECK(b.splitSquadron(0, 1));  // id 6
    CHECK(hasAllyFlagships(b, 6));
}

// conditionIds と同じ判定（段階 57）: 味方のほかの旗艦が全滅しても true。
TEST(rev30_has_ally_flagships_true_when_other_allies_are_dead) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    Battle one = killed30(b, 1);
    CHECK(hasAllyFlagships(one, 0));
    Battle none = killed30(one, 2);
    CHECK(hasAllyFlagships(none, 0));
}
