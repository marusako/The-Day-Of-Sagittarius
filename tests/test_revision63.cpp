// 段階 133: 分隊の通常の速度レベルは 4（艦隊の最速と同じ）。集合中は 6（段階 135。艦隊最速の 1.5 倍）。版 13 までの保存値は読まない。
#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev63_squad_speed_defaults_are_four) {
    CHECK_EQ(WeaponTuning{}.squadSpeed, 4);
    CHECK_EQ(gameDefaultTuning().squadSpeed, 4);
    CHECK_EQ(defaultSettings().tune.squadSpeed, 4);
}

TEST(rev63_squad_levels_are_4_moving_6_gathering_0_stopped) {
    Battle b(BattleConfig{});
    CHECK(b.splitSquadron(0, 1));
    const int sq = b.fleets().back().id;
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(sq, Vec2{p.x, p.y - 1000.0}));
    CHECK_EQ(F(b, sq).speedLevel, 0);  // 停止中
    CHECK(b.setDestination(sq, Vec2{p.x, p.y - 1500.0}));
    CHECK_EQ(F(b, sq).speedLevel, 4);  // 移動中
    b.tick();
    CHECK(b.orderGather(sq));
    CHECK_EQ(F(b, sq).speedLevel, 6);  // 集合中
}

TEST(rev63_moving_squad_is_as_fast_as_a_flagship_at_max_speed_and_gathering_is_faster) {
    Battle b(BattleConfig{});
    CHECK(b.setSpeed(0, kMaxSpeed));
    CHECK(b.splitSquadron(0, 1));
    const int sq = b.fleets().back().id;
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(sq, Vec2{p.x, p.y - 1000.0}));
    CHECK(b.setDestination(sq, Vec2{p.x, p.y - 1500.0}));
    const double flagshipStep = fleetSpeed(kMaxSpeed, b.speedStat(0)) / kTicksPerSec;
    Vec2 before = F(b, sq).pos;
    b.tick();
    CHECK(near(dist(before, F(b, sq).pos), flagshipStep, 1e-6));  // 艦隊の最速と同じ
    CHECK(b.orderGather(sq));
    before = F(b, sq).pos;
    b.tick();
    CHECK(near(dist(before, F(b, sq).pos), flagshipStep * 6.0 / 4.0, 1e-6));  // 集合は 1.5 倍
}

TEST(rev63_squad_speed_saved_by_format_13_is_ignored_but_format_14_is_read) {
    CHECK_EQ(parseSettings("format=13\ntune.squadSpeed=5\n").tune.squadSpeed, 4);
    CHECK_EQ(parseSettings("format=14\ntune.squadSpeed=5\n").tune.squadSpeed, 5);
    CHECK_EQ(parseSettings("format=14\ntune.squadSpeed=4\n").tune.squadSpeed, 4);
}
