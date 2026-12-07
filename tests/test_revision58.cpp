// 段階 127: 艦隊円の既定は直径 1.5 マス（半径 150）。前の版（11 まで）が保存した値は読まず、新しい既定にする。
#include "core/settings.h"
#include "core/tuning.h"
#include "test_main.h"

using namespace tdos;

TEST(rev58_fleet_circle_default_is_one_and_a_half_cells) {
    CHECK_EQ(gameDefaultTuning().fleetCircleRadius, 150);
    CHECK_EQ(defaultSettings().tune.fleetCircleRadius, 150);
    CHECK_EQ(gameDefaultTuning().fleetCircleRadius * 2, static_cast<int>(1.5 * kGridStep));  // 直径 = 1.5 マス
}

TEST(rev58_circle_value_saved_by_format_11_is_ignored_but_format_12_is_read) {
    CHECK_EQ(parseSettings("format=11\ntune.fleetCircleRadius=100\n").tune.fleetCircleRadius, 150);
    CHECK_EQ(parseSettings("format=12\ntune.fleetCircleRadius=100\n").tune.fleetCircleRadius, 100);
}
