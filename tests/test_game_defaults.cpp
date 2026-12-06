// ゲームが出荷時に使う既定値（開発版の画面で調整して決めた値）。エンジンの基準値（WeaponTuning{}）とは別。
#include "core/settings.h"
#include "test_main.h"

using namespace tdos;

TEST(game_default_settings_use_game_tuning) {
    const Settings s = defaultSettings();
    CHECK_EQ(formatTuneLines(s.tune, s.missileInterval), formatTuneLines(gameDefaultTuning(), 150));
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
