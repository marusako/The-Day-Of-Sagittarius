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
    CHECK(near(mapWidthFor(1) / kGridStep, 20.0));  // 段階 110: 4 の倍数
    CHECK(near(mapHeightFor(1) / kGridStep, 36.0));
    CHECK(near(mapWidthFor(3) / kGridStep, 28.0));
    CHECK(near(mapHeightFor(3) / kGridStep, 52.0));
    CHECK(near(mapWidthFor(5) / kGridStep, 44.0));
    CHECK(near(mapHeightFor(5) / kGridStep, 64.0));
}

TEST(rev48_speed_levels_0_to_4_and_top_speed_is_about_0_15_cells_per_second) {  // 段階 108: 艦隊は 0〜4
    CHECK_EQ(kMaxSpeed, 4);
    CHECK_EQ(clampSpeed(9), 4);
    CHECK(near(fleetSpeed(0, 30), 0.0));
    CHECK(std::fabs(fleetSpeed(4, 30) / kGridStep - 0.15) < 0.005);
    Battle b(movingConfig());
    CHECK_EQ(F(b, 0).speedLevel, 4);  // 開戦時は最高速
    CHECK(b.setSpeed(0, 4));
    CHECK(b.setSpeed(0, 9));
    CHECK_EQ(F(b, 0).speedLevel, 4);
}

TEST(rev48_flagship_sight_is_widest_at_speed_0_and_narrowest_at_top_speed_in_the_old_tune) {
    BattleConfig c = movingConfig();
    c.tune.fleetSearchMin = 300;  // 速度で視界が変わる設定（ゲームの既定は速度で変えない）
    c.tune.fleetSearchMax = 400;
    Battle b(c);
    CHECK(b.setSpeed(0, 0));
    const double slow = b.searchRadiusOf(0);
    CHECK(b.setSpeed(0, kMaxSpeed));
    const double fast = b.searchRadiusOf(0);
    CHECK(near(slow, b.tune().fleetSearchMax));
    CHECK(near(fast, b.tune().fleetSearchMin));
    CHECK(b.setSpeed(0, 2));
    CHECK(near(b.searchRadiusOf(0), (slow + fast) / 2.0));
}

TEST(rev48_game_defaults_follow_the_tuned_values) {
    const WeaponTuning t = gameDefaultTuning();
    CHECK_EQ(t.laserRange, 1000);
    CHECK_EQ(t.missileRange, 300);
    CHECK_EQ(t.fleetCircleRadius, 100);
    CHECK_EQ(t.fleetSearchMin, 200);
    CHECK_EQ(t.fleetSearchMax, 200);  // 段階 108: 速度で変えない（最小 = 最大）
    CHECK_EQ(t.squadSearchRadius, 150);  // 段階 109: 直径 1.5 マス
    CHECK_EQ(t.lockSquadMax, 2);
    CHECK_EQ(t.squadSpeed, 5);
}

TEST(rev48_speed_5_and_6_actions_were_removed_in_108) {
    CHECK_EQ(kActionCount, 16);
    const Settings s = defaultSettings();
    CHECK_EQ(s.keys[static_cast<int>(Action::Speed4)], 0x35);
    CHECK_EQ(s.keys[static_cast<int>(Action::SquadronLaunch)], 0x46);
}

TEST(rev48_old_key_settings_are_shifted_past_the_removed_speed_actions) {
    // 版 8 以前は今と同じ番号（速度 5・6 がなかった）。版 9 は 9・10 を捨てて、11 以降を 2 つ前へ詰める。
    const Settings r = parseSettings("format=8\nkey.9=88\n");
    CHECK_EQ(r.keys[static_cast<int>(Action::SquadronLaunch)], 88);
    const Settings n = parseSettings("format=9\nkey.9=88\nkey.10=89\nkey.11=90\n");
    CHECK_EQ(n.keys[static_cast<int>(Action::SquadronLaunch)], 90);
    CHECK(serializeSettings(defaultSettings()).rfind("format=10\n", 0) == 0);
}

TEST(rev48_save_14_and_older_saves_are_rejected) {
    SaveData d;
    d.battle = Battle(BattleConfig{}).snapshot();
    std::string text = serializeSave(d);
    CHECK(text.compare(0, 13, "TDOS-SAVE 17\n") == 0);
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
