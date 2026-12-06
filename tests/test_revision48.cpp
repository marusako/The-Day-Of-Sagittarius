// 段階 106: 距離の縮尺（原作のマス）に合わせた、速度 0〜6 とマップの大きさ。仕様は docs/plans/59-revision48.md。
#include <cmath>
#include <string>

#include "core/save.h"
#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev48_map_sizes_in_cells) {
    CHECK(near(mapWidthFor(1) / kGridStep, 18.0));
    CHECK(near(mapHeightFor(1) / kGridStep, 36.0));
    CHECK(near(mapWidthFor(3) / kGridStep, 28.0));
    CHECK(near(mapHeightFor(3) / kGridStep, 50.0));
    CHECK(near(mapWidthFor(5) / kGridStep, 42.0));
    CHECK(near(mapHeightFor(5) / kGridStep, 64.0));
}

TEST(rev48_speed_levels_0_to_6_and_top_speed_is_about_0_22_cells_per_second) {
    CHECK_EQ(kMaxSpeed, 6);
    CHECK_EQ(clampSpeed(9), 6);
    CHECK(near(fleetSpeed(0, 30), 0.0));
    CHECK(std::fabs(fleetSpeed(6, 30) / kGridStep - 0.22) < 0.005);
    Battle b(fastConfig());
    CHECK_EQ(F(b, 0).speedLevel, 6);  // 開戦時は最高速
    CHECK(b.setSpeed(0, 6));
    CHECK(b.setSpeed(0, 9));
    CHECK_EQ(F(b, 0).speedLevel, 6);
}

TEST(rev48_flagship_sight_is_widest_at_speed_0_and_narrowest_at_speed_6) {
    Battle b(fastConfig());
    CHECK(b.setSpeed(0, 0));
    const double slow = b.searchRadiusOf(0);
    CHECK(b.setSpeed(0, 6));
    const double fast = b.searchRadiusOf(0);
    CHECK(near(slow, b.tune().fleetSearchMax));
    CHECK(near(fast, b.tune().fleetSearchMin));
    CHECK(b.setSpeed(0, 3));
    CHECK(near(b.searchRadiusOf(0), (slow + fast) / 2.0));
}

TEST(rev48_game_defaults_follow_the_tuned_values) {
    const WeaponTuning t = gameDefaultTuning();
    CHECK_EQ(t.laserRange, 1000);
    CHECK_EQ(t.missileRange, 300);
    CHECK_EQ(t.fleetCircleRadius, 100);
    CHECK_EQ(t.fleetSearchMin, 200);
    CHECK_EQ(t.fleetSearchMax, 400);
    CHECK_EQ(t.squadSearchRadius, 100);
    CHECK_EQ(t.lockSquadMax, 2);
    CHECK_EQ(t.squadSpeed, 5);
}

TEST(rev48_speed_5_and_6_actions_and_default_keys) {
    CHECK_EQ(kActionCount, 18);
    const Settings s = defaultSettings();
    CHECK_EQ(s.keys[static_cast<int>(Action::Speed5)], 0x36);
    CHECK_EQ(s.keys[static_cast<int>(Action::Speed6)], 0x37);
    CHECK(std::string(actionLabel(Action::Speed6)) == "速度 6");
}

TEST(rev48_old_key_settings_are_shifted_past_the_new_speed_actions) {
    // 版 8 の key.9（分隊発進）は、版 9 では key.11
    const Settings r = parseSettings("format=8\nkey.9=0x58\nkey.9=88\n");
    CHECK_EQ(r.keys[static_cast<int>(Action::SquadronLaunch)], 88);
    CHECK_EQ(r.keys[static_cast<int>(Action::Speed5)], 0x36);
    const Settings n = parseSettings("format=9\nkey.9=88\n");
    CHECK_EQ(n.keys[static_cast<int>(Action::Speed5)], 88);
    CHECK(serializeSettings(defaultSettings()).rfind("format=9\n", 0) == 0);
}

TEST(rev48_save_14_and_older_saves_are_rejected) {
    SaveData d;
    d.battle = Battle(BattleConfig{}).snapshot();
    std::string text = serializeSave(d);
    CHECK(text.compare(0, 13, "TDOS-SAVE 14\n") == 0);
    SaveData back;
    CHECK(parseSave(text, back, nullptr));
    for (int v : {10, 11, 12, 13}) {
        std::string old = text;
        old.replace(0, 13, "TDOS-SAVE " + std::to_string(v) + "\n");
        std::string err;
        CHECK(!parseSave(old, back, &err));
        CHECK(err.find("旧形式") != std::string::npos);
    }
}
