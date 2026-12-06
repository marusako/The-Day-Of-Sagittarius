// 段階 43（修正 17）: 視界を艦隊用と分隊用に分ける。仕様は docs/plans/28-revision17.md の「2. 武装」の視界。
// 艦隊（旗艦 id 0/1）は速度レベル 0..4 で fleetSearchMax（0）から fleetSearchMin（4）へ直線補間、
// 分隊（id >= 2）は速度に関係なく squadSearchRadius 固定。
#include <cmath>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
BattleConfig cfgWith(const WeaponTuning& t) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.tune = t;
    return c;
}

double expectedFleetRadius(const WeaponTuning& t, int level) {
    return t.fleetSearchMin + (t.fleetSearchMax - t.fleetSearchMin) * (kMaxSpeed - level) / static_cast<double>(kMaxSpeed);
}

// 味方旗艦 0 を (2500, 3000)、敵旗艦 1 を d 南に置いて、見えるかを返す。
bool fleetSees(const WeaponTuning& t, int level, double d) {
    Battle b(cfgWith(t));
    CHECK(b.setSpeed(0, level));
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 + d}));
    return b.isVisible(0, 1);
}

// 味方分隊 2 だけが敵旗艦 1 を見られる配置（味方旗艦 0 は遠く）。分隊と敵の距離 d。
bool squadSees(const WeaponTuning& t, double d) {
    Battle b(cfgWith(t));
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 9000.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 3000.0 + d}));
    return b.isVisible(0, 1);  // 分隊の速度には触れない（分隊の速度は固定で、setSpeed は false）
}
}  // namespace

TEST(rev17_fleet_radius_default_matches_old_formula) {
    WeaponTuning t = defaultWeaponTuning();
    for (int level = 0; level <= kMaxSpeed; ++level) {
        double r = searchRadiusFor(level);  // 速度 6 で 300、速度 0 で 400
        CHECK(std::fabs(r - expectedFleetRadius(t, level)) < 1e-9);
        CHECK(fleetSees(t, level, r - 5.0));
        CHECK(!fleetSees(t, level, r + 5.0));
    }
}

TEST(rev17_fleet_radius_interpolates_min_max_by_speed) {
    WeaponTuning t = defaultWeaponTuning();
    t.fleetSearchMin = 200;
    t.fleetSearchMax = 600;  // 速度 0..6 → 600 から 200 まで等間隔
    for (int level = 0; level <= kMaxSpeed; ++level) {
        double r = expectedFleetRadius(t, level);
        CHECK(fleetSees(t, level, r - 5.0));
        CHECK(!fleetSees(t, level, r + 5.0));
    }
}

TEST(rev17_fleet_radius_min_equals_max_is_constant) {
    WeaponTuning t = defaultWeaponTuning();
    t.fleetSearchMin = 500;
    t.fleetSearchMax = 500;
    for (int level = 0; level <= kMaxSpeed; ++level) {
        CHECK(fleetSees(t, level, 495.0));
        CHECK(!fleetSees(t, level, 505.0));
    }
}

TEST(rev17_squad_radius_fixed_regardless_of_speed) {
    WeaponTuning t = defaultWeaponTuning();
    t.squadSearchRadius = 500;
    t.fleetSearchMin = 200;
    t.fleetSearchMax = 700;
    CHECK(squadSees(t, 495.0));
    CHECK(!squadSees(t, 505.0));
}

TEST(rev17_squad_radius_default_300_even_at_speed_0) {
    WeaponTuning t = defaultWeaponTuning();
    CHECK(squadSees(t, 295.0));
    CHECK(!squadSees(t, 305.0));  // 停止中（速度 0）でも艦隊の速度 0 の 400 にはならない
}

TEST(rev17_squad_radius_independent_of_fleet_range) {
    WeaponTuning t = defaultWeaponTuning();
    t.squadSearchRadius = 150;
    t.fleetSearchMin = 900;
    t.fleetSearchMax = 900;
    CHECK(squadSees(t, 145.0));
    CHECK(!squadSees(t, 155.0));
    CHECK(fleetSees(t, 4, 895.0));
    CHECK(!fleetSees(t, 4, 905.0));
}

TEST(rev17_searchRadiusOf_matches_tune_and_speed) {
    WeaponTuning t = defaultWeaponTuning();
    t.fleetSearchMin = 200;
    t.fleetSearchMax = 600;
    t.squadSearchRadius = 450;
    Battle b(cfgWith(t));
    CHECK(b.splitSquadron(0, 1));  // id 2
    for (int level = 0; level <= kMaxSpeed; ++level) {
        CHECK(b.setSpeed(0, level));
        CHECK(!b.setSpeed(2, level));  // 分隊の速度は変えられない
        CHECK(std::fabs(b.searchRadiusOf(0) - expectedFleetRadius(t, level)) < 1e-9);
        CHECK(std::fabs(b.searchRadiusOf(2) - 450.0) < 1e-9);
    }
    CHECK(std::fabs(b.searchRadiusOf(1) - expectedFleetRadius(t, F(b, 1).speedLevel)) < 1e-9);
}

TEST(rev17_searchRadiusOf_default_and_invalid_ids) {
    Battle b(cfgWith(defaultWeaponTuning()));
    for (int level = 0; level <= kMaxSpeed; ++level) {
        CHECK(b.setSpeed(0, level));
        CHECK(std::fabs(b.searchRadiusOf(0) - searchRadiusFor(level)) < 1e-9);
    }
    CHECK(std::fabs(b.searchRadiusOf(99)) < 1e-9);
    CHECK(std::fabs(b.searchRadiusOf(-1)) < 1e-9);
}
