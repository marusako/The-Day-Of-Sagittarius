// 段階 35: レーザーの慣性（Shell::vel）と SAVE 6。仕様は docs/plans/22-revision11.md の「core」。
#include <cmath>
#include <limits>
#include <string>

#include "core/save.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 味方 id 0（速度 50・攻撃 50）を敵 id 1 の 250 下へ置く。敵は止まっている。tick は回さない。
Battle duel() {
    Battle b(makeConfig(1, StatusAllocation{50, 0, 50}, StatusAllocation{0, 100, 0}));
    CHECK(b.warpFleet(0, Vec2{F(b, 1).pos.x, F(b, 1).pos.y + 250.0}));
    return b;
}

double shipSpeed(const Battle& b, int id, int speedStat) { return fleetSpeed(F(b, id).speedLevel, speedStat); }

SaveData saveOf(const BattleSnapshot& s) {
    SaveData d;
    d.battle = s;
    return d;
}
}  // namespace

TEST(inertia_constants) {
    CHECK_EQ(kCannonIntervalTicks, 8);
    CHECK(kCannonIntervalTicks < kDefaultMissileIntervalTicks);
    CHECK(near(kShellRange, 900.0));
    CHECK(near(kMissileRange, 600.0));
    CHECK(near(kMissileMaxTravel, 610.0));
}

TEST(inertia_stationary_shooter_has_zero_vel_and_flies_straight) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    const Shell& s = b.shells()[0];
    CHECK(near(s.vel.x, 0.0) && near(s.vel.y, 0.0));
    Vec2 p0 = s.pos;
    b.tick();
    CHECK_EQ(b.shells().size(), 1u);
    CHECK(near(b.shells()[0].pos.x, p0.x, 1e-9));
    CHECK(near(b.shells()[0].pos.y, p0.y - kShellSpeed / kTicksPerSec, 1e-9));
}

TEST(inertia_moving_shooter_vel_is_unit_dest_direction_times_fleet_speed) {
    Battle b = duel();
    Vec2 p = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{p.x + 300.0, p.y + 400.0}));  // 方向 (0.6, 0.8)
    CHECK(F(b, 0).hasDest);
    CHECK(b.fireCannon(0, 1));
    double v = shipSpeed(b, 0, 50);
    CHECK(v > 0.0);
    const Shell& s = b.shells()[0];
    CHECK(near(s.vel.x, 0.6 * v, 1e-9));
    CHECK(near(s.vel.y, 0.8 * v, 1e-9));
}

TEST(inertia_dir_is_aimed_at_the_target_without_lead) {
    Battle b = duel();
    Vec2 p = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{p.x + 1000.0, p.y}));
    CHECK(b.fireCannon(0, 1));
    const Shell& s = b.shells()[0];
    CHECK(near(s.dir.x, 0.0, 1e-9));
    CHECK(near(s.dir.y, -1.0, 1e-9));  // 目標は真上
}

TEST(inertia_shell_drifts_along_shooter_motion_and_travelled_is_unchanged) {
    Battle b = duel();
    Vec2 p = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{p.x + 1000.0, p.y}));  // 真東へ
    CHECK(b.fireCannon(0, 1));
    double v = shipSpeed(b, 0, 50);
    Vec2 p0 = b.shells()[0].pos;
    const double step = kShellSpeed / kTicksPerSec;
    b.tick();
    CHECK_EQ(b.shells().size(), 1u);
    CHECK(near(b.shells()[0].pos.x, p0.x + v / kTicksPerSec, 1e-9));
    CHECK(near(b.shells()[0].pos.y, p0.y - step, 1e-9));
    CHECK(near(b.shells()[0].travelled, step, 1e-9));
    b.tick();
    CHECK(near(b.shells()[0].pos.x, p0.x + 2 * v / kTicksPerSec, 1e-9));
    CHECK(near(b.shells()[0].pos.y, p0.y - 2 * step, 1e-9));
    CHECK(near(b.shells()[0].travelled, 2 * step, 1e-9));
}

TEST(inertia_vel_is_fixed_at_fire_time_even_if_shooter_stops) {
    Battle b = duel();
    Vec2 p = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{p.x + 1000.0, p.y}));
    CHECK(b.fireCannon(0, 1));
    Vec2 vel = b.shells()[0].vel;
    CHECK(b.warpFleet(0, p));  // 停止（hasDest も消える）
    b.tick();
    CHECK(near(b.shells()[0].vel.x, vel.x) && near(b.shells()[0].vel.y, vel.y));
}

TEST(inertia_range_stays_900_regardless_of_vel) {
    Battle b = duel();
    Vec2 p = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{p.x + 1500.0, p.y}));
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{4300.0, 1000.0}));  // 撃ったあとに目標が逃げる（弾は当たらない）
    const double step = kShellSpeed / kTicksPerSec;
    int last = static_cast<int>(kShellRange / step);  // 67: ここまでは 900 未満
    for (int i = 0; i < last; ++i) b.tick();
    CHECK_EQ(b.shells().size(), 1u);
    CHECK(b.shells()[0].travelled < kShellRange);
    b.tick();
    CHECK(b.shells().empty());  // 68 tick 目で 900 を超えて消える（慣性で延びない）
    CHECK_EQ(F(b, 1).ships, 15000);
}

