// 段階 129: TORPID の射程の既定は直径 2.5 マス（半径 250）。版 12 までが保存した値は読まない。
#include "core/settings.h"
#include "core/tuning.h"
#include "test_main.h"

using namespace tdos;

TEST(rev60_torpid_range_default_is_two_and_a_half_cells) {
    CHECK_EQ(gameDefaultTuning().missileRange, 250);
    CHECK_EQ(defaultSettings().tune.missileRange, 250);
    CHECK_EQ(gameDefaultTuning().missileRange * 2, static_cast<int>(2.5 * kGridStep));  // 直径 = 2.5 マス
}

TEST(rev60_missile_range_saved_by_format_12_is_ignored_but_format_13_is_read) {
    CHECK_EQ(parseSettings("format=12\ntune.missileRange=300\n").tune.missileRange, 250);
    CHECK_EQ(parseSettings("format=13\ntune.missileRange=300\n").tune.missileRange, 300);
    CHECK_EQ(parseSettings("format=13\ntune.missileRange=250\n").tune.missileRange, 250);
}
