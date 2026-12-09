// 段階 157（docs/plans/79-speed-scale.md）: 速さの目盛りを 2 倍にし、開始を 2 速にする。
#include "core/replay.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(speedscale_new_speed_2_equals_old_speed_4) {
    for (int s : {0, 10, 34, 50, 100}) {
        const double oldSpeed4 = 4 * (10 + s * 0.4) * 0.33;
        CHECK(near(fleetSpeed(2, s), oldSpeed4, 1e-9));
    }
}

TEST(speedscale_default_battle_starts_at_speed_2) {
    CHECK_EQ(kStartSpeed, 2);
    Battle b(BattleConfig{});
    for (const Fleet& f : b.fleets()) CHECK_EQ(f.speedLevel, 2);
}

TEST(speedscale_explicit_start_speed_0_and_4_are_kept) {
    for (int sp : {0, 4}) {
        BattleConfig c;
        c.startSpeed = sp;
        Battle b(c);
        for (const Fleet& f : b.fleets()) CHECK_EQ(f.speedLevel, sp);
    }
}

namespace {
// 速度 speed の味方旗艦が、遠い目的地へ seconds 秒向かって進んだ距離。
double travelled(int speed, double seconds) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.startSpeed = speed;
    Battle b(c);
    const Vec2 start = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{testMapW(1), start.y}));  // 4000 以上先
    runSeconds(b, seconds);
    CHECK(F(b, 0).hasDest);  // まだ着いていない
    return dist(start, F(b, 0).pos);
}
}  // namespace

TEST(speedscale_speed_4_travels_twice_as_far_as_speed_2) {
    const double d2 = travelled(2, 5);
    const double d4 = travelled(4, 5);
    CHECK(d2 > 0.0);
    CHECK(near(d4, 2.0 * d2, 1e-6));
}

TEST(speedscale_sim_version_is_2) {
    CHECK_EQ(kSimVersion, 2);
}