TEST(inertia_stationary_shell_still_hits_target_in_path) {
    Battle b = duel();
    int ships = F(b, 1).ships;
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < 40 && !b.shells().empty(); ++i) b.tick();
    CHECK(b.shells().empty());
    CHECK(F(b, 1).ships < ships);
}

TEST(inertia_vel_follows_current_dest_direction_at_fire_time) {
    Battle b = duel();
    CHECK(b.setDestination(0, Vec2{F(b, 0).pos.x, F(b, 0).pos.y + 400.0}));  // 真下（敵から遠ざかる向き）
    CHECK(b.fireCannon(0, 1));
    double v = shipSpeed(b, 0, 50);
    CHECK(near(b.shells()[0].vel.x, 0.0, 1e-9));
    CHECK(near(b.shells()[0].vel.y, v, 1e-9));
}

// ---- SAVE 6 ----

TEST(save6_first_line_and_shell_vel_roundtrip) {
    Battle b = duel();
    Vec2 p = F(b, 0).pos;
    CHECK(b.setDestination(0, Vec2{p.x + 300.0, p.y + 400.0}));
    CHECK(b.fireCannon(0, 1));
    b.tick();
    BattleSnapshot s = b.snapshot();
    CHECK_EQ(s.shells.size(), 1u);
    CHECK(s.shells[0].vel.x != 0.0 || s.shells[0].vel.y != 0.0);
    s.shells[0].vel = Vec2{0.1 * 3.0, -1.0 / 3.0 * 67.0};  // 丸めで崩れやすい値
    std::string t = serializeSave(saveOf(s));
    CHECK(t.rfind("TDOS-SAVE 6\n", 0) == 0);
    SaveData d;
    std::string err;
    CHECK(parseSave(t, d, &err));
    CHECK_EQ(d.battle.shells.size(), 1u);
    CHECK(d.battle.shells[0].vel.x == s.shells[0].vel.x);
    CHECK(d.battle.shells[0].vel.y == s.shells[0].vel.y);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(d.battle, r));
    CHECK(r.shells()[0].vel.x == s.shells[0].vel.x);
    CHECK(r.shells()[0].vel.y == s.shells[0].vel.y);
}

TEST(save6_restored_battle_continues_identically) {
    Battle a = duel();
    Vec2 p = F(a, 0).pos;
    CHECK(a.setDestination(0, Vec2{p.x + 1000.0, p.y}));
    CHECK(a.fireCannon(0, 1));
    for (int i = 0; i < 3; ++i) a.tick();
    SaveData d;
    std::string err;
    CHECK(parseSave(serializeSave(saveOf(a.snapshot())), d, &err));
    Battle c(BattleConfig{});
    CHECK(Battle::fromSnapshot(d.battle, c));
    for (int i = 0; i < 20; ++i) {
        a.tick();
        c.tick();
    }
    CHECK_EQ(a.shells().size(), c.shells().size());
    if (!a.shells().empty() && !c.shells().empty()) {
        CHECK(a.shells()[0].pos.x == c.shells()[0].pos.x);
        CHECK(a.shells()[0].pos.y == c.shells()[0].pos.y);
    }
}

TEST(save6_version5_and_older_are_rejected) {
    Battle b(BattleConfig{});
    std::string t = serializeSave(saveOf(b.snapshot()));
    size_t nl = t.find('\n');
    CHECK(nl != std::string::npos);
    for (const char* v : {"TDOS-SAVE 5", "TDOS-SAVE 4", "TDOS-SAVE 3"}) {
        SaveData p;
        std::string err;
        CHECK(!parseSave(std::string(v) + t.substr(nl), p, &err));
        CHECK(err.find("旧形式のセーブデータです") != std::string::npos);
    }
}

TEST(save6_snapshot_with_non_finite_shell_vel_is_rejected) {
    const double bad[] = {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
                          -std::numeric_limits<double>::infinity()};
    for (double v : bad) {
        for (int axis = 0; axis < 2; ++axis) {
            Battle b = duel();
            CHECK(b.fireCannon(0, 1));
            BattleSnapshot s = b.snapshot();
            CHECK_EQ(s.shells.size(), 1u);
            (axis == 0 ? s.shells[0].vel.x : s.shells[0].vel.y) = v;
            Battle r(BattleConfig{});
            CHECK(!Battle::fromSnapshot(s, r));
        }
    }
    // 有限値なら受け付ける
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    BattleSnapshot s = b.snapshot();
    s.shells[0].vel = Vec2{12.5, -3.0};
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
}
