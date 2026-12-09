// 段階 143: 速度配分の効きを強くする（案 α）。仕様は docs/plans/68-online.md の「段階 143」。
// fleetSpeed(level, stat) = clampSpeed(level) × (10 + stat × 0.4) × kSpeedScale（kSpeedScale = 0.33）。
#include <cmath>

#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 速度配分 s の味方旗艦（level）を、真北の遠くへ向かわせて ticks 進めたときの移動距離。
double flagshipMoved(int speedStat, int level, int ticks) {
    Battle b(makeConfig(1, StatusAllocation{speedStat, 100 - speedStat, 0}, StatusAllocation{0, 100, 0}));
    const Vec2 start = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{start.x, start.y - 4000.0}));
    CHECK(b.setSpeed(0, level));
    for (int i = 0; i < ticks; ++i) b.tick();
    return dist(start, F(b, 0).pos);
}

// 速度配分 s の味方の分隊を本隊の 1000 北へ置き、order（true なら集合、false なら北 3000 へ移動）で ticks 進めた移動距離。
double squadMoved(int speedStat, bool gather, int ticks) {
    BattleConfig c = makeConfig(1, StatusAllocation{speedStat, 100 - speedStat, 0}, StatusAllocation{0, 100, 0});
    Battle b(c);
    CHECK(b.splitSquadron(0, 1));
    const int sq = b.fleets().back().id;
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(sq, Vec2{p.x, p.y - 1000.0}));
    if (gather) {
        CHECK(b.orderGather(sq));
    } else {
        CHECK(b.setDestination(sq, Vec2{p.x, p.y - 4000.0}));
    }
    const Vec2 before = F(b, sq).pos;
    for (int i = 0; i < ticks; ++i) b.tick();
    return dist(before, F(b, sq).pos);
}

Battle scene(int speedStat) {
    Battle b(makeConfig(1, StatusAllocation{speedStat, 100 - speedStat, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.setDestination(0, Vec2{2500.0, 3000.0}));
    CHECK(b.setSpeed(0, kMaxSpeed));
    const int sq = b.fleets().back().id;
    CHECK(b.setDestination(sq, Vec2{2000.0, 4000.0}));
    return b;
}

}  // namespace

// 1. 値・比・単調性
TEST(rev69_fleet_speed_values) {
    CHECK(near(fleetSpeed(1, 0), 6.6, 1e-9));
    CHECK(near(fleetSpeed(1, 34), 15.576, 1e-9));
    CHECK(near(fleetSpeed(1, 100), 33.0, 1e-9));
    CHECK(near(fleetSpeed(4, 100), 132.0, 1e-9));
    for (int s : {0, 34, 100}) CHECK(near(fleetSpeed(0, s), 0.0, 1e-12));
    CHECK(near(fleetSpeed(1, 100) / fleetSpeed(1, 0), 5.0, 1e-9));
}

TEST(rev69_fleet_speed_is_monotone_in_level_and_stat) {
    for (int s = 0; s < 100; ++s) CHECK(fleetSpeed(4, s + 1) > fleetSpeed(4, s));
    for (int l = 0; l < kMaxSpeed; ++l) CHECK(fleetSpeed(l + 1, 34) > fleetSpeed(l, 34));
}

// 2. 配分 34 の速さは旧式とほぼ同じ
TEST(rev69_stat_34_speed_is_within_2_percent_of_old_formula) {
    const double old = 2.0 * (10.0 + 34 * 0.2) * 0.46;  // 旧の式の 2 倍 = 15.456（段階 157 で速さが 2 倍）
    CHECK(std::fabs(fleetSpeed(1, 34) - old) <= old * 0.02);
}

// 3. 旗艦の移動距離
TEST(rev69_flagship_moved_distance_matches_fleet_speed) {
    const int ticks = 2 * kTicksPerSec;
    for (int s : {0, 34, 100}) {
        CHECK(near(flagshipMoved(s, kMaxSpeed, ticks), fleetSpeed(kMaxSpeed, s) * ticks / kTicksPerSec, 1e-6));
    }
    CHECK(near(flagshipMoved(100, kMaxSpeed, ticks) / flagshipMoved(0, kMaxSpeed, ticks), 5.0, 1e-9));
}

// 4. 分隊の通常速度・集合速度
TEST(rev69_squad_normal_speed_scales_with_allocation) {
    const int ticks = kTicksPerSec;
    BattleConfig c;
    const int sqLevel = c.tune.squadSpeed;
    for (int s : {0, 34, 100}) {
        CHECK(near(squadMoved(s, false, ticks), sqLevel * fleetSpeed(1, s) * ticks / kTicksPerSec, 1e-6));
    }
    CHECK(near(squadMoved(100, false, ticks) / squadMoved(0, false, ticks), 5.0, 1e-9));
}

TEST(rev69_squad_gather_speed_scales_with_allocation) {
    const int ticks = kTicksPerSec;
    BattleConfig c;
    const int level = std::max(kSquadGatherSpeed, c.tune.squadSpeed + 1);
    for (int s : {0, 34, 100}) {
        CHECK(near(squadMoved(s, true, ticks), level * fleetSpeed(1, s) * ticks / kTicksPerSec, 1e-6));
    }
    CHECK(near(squadMoved(100, true, ticks) / squadMoved(0, true, ticks), 5.0, 1e-9));
}

// 5. 決定性
TEST(rev69_deterministic_snapshots_match) {
    for (int s : {0, 34, 100}) {
        Battle a = scene(s);
        Battle b = scene(s);
        for (int i = 0; i < 10 * kTicksPerSec; ++i) {
            a.tick();
            b.tick();
        }
        const BattleSnapshot x = a.snapshot(), y = b.snapshot();
        CHECK_EQ(x.tickCount, y.tickCount);
        CHECK_EQ(x.fleets.size(), y.fleets.size());
        for (size_t i = 0; i < x.fleets.size() && i < y.fleets.size(); ++i) {
            CHECK(x.fleets[i].pos.x == y.fleets[i].pos.x && x.fleets[i].pos.y == y.fleets[i].pos.y);
            CHECK_EQ(x.fleets[i].ships, y.fleets[i].ships);
        }
    }
}
