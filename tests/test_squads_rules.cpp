// 段階 28: 分隊・火力・重ならない（docs/plans/17-revision7.md の「core の外から見える形」）。
#include <string>

#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
Battle cheatBattle() {
    BattleConfig c = fastConfig();
    c.enemyCheat = true;
    return Battle(c);
}
}  // namespace

TEST(rules28_defaults_and_constants) {
    CHECK_EQ(SetupConfig{}.playersChoice, 0);
    CHECK(near(kFleetCircleRadius, 150.0));
    CHECK(near(kFleetRadius, 20.0));
    CHECK(near(kSquadRadius, 6.0));
    CHECK_EQ(kMissilesPerFullFleet, 20);
}

TEST(rules28_split_from_squadron_fails_and_changes_nothing) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    size_t n = b.fleets().size();
    CHECK(!b.splitSquadron(2, 1));
    CHECK(!b.splitSquadron(3, 5));
    CHECK_EQ(b.fleets().size(), n);
    CHECK_EQ(aliveFleets(b, 0, 1), 3);
    CHECK(splitFailureReason(b, 2, 1).find("分隊からは発艦できません") != std::string::npos);
    CHECK(splitFailureReason(b, 0, 1).empty());
}

TEST(rules28_failure_reason_for_squadron_even_with_bad_count) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(!splitFailureReason(b, 2, 1).empty());
}

TEST(rules28_squadron_speed_zero_when_launched) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 3));
    for (int id = 2; id <= 4; ++id) CHECK_EQ(F(b, id).speedLevel, 0);
    b.tick();
    for (int id = 2; id <= 4; ++id) CHECK_EQ(F(b, id).speedLevel, 0);
    CHECK_EQ(F(b, 0).speedLevel, 4);  // 艦隊は従来どおり
}

TEST(rules28_squadron_setSpeed_is_rejected_and_fleet_setSpeed_still_works) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(!b.setSpeed(2, 3));
    CHECK_EQ(F(b, 2).speedLevel, 0);
    CHECK(b.setDestination(2, Vec2{F(b, 2).pos.x, F(b, 2).pos.y - 300.0}));
    CHECK_EQ(F(b, 2).speedLevel, 4);
    CHECK(!b.setSpeed(2, 1));
    CHECK_EQ(F(b, 2).speedLevel, 4);
    CHECK(b.setSpeed(0, 2));
    CHECK_EQ(F(b, 0).speedLevel, 2);
}

TEST(rules28_squadron_speed_4_while_moving_0_on_arrival) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.setDestination(2, Vec2{F(b, 2).pos.x, F(b, 2).pos.y - 100.0}));
    for (int i = 0; i < 3; ++i) {
        b.tick();
        CHECK(F(b, 2).hasDest);
        CHECK_EQ(F(b, 2).speedLevel, 4);
    }
    for (int i = 0; i < 60 * kTicksPerSec && F(b, 2).hasDest; ++i) b.tick();
    CHECK(!F(b, 2).hasDest);
    CHECK_EQ(F(b, 2).speedLevel, 0);
}

TEST(rules28_squadron_speed_4_while_gathering) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 600.0}));
    CHECK_EQ(F(b, 2).speedLevel, 0);
    CHECK(b.orderGather(2));
    CHECK_EQ(F(b, 2).speedLevel, 4);
    b.tick();
    CHECK_EQ(F(b, 2).speedLevel, 4);
}

TEST(rules28_missiles_and_nagato) {
    CHECK_EQ(initialMissiles(15000), 20);
    CHECK_EQ(initialMissiles(999), 0);
    CHECK_EQ(initialMissiles(0), 0);
    Battle b = cheatBattle();
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK_EQ(F(b, 1).missiles, 40);
}

