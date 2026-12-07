// 段階 130: 分隊から分隊は発艦できない（艦隊からだけ）。UI 側の判定（launchLimit・splitFailureReason）が分隊を断る。
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev61_squad_cannot_launch_squads) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
    CHECK_EQ(launchLimit(b, 2), 0);
    CHECK(!splitFailureReason(b, 2, 1).empty());
}

TEST(rev61_flagship_can_still_launch) {
    Battle b(fastConfig());
    CHECK(launchLimit(b, 0) > 0);
    CHECK(splitFailureReason(b, 0, 1).empty());
}
