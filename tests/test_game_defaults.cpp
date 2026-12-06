// ゲームが出荷時に使う既定値（開発版の画面で調整して決めた値）。エンジンの基準値（WeaponTuning{}）とは別。
#include "core/settings.h"
#include "test_main.h"

using namespace tdos;

TEST(game_default_tuning_values) {
    const WeaponTuning t = gameDefaultTuning();
    CHECK_EQ(t.laserMultiplier, 10);
    CHECK_EQ(t.laserRange, 1000);       // 直径 10 マス
    CHECK_EQ(t.missileRange, 300);      // 直径 3 マス
    CHECK_EQ(t.missileSpeed, 150);
    CHECK_EQ(t.fleetCircleRadius, 100);
    CHECK_EQ(t.fleetSearchMin, 200);
    CHECK_EQ(t.fleetSearchMax, 200);  // 段階 108: 速度で変えない（最小 = 最大）
    CHECK_EQ(t.squadSearchRadius, 150);  // 段階 109: 直径 1.5 マス
    CHECK_EQ(t.squadSpeed, 5);
    CHECK_EQ(t.lockSquadMax, 2);
}

TEST(game_default_settings_use_game_tuning) {
    const Settings s = defaultSettings();
    CHECK_EQ(formatTuneLines(s.tune, s.missileInterval), formatTuneLines(gameDefaultTuning(), 100));
}

TEST(game_default_filters) {
    const Settings s = defaultSettings();
    for (const FilterSet* f : {&s.titleFilter, &s.battleFilter}) {
        CHECK(f->enabled);
        for (int v : {f->blur, f->shift, f->block, f->grain, f->dirt, f->scan, f->vignette}) CHECK_EQ(v, 100);
        CHECK_EQ(f->highlight, 0);
    }
    CHECK_EQ(s.titleFilter.master, 70);
    CHECK_EQ(s.battleFilter.master, 10);
    CHECK_EQ(defaultTitleFilter().master, 70);
    CHECK_EQ(defaultBattleFilter().master, 10);
}