TEST(rules28_firepower) {
    CHECK_EQ(kMissileBaseDamage, 750);
    CHECK_EQ(kShellBaseDamage, 100);
    CHECK_EQ(missileDamage(40, 30), 843);
    CHECK_EQ(shellDamage(40, 30), 112);
    CHECK(shellDamage(40, 30) < missileDamage(40, 30));
    CHECK(kShellSpeed > kMissileSpeed);
    CHECK(kShellRange > kMissileRange);
    CHECK(kCannonIntervalTicks < kDefaultMissileIntervalTicks);
    CHECK(18 * missileDamage(40, 30) >= 15000);
    CHECK(17 * missileDamage(40, 30) < 15000);
}

TEST(rules28_fleets_do_not_overlap_after_tick_enemy_and_ally) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, F(b, 1).pos));  // 敵と同位置
    b.tick();
    CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= 2 * kFleetRadius - 1e-6);
}

TEST(rules28_fleets_pushed_apart_along_center_line) {
    Battle b(fastConfig());
    Vec2 p{kMapWidth / 2.0, kMapHeight / 2.0};
    CHECK(b.warpFleet(0, p));
    CHECK(b.warpFleet(1, Vec2{p.x + 10.0, p.y}));
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= 2 * kFleetRadius - 1e-6);
    CHECK(near(F(b, 0).pos.y, p.y, 1e-6));  // 中心を結ぶ線上
    CHECK(near(F(b, 1).pos.y, p.y, 1e-6));
}

TEST(rules28_same_position_is_resolved_deterministically) {
    Battle a(fastConfig()), c(fastConfig());
    Vec2 p{kMapWidth / 2.0, kMapHeight / 2.0};
    for (Battle* b : {&a, &c}) {
        CHECK(b->warpFleet(0, p));
        CHECK(b->warpFleet(1, p));
        for (int i = 0; i < 3; ++i) b->tick();
        CHECK(dist(F(*b, 0).pos, F(*b, 1).pos) >= 2 * kFleetRadius - 1e-6);
    }
    CHECK(near(F(a, 0).pos.x, F(c, 0).pos.x) && near(F(a, 0).pos.y, F(c, 0).pos.y));
    CHECK(near(F(a, 1).pos.x, F(c, 1).pos.x) && near(F(a, 1).pos.y, F(c, 1).pos.y));
}

TEST(rules28_squadrons_do_not_overlap_each_other_or_fleets) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 3));  // id 2..4
    Vec2 p{kMapWidth / 2.0, kMapHeight / 2.0};
    for (int id = 2; id <= 4; ++id) CHECK(b.warpFleet(id, p));
    CHECK(b.warpFleet(0, p));
    for (int i = 0; i < 5; ++i) b.tick();
    const double rf = kFleetRadius, rs = kSquadRadius;
    for (const Fleet& x : b.fleets())
        for (const Fleet& y : b.fleets()) {
            if (x.id >= y.id || !x.alive || !y.alive) continue;
            double rx = x.index >= 2 ? rs : rf, ry = y.index >= 2 ? rs : rf;
            CHECK(dist(x.pos, y.pos) >= rx + ry - 1e-6);
        }
}

TEST(rules28_launch_positions_do_not_overlap) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 19));
    const double rf = kFleetRadius, rs = kSquadRadius;
    for (const Fleet& x : b.fleets())
        for (const Fleet& y : b.fleets()) {
            if (x.id >= y.id || x.team != 0) continue;
            if (y.team != 0) continue;
            double rx = x.index >= 2 ? rs : rf, ry = y.index >= 2 ? rs : rf;
            CHECK(dist(x.pos, y.pos) >= rx + ry - 1e-6);
        }
    for (const Fleet& f : b.fleets())
        if (f.index >= 2) CHECK(dist(f.pos, F(b, 0).pos) <= kFleetCircleRadius + 1e-6);
}

TEST(rules28_merge_still_works_by_circle_radius) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - kFleetCircleRadius + 5.0}));
    CHECK(b.orderGather(2));
    for (int i = 0; i < 10 && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
}
