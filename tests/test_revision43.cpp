// 段階 99: 集合中の分隊は 1 速い／艦隊円の直径の既定は 2 マス。仕様は docs/plans/54-revision43.md。
#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev43_gathering_squad_is_one_level_faster) {
    Battle b(BattleConfig{});
    CHECK(b.splitSquadron(0, 1));
    const int sq = b.fleets().back().id;
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(sq, Vec2{p.x, p.y - 1000.0}));
    CHECK(b.setDestination(sq, Vec2{p.x, p.y - 1500.0}));
    CHECK_EQ(F(b, sq).speedLevel, 5);
    b.tick();
    CHECK(b.orderGather(sq));
    CHECK_EQ(F(b, sq).speedLevel, 6);
    const Vec2 before = F(b, sq).pos;
    b.tick();
    CHECK(near(dist(before, F(b, sq).pos), 6.0 * fleetSpeed(1, b.speedStat(0)) / kTicksPerSec, 1e-6));
    CHECK(b.setDestination(sq, Vec2{p.x, p.y - 1500.0}));  // 移動の指示に戻せば通常の速さ
    CHECK_EQ(F(b, sq).speedLevel, 5);
}

TEST(rev43_gather_speed_never_exceeds_the_limit) {
    BattleConfig c;
    c.tune.squadSpeed = kMaxSquadSpeed;
    Battle b(c);
    CHECK(b.splitSquadron(0, 1));
    const int sq = b.fleets().back().id;
    CHECK(b.warpFleet(sq, Vec2{100.0, 100.0}));
    CHECK(b.orderGather(sq));
    CHECK_EQ(F(b, sq).speedLevel, kMaxSquadSpeed);
}

TEST(rev43_circle_default_is_two_cells_and_old_value_is_ignored) {
    CHECK_EQ(gameDefaultTuning().fleetCircleRadius, 200);
    CHECK_EQ(defaultSettings().tune.fleetCircleRadius, 200);
    const Settings r = parseSettings("format=6\ntune.fleetCircleRadius=150\n");
    CHECK_EQ(r.tune.fleetCircleRadius, 200);
    CHECK_EQ(parseSettings("format=8\ncombat.missileInterval=80\n").missileInterval, 80);
    Settings s = defaultSettings();
    s.tune.fleetCircleRadius = 150;
    CHECK_EQ(parseSettings(serializeSettings(s)).tune.fleetCircleRadius, 150);
}
