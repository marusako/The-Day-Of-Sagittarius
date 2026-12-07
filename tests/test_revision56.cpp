// 段階 123: 分隊は、止まっている分隊どうしだけが重ならない。動いている分隊は、ほかの分隊と重なって通り抜ける（よけない・押し合わない）。
#include <algorithm>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
Battle scene() {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 4200.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 800.0}));
    return b;
}

int addSquad(Battle& b, int mainId, Vec2 p) {
    CHECK(b.splitSquadron(mainId, 1));
    const int id = b.fleets().back().id;
    CHECK(b.warpFleet(id, p));
    return id;
}
}  // namespace

TEST(rev56_moving_squad_passes_through_a_stopped_squad_and_does_not_push_it) {
    Battle b = scene();
    const Vec2 parked{2500.0, 2800.0};
    const int still = addSquad(b, 0, parked);
    const int mover = addSquad(b, 0, Vec2{2500.0, 3100.0});
    CHECK(b.setDestination(mover, Vec2{2500.0, 2500.0}));
    double minGap = 1e9;
    for (int i = 0; i < 60 * kTicksPerSec && F(b, mover).hasDest; ++i) {
        b.tick();
        minGap = std::min(minGap, dist(F(b, mover).pos, F(b, still).pos));
    }
    CHECK(minGap < kSquadRadius);  // 中心が近くまで重なって通り抜けた（よけて回り込んでいない）
    CHECK(!F(b, mover).hasDest);
    CHECK(dist(F(b, mover).pos, Vec2{2500.0, 2500.0}) < 1.0);
    CHECK(dist(F(b, still).pos, parked) < 1e-6);  // 止まっている側は押されない
}

TEST(rev56_two_moving_squads_pass_through_each_other_head_on) {
    Battle b = scene();
    const int a = addSquad(b, 0, Vec2{2500.0, 2500.0});
    const int c = addSquad(b, 0, Vec2{2500.0, 3000.0});
    CHECK(b.setDestination(a, Vec2{2500.0, 3000.0}));
    CHECK(b.setDestination(c, Vec2{2500.0, 2500.0}));
    double minGap = 1e9, maxSide = 0.0;
    for (int i = 0; i < 60 * kTicksPerSec && (F(b, a).hasDest || F(b, c).hasDest); ++i) {
        b.tick();
        minGap = std::min(minGap, dist(F(b, a).pos, F(b, c).pos));
        maxSide = std::max(maxSide, std::max(std::abs(F(b, a).pos.x - 2500.0), std::abs(F(b, c).pos.x - 2500.0)));
    }
    CHECK(minGap < kSquadRadius);  // すれ違いで重なる
    CHECK(maxSide < 1.0);          // 横によけない
    CHECK(dist(F(b, a).pos, Vec2{2500.0, 3000.0}) < 1.0);
    CHECK(dist(F(b, c).pos, Vec2{2500.0, 2500.0}) < 1.0);
}

TEST(rev56_stopped_squads_still_do_not_overlap) {
    Battle b = scene();
    const int a = addSquad(b, 0, Vec2{2500.0, 2500.0});
    const int c = addSquad(b, 0, Vec2{2500.0, 3000.0});
    CHECK(b.warpFleet(c, F(b, a).pos));  // 同じ位置に止まっている
    b.tick();
    CHECK(dist(F(b, a).pos, F(b, c).pos) >= 2.0 * kSquadRadius - 1e-6);
}

TEST(rev56_squads_ending_at_the_same_point_do_not_end_up_overlapping) {
    Battle b = scene();
    const int a = addSquad(b, 0, Vec2{2300.0, 3000.0});
    const int c = addSquad(b, 0, Vec2{2700.0, 3000.0});
    CHECK(b.setDestination(a, Vec2{2500.0, 2500.0}));
    CHECK(b.setDestination(c, Vec2{2500.0, 2500.0}));
    for (int i = 0; i < 120 * kTicksPerSec; ++i) b.tick();
    CHECK(!F(b, a).hasDest && !F(b, c).hasDest);
    CHECK(dist(F(b, a).pos, F(b, c).pos) >= 2.0 * kSquadRadius - 1e-6);  // 着いて止まれば離れる
}
