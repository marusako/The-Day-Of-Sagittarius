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
    CHECK(near(kFleetCircleRadius, 100.0));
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
    WeaponTuning t;
    CHECK_EQ(t.laserMultiplier, 10);  // レーザー火力の整数倍。既定 ×10
    CHECK_EQ(t.missileDamageRatio, 20);  // ミサイル 1 発 = レーザー毎秒 × 2.0
    CHECK_EQ(missileHp(40, 30), 680);  // 340 × 2.0
    CHECK_EQ(beamDps(40, 30), 340);  // レーザーの毎秒（配分込み）40 × 10 × (200 − 30) / 200
    CHECK(beamDps(40, 30) < missileHp(40, 30));
    CHECK(near(kLaserRange, kMissileRange));  // どちらも 900
    CHECK(23 * missileHp(40, 30) >= 15000);  // 680 × 23 = 15640
    CHECK(22 * missileHp(40, 30) < 15000);   // 680 × 22 = 14960
}

TEST(rules28_merge_still_works_by_circle_radius) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - kFleetCircleRadius + 5.0}));
    CHECK(b.orderGather(2));
    for (int i = 0; i < 10 && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
}
