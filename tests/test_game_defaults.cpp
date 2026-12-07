// ゲームが出荷時に使う既定値（開発版の画面で調整して決めた値）。エンジンの基準値（WeaponTuning{}）とは別。
#include "core/settings.h"
#include "test_main.h"

using namespace tdos;

TEST(game_default_tuning_values) {
    const WeaponTuning t = gameDefaultTuning();
    CHECK_EQ(t.laserMultiplier, 15);  // 段階 142: 旧式と同じ均等どうしの毎秒火力 283 を保つため 15
    CHECK_EQ(t.laserRange, 1000);       // 直径 10 マス
    CHECK_EQ(t.missileRange, 250);      // 直径 2.5 マス
    CHECK_EQ(t.missileSpeed, 150);
    CHECK_EQ(t.fleetCircleRadius, 150);
    CHECK_EQ(t.fleetSearchRadius, 200);
    CHECK_EQ(t.squadSearchRadius, 150);  // 段階 109: 直径 1.5 マス
    CHECK_EQ(t.squadSpeed, 4);
    CHECK_EQ(t.lockSquadMax, 2);
}

TEST(game_default_settings_use_game_tuning) {
    const Settings s = defaultSettings();
    CHECK_EQ(formatTuneLines(s.tune), formatTuneLines(gameDefaultTuning()));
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
