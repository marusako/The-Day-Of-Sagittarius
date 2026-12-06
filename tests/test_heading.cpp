// 段階 20: 艦隊の向き（Fleet::heading）。仕様は docs/plans/10-revision5.md の「2. 艦隊の向き」。
#include <cmath>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
const double kPi = std::acos(-1.0);
}

TEST(heading_initial_ally_up_enemy_down) {
    BattleConfig c = fastConfig(3);
    Battle b(c);
    for (const Fleet& f : b.fleets()) {
        CHECK(near(f.heading, f.team == 0 ? -kPi / 2 : kPi / 2, 1e-12));
    }
}

TEST(heading_follows_movement_vector_after_a_tick) {
    const double cx = testMapW(1) / 2.0;
    const Vec2 dests[] = {{cx + 500.0, testAllyBaseY(1)}, {cx, testAllyBaseY(1) - 600.0}, {cx - 500.0, testAllyBaseY(1)}, {cx + 400.0, testAllyBaseY(1) - 600.0}, {cx - 400.0, testAllyBaseY(1) - 300.0}};
    for (Vec2 d : dests) {
        Battle b(movingConfig());
        Vec2 p = F(b, 0).pos;
        CHECK(b.setDestination(0, d));
        b.tick();
        CHECK(!near(F(b, 0).pos.x, p.x, 1e-12) || !near(F(b, 0).pos.y, p.y, 1e-12));  // 実際に動いた
        double expect = std::atan2(F(b, 0).pos.y - p.y, F(b, 0).pos.x - p.x);
        CHECK(near(F(b, 0).heading, expect, 1e-9));
    }
}

TEST(heading_east_is_zero_and_south_is_half_pi) {
    Battle b(movingConfig());
    CHECK(b.setDestination(0, Vec2{testMapW(1) / 2.0 + 500.0, testAllyBaseY(1)}));
    b.tick();
    CHECK(near(F(b, 0).heading, 0.0, 1e-9));
    CHECK(b.setDestination(0, Vec2{F(b, 0).pos.x, testAllyBaseY(1) + 300.0}));
    b.tick();
    CHECK(near(F(b, 0).heading, kPi / 2, 1e-9));
}

TEST(heading_unchanged_without_destination) {
    Battle b(fastConfig());
    b.tick();
    runSeconds(b, 1.0);
    CHECK(near(F(b, 0).heading, -kPi / 2, 1e-12));
    CHECK(near(F(b, 1).heading, kPi / 2, 1e-12));
}

TEST(heading_kept_after_arrival) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{testMapW(1) / 2.0 + 300.0, testAllyBaseY(1)}));  // 東へ。到着済み
    double h = F(b, 0).heading;
    CHECK(near(h, 0.0, 1e-9));
    runSeconds(b, 2.0);
    CHECK(F(b, 0).heading == h);
}

TEST(heading_of_unmoved_fleet_is_not_touched_by_others_moving) {
    Battle b(fastConfig());
    CHECK(b.setDestination(0, Vec2{testMapW(1) / 2.0 + 500.0, testAllyBaseY(1)}));
    runSeconds(b, 1.0);
    CHECK(near(F(b, 1).heading, kPi / 2, 1e-12));
}

TEST(heading_squadron_inherits_parent_heading) {
    Battle b(movingConfig());
    CHECK(b.splitSquadron(0, 1));  // 動く前: 上向きを引き継ぐ
    CHECK(near(F(b, 2).heading, -kPi / 2, 1e-12));
    CHECK(b.setDestination(0, Vec2{testMapW(1) / 2.0 + 500.0, testAllyBaseY(1)}));
    runSeconds(b, 1.0);
    double h = F(b, 0).heading;
    CHECK(near(h, 0.0, 1e-9));
    CHECK(b.splitSquadron(0, 2));  // id 3, 4
    CHECK(F(b, 3).heading == h);
    CHECK(F(b, 4).heading == h);
}

TEST(heading_enemy_squadron_inherits_enemy_heading) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 1));
    CHECK(near(F(b, 2).heading, kPi / 2, 1e-12));
}
