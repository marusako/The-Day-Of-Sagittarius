// 段階 100: TORPID の弾数の設定（旧 missilesPerFullFleet）は廃止。古い行は無視する（段階 134 で、弾数は発動回数 torpidCount として復活）。仕様は docs/plans/55-revision44.md。
#include <string>

#include "core/save.h"
#include "core/settings.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev44_ammo_settings_are_gone_and_old_lines_are_ignored) {
    CHECK(serializeSettings(defaultSettings()).find("missilesPerFullFleet") == std::string::npos);
    const Settings r = parseSettings("format=7\ntune.missilesPerFullFleet=30\ntune.laserRange=1000\n");
    CHECK_EQ(r.tune.laserRange, 1000);
}

