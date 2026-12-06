// 段階 91〜93: 分隊の HP とレーザー／狙う順／TORPID（推進妨害）。仕様は docs/plans/51-revision40.md。
#include <string>
#include <vector>

#include "core/save.h"
#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

BattleConfig cfg40(int interval = 0) {
    BattleConfig c;  // 初期の配分（34・33・33）と倍率 10
    c.missileIntervalTicks = interval;
    return c;
}

// 味方旗艦 0 の前に敵旗艦 1（距離 d）。
Battle facing40(double d, int interval = 0) {
    Battle b(cfg40(interval));
    CHECK(b.warpFleet(0, Vec2{2500.0, 5000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 5000.0 - d}));
    CHECK(b.splitSquadron(0, 1));  // 目の分隊（id 2）
    CHECK(b.warpFleet(2, Vec2{2600.0, 5000.0 - d + 100.0}));
    return b;
}

int enemySquad40(Battle& b, Vec2 p) {
    CHECK(b.splitSquadron(1, 1));
    const int id = b.fleets().back().id;
    CHECK(b.warpFleet(id, p));
    return id;
}

}  // namespace

TEST(rev40_squad_has_hp_and_dies_to_about_one_second_of_laser) {
    Battle b = facing40(850.0);
    const int sq = enemySquad40(b, Vec2{2500.0, 4750.0});
    CHECK_EQ(F(b, sq).ships, kSquadHp);
    CHECK_EQ(kSquadHp, 280);
    CHECK(b.fireCannon(0, sq));
    for (int i = 0; i < 20; ++i) b.tick();
    CHECK(F(b, sq).alive);
    for (int i = 0; i < 13; ++i) b.tick();
    CHECK(!F(b, sq).alive);
}

TEST(rev40_laser_prefers_lock_then_flagship_then_squad) {
    Battle b = facing40(800.0);
    const int sq = enemySquad40(b, Vec2{2500.0, 4850.0});
    CHECK(orderCannon(b, 0, {}));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK(orderCannon(b, 0, {sq}));
    CHECK_EQ(F(b, 0).beamTarget, sq);
    CHECK(b.warpFleet(1, Vec2{100.0, 100.0}));  // 旗艦がいなければ分隊
    b.stopCannon(0);
    CHECK(orderCannon(b, 0, {}));
    CHECK_EQ(F(b, 0).beamTarget, sq);
}

TEST(rev40_torpid_hits_flagships_only_with_unlimited_ammo) {
    Battle b = facing40(600.0, 30);
    const int sq = enemySquad40(b, Vec2{2500.0, 4850.0});
    CHECK(!b.fireTorpid(0, sq));
    for (int shot = 0; shot < 40; ++shot) {  // 弾数の上限はない
        CHECK(b.fireTorpid(0, 1));
        CHECK(!b.fireTorpid(0, 1));  // CT の間は撃てない
        for (int i = 0; i < 30; ++i) b.tick();
    }
}

TEST(rev40_torpid_slows_for_five_seconds_without_damage) {
    Battle b = facing40(600.0);
    CHECK(b.setSpeed(1, 4));
    const int ships = F(b, 1).ships;
    CHECK(b.fireTorpid(0, 1));
    while (!b.torpids().empty() && b.torpids().back().alive) b.tick();
    CHECK_EQ(F(b, 1).ships, ships);
    CHECK_EQ(F(b, 1).speedLevel, 4);  // 選んでいる速度は変えない
    CHECK_EQ(F(b, 1).slowTicks, kTorpidSlowTicks);
    CHECK_EQ(kTorpidSlowTicks, 5 * kTicksPerSec);
    CHECK(b.setDestination(1, Vec2{100.0, F(b, 1).pos.y}));
    const double slowStep = fleetSpeed(1, b.speedStat(1)) / kTicksPerSec;
    Vec2 before = F(b, 1).pos;
    for (int i = 0; i < kTorpidSlowTicks; ++i) {
        b.tick();
        CHECK(near(dist(before, F(b, 1).pos), slowStep, 1e-6));
        before = F(b, 1).pos;
    }
    b.tick();
    CHECK(near(dist(before, F(b, 1).pos), 4.0 * slowStep, 1e-6));
}

TEST(rev40_save_12_keeps_slow_and_torpids) {
    Battle b = facing40(600.0);
    CHECK(b.fireTorpid(0, 1));
    SaveData d;
    d.battle = b.snapshot();
    d.battle.fleets[1].slowTicks = 77;
    const std::string text = serializeSave(d);
    CHECK(text.compare(0, 13, "TDOS-SAVE 12\n") == 0);
    SaveData out;
    CHECK(parseSave(text, out, nullptr));
    CHECK_EQ(out.battle.fleets[1].slowTicks, 77);
    CHECK_EQ(out.battle.torpids.size(), 1u);
    CHECK(!parseSave("TDOS-SAVE 11" + text.substr(12), out, nullptr));
}

TEST(rev40_torpid_defaults) {
    CHECK_EQ(gameDefaultTuning().torpidRange, 900);
    const std::string text = serializeSettings(defaultSettings());
    CHECK(text.find("tune.torpidRange=900") != std::string::npos);
    CHECK_EQ(parseSettings("format=6\ntune.missileRange=400\n").tune.torpidRange, 900);
}
