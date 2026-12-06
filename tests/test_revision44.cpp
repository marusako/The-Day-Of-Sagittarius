// 段階 100: TORPID は弾数なし（CT だけ）。仕様は docs/plans/55-revision44.md。
#include <string>

#include "core/save.h"
#include "core/settings.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev44_torpid_has_no_ammo_limit) {
    BattleConfig c;
    c.missileIntervalTicks = 60;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 5000.0}));
    CHECK(b.warpFleet(1, Vec2{100.0, 100.0}));
    int shots = 0;
    for (int round = 0; round < 40; ++round) {  // 以前の弾数（20 発）を超えて撃てる
        CHECK(b.splitSquadron(1, 1));
        const int sq = b.fleets().back().id;
        CHECK(b.warpFleet(sq, Vec2{2500.0, 4700.0}));
        if (b.fireMissile(0, sq)) ++shots;
        CHECK(!b.fireMissile(0, sq));  // CT の間は撃てない
        for (int t = 0; t < 60; ++t) b.tick();
    }
    CHECK_EQ(shots, 40);
}

TEST(rev44_ammo_settings_are_gone_and_old_lines_are_ignored) {
    CHECK(serializeSettings(defaultSettings()).find("missilesPerFullFleet") == std::string::npos);
    const Settings r = parseSettings("format=7\ntune.missilesPerFullFleet=30\ntune.laserRange=1000\n");
    CHECK_EQ(r.tune.laserRange, 1000);
}

