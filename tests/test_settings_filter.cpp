// 段階 43: 時代フィルターをタイトル/戦闘で別々の組（FilterSet）にし、全体（master）を足した設定。
// 仕様は docs/plans/28-revision17.md の「1. フィルター」。
#include "core/settings.h"
#include "test_main.h"

#include <string>

using namespace tdos;

namespace {
bool has(const std::string& t, const std::string& line) { return t.find(line + "\n") != std::string::npos; }

const char* const kNames[] = {"blur", "shift", "block", "grain", "dirt", "scan", "vignette", "highlight"};

bool sameSet(const FilterSet& a, const FilterSet& b) {
    return a.enabled == b.enabled && a.master == b.master && a.blur == b.blur && a.shift == b.shift &&
           a.block == b.block && a.grain == b.grain && a.dirt == b.dirt && a.scan == b.scan &&
           a.vignette == b.vignette && a.highlight == b.highlight;
}

// 8 項目を base+0..7 にした組。
FilterSet distinctSet(bool enabled, int master, int base) {
    FilterSet f;
    f.enabled = enabled;
    f.master = master;
    f.blur = base;
    f.shift = base + 1;
    f.block = base + 2;
    f.grain = base + 3;
    f.dirt = base + 4;
    f.scan = base + 5;
    f.vignette = base + 6;
    f.highlight = base + 7;
    return f;
}
}  // namespace

TEST(filter_set_default_values) {
    FilterSet f;
    CHECK(f.enabled);
    CHECK_EQ(f.master, 100);
    CHECK(f.blur == 100 && f.shift == 100 && f.block == 100 && f.grain == 100 && f.dirt == 100 && f.scan == 100 &&
          f.vignette == 100 && f.highlight == 0);
    CHECK(sameSet(parseSettings("").titleFilter, defaultTitleFilter()));
    CHECK(sameSet(parseSettings("").battleFilter, defaultBattleFilter()));
}

TEST(filter_effective_strength_pure_function) {
    CHECK_EQ(effectiveFilterStrength(90, 100), 90);
    CHECK_EQ(effectiveFilterStrength(90, 50), 45);
    CHECK_EQ(effectiveFilterStrength(90, 0), 0);
    CHECK_EQ(effectiveFilterStrength(100, 100), 100);
    CHECK_EQ(effectiveFilterStrength(0, 100), 0);
    CHECK_EQ(effectiveFilterStrength(1, 50), 0);     // 整数（切り捨て）
    CHECK_EQ(effectiveFilterStrength(99, 99), 98);   // 9801 / 100
    CHECK_EQ(effectiveFilterStrength(150, 100), 100);  // 0..100 に丸め
    CHECK_EQ(effectiveFilterStrength(-5, 100), 0);
    CHECK_EQ(effectiveFilterStrength(50, 200), 100);
    CHECK_EQ(effectiveFilterStrength(50, -10), 0);
}

TEST(filter_serialize_default_lines_and_format_unchanged) {
    std::string t = serializeSettings(defaultSettings());
    CHECK(t.rfind("format=10\n", 0) == 0);
    for (const char* scr : {"title", "battle"}) {
        std::string p = std::string("filter.") + scr + ".";
        CHECK(has(t, p + "enabled=1"));
    }
    CHECK(has(t, "filter.title.master=70"));
    CHECK(has(t, "filter.battle.master=10"));
    CHECK(has(t, "filter.title.highlight=0"));
    for (const char* n : {"blur", "shift", "block", "grain", "dirt", "scan", "vignette"}) {
        CHECK(has(t, std::string("filter.title.") + n + "=100"));
    }
    for (const char* n : {"blur", "shift", "block", "grain", "dirt", "scan", "vignette"}) {
        CHECK(has(t, std::string("filter.battle.") + n + "=100"));
    }
}

TEST(filter_serialize_each_item_distinct_per_screen) {
    Settings s = defaultSettings();
    s.titleFilter = distinctSet(false, 55, 1);
    s.battleFilter = distinctSet(true, 66, 11);
    std::string t = serializeSettings(s);
    CHECK(has(t, "filter.title.enabled=0"));
    CHECK(has(t, "filter.title.master=55"));
    CHECK(has(t, "filter.battle.enabled=1"));
    CHECK(has(t, "filter.battle.master=66"));
    for (int i = 0; i < 7; ++i) {
        CHECK(has(t, std::string("filter.title.") + kNames[i] + "=" + std::to_string(1 + i)));
        CHECK(has(t, std::string("filter.battle.") + kNames[i] + "=" + std::to_string(11 + i)));
    }
    CHECK(has(t, "filter.title.highlight=8"));
}

TEST(filter_serialize_clamps_out_of_range) {
    Settings s = defaultSettings();
    s.titleFilter.master = 250;
    s.battleFilter.master = -3;
    s.titleFilter.blur = -5;
    s.titleFilter.shift = 101;
    s.battleFilter.block = 99999;
    s.battleFilter.grain = 0;
    s.battleFilter.dirt = 100;
    std::string t = serializeSettings(s);
    CHECK(has(t, "filter.title.master=100"));
    CHECK(has(t, "filter.battle.master=0"));
    CHECK(has(t, "filter.title.blur=0"));
    CHECK(has(t, "filter.title.shift=100"));
    CHECK(has(t, "filter.battle.block=100"));
    CHECK(has(t, "filter.battle.grain=0"));
    CHECK(has(t, "filter.battle.dirt=100"));
}

TEST(filter_roundtrip_default_and_modified) {
    Settings d = defaultSettings();
    Settings rd = parseSettings(serializeSettings(d));
    CHECK(sameSet(rd.titleFilter, d.titleFilter));
    CHECK(sameSet(rd.battleFilter, d.battleFilter));

    Settings s = defaultSettings();
    s.titleFilter = distinctSet(false, 0, 10);
    s.battleFilter = distinctSet(true, 33, 50);
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameSet(r.titleFilter, s.titleFilter));
    CHECK(sameSet(r.battleFilter, s.battleFilter));
    CHECK(!sameSet(r.titleFilter, r.battleFilter));
}

TEST(filter_parse_reads_new_lines) {
    Settings r = parseSettings(
        "format=5\nfilter.title.enabled=0\nfilter.title.master=40\nfilter.title.blur=10\nfilter.title.shift=20\n"
        "filter.title.block=30\nfilter.title.grain=40\nfilter.title.dirt=50\nfilter.title.scan=60\n"
        "filter.title.vignette=70\nfilter.title.highlight=80\n"
        "filter.battle.enabled=1\nfilter.battle.master=77\nfilter.battle.blur=1\nfilter.battle.scan=2\n");
    CHECK(!r.titleFilter.enabled);
    CHECK_EQ(r.titleFilter.master, 40);
    CHECK_EQ(r.titleFilter.blur, 10);
    CHECK_EQ(r.titleFilter.shift, 20);
    CHECK_EQ(r.titleFilter.block, 30);
    CHECK_EQ(r.titleFilter.grain, 40);
    CHECK_EQ(r.titleFilter.dirt, 50);
    CHECK_EQ(r.titleFilter.scan, 60);
    CHECK_EQ(r.titleFilter.vignette, 70);
    CHECK_EQ(r.titleFilter.highlight, 80);
    CHECK(r.battleFilter.enabled);
    CHECK_EQ(r.battleFilter.master, 77);
    CHECK_EQ(r.battleFilter.blur, 1);
    CHECK_EQ(r.battleFilter.scan, 2);
    CHECK_EQ(r.battleFilter.shift, 100);  // 書かれていない項目は既定
}

TEST(filter_parse_missing_lines_keep_defaults_per_item) {
    Settings r = parseSettings("format=5\nfilter.battle.grain=5\n");
    CHECK_EQ(r.battleFilter.grain, 5);
    CHECK(r.battleFilter.enabled);
    CHECK_EQ(r.battleFilter.master, 10);
    CHECK_EQ(r.battleFilter.blur, 100);
    CHECK_EQ(r.battleFilter.vignette, 100);
    CHECK(sameSet(r.titleFilter, defaultTitleFilter()));  // 戦闘の行はタイトルに影響しない
}

TEST(filter_parse_non_numeric_keeps_default_only_that_item) {
    Settings r = parseSettings(
        "format=5\nfilter.title.blur=abc\nfilter.title.shift=\nfilter.title.block=9x\nfilter.title.grain=15\n"
        "filter.title.dirt=1.5\nfilter.title.master=abc\nfilter.battle.master=\nfilter.battle.scan=2x\n"
        "filter.battle.dirt=33\n");
    CHECK_EQ(r.titleFilter.blur, 100);
    CHECK_EQ(r.titleFilter.shift, 100);
    CHECK_EQ(r.titleFilter.block, 100);
    CHECK_EQ(r.titleFilter.grain, 15);
    CHECK_EQ(r.titleFilter.dirt, 100);
    CHECK_EQ(r.titleFilter.master, 70);
    CHECK_EQ(r.battleFilter.master, 10);
    CHECK_EQ(r.battleFilter.scan, 100);
    CHECK_EQ(r.battleFilter.dirt, 33);
}

TEST(filter_parse_enabled_only_0_or_1) {
    const char* const bad[] = {"2", "-1", "yes", "", "true", "10", "0x"};
    for (const char* b : bad) {
        Settings r = parseSettings(std::string("filter.title.enabled=") + b + "\nfilter.battle.enabled=" + b + "\n");
        CHECK(r.titleFilter.enabled);
        CHECK(r.battleFilter.enabled);
    }
    Settings r = parseSettings("filter.title.enabled=0\nfilter.battle.enabled=1\n");
    CHECK(!r.titleFilter.enabled);
    CHECK(r.battleFilter.enabled);
}

TEST(filter_parse_clamps_range) {
    Settings r = parseSettings(
        "filter.title.master=500\nfilter.battle.master=-9\nfilter.title.blur=-3\nfilter.title.shift=101\n"
        "filter.battle.block=99999\nfilter.battle.grain=0\nfilter.battle.dirt=100\nfilter.battle.scan=-99999\n"
        "filter.battle.vignette=50\n");
    CHECK_EQ(r.titleFilter.master, 100);
    CHECK_EQ(r.battleFilter.master, 0);
    CHECK_EQ(r.titleFilter.blur, 0);
    CHECK_EQ(r.titleFilter.shift, 100);
    CHECK_EQ(r.battleFilter.block, 100);
    CHECK_EQ(r.battleFilter.grain, 0);
    CHECK_EQ(r.battleFilter.dirt, 100);
    CHECK_EQ(r.battleFilter.scan, 0);
    CHECK_EQ(r.battleFilter.vignette, 50);
    CHECK_EQ(r.battleFilter.highlight, 0);
}

// ---- 旧形式（段階 40: filter.title=0/1、filter.battle=0/1、filter.<項目>=N）の取り込み ----

TEST(filter_legacy_items_become_initial_values_of_both_screens) {
    Settings r = parseSettings(
        "format=5\nfilter.title=0\nfilter.battle=1\nfilter.blur=10\nfilter.shift=20\nfilter.block=30\n"
        "filter.grain=40\nfilter.dirt=50\nfilter.scan=60\nfilter.vignette=70\nfilter.highlight=80\n");
    FilterSet e = distinctSet(true, 100, 0);
    e.blur = 10;
    e.shift = 20;
    e.block = 30;
    e.grain = 40;
    e.dirt = 50;
    e.scan = 60;
    e.vignette = 70;
    e.highlight = 80;
    FilterSet t = e;
    t.enabled = false;  // filter.title=0
    t.master = 70;      // 旧形式に無い全体の強さは画面ごとの既定
    FilterSet b = e;
    b.enabled = true;   // filter.battle=1
    b.master = 10;
    CHECK(sameSet(r.titleFilter, t));
    CHECK(sameSet(r.battleFilter, b));
}

TEST(filter_legacy_onoff_goes_to_each_enabled) {
    Settings r = parseSettings("filter.title=1\nfilter.battle=0\n");
    CHECK(r.titleFilter.enabled);
    CHECK(!r.battleFilter.enabled);
    CHECK_EQ(r.titleFilter.master, 70);
    CHECK(sameSet(r.titleFilter, defaultTitleFilter()));
    FilterSet e = defaultBattleFilter();
    e.enabled = false;
    CHECK(sameSet(r.battleFilter, e));
}

TEST(filter_legacy_bad_values_keep_defaults_and_clamp) {
    Settings r = parseSettings("filter.title=7\nfilter.battle=yes\nfilter.blur=abc\nfilter.shift=300\n");
    CHECK(r.titleFilter.enabled);
    CHECK(r.battleFilter.enabled);
    CHECK_EQ(r.titleFilter.blur, 100);
    CHECK_EQ(r.battleFilter.blur, 100);
    CHECK_EQ(r.titleFilter.shift, 100);
    CHECK_EQ(r.battleFilter.shift, 100);
}

TEST(filter_new_lines_take_priority_over_legacy) {
    // 新形式の行がある項目・画面は新形式。無い方の画面は旧の値。
    Settings r = parseSettings(
        "filter.blur=10\nfilter.title=0\nfilter.battle=0\n"
        "filter.title.blur=20\nfilter.title.enabled=1\n");
    CHECK_EQ(r.titleFilter.blur, 20);
    CHECK(r.titleFilter.enabled);
    CHECK_EQ(r.battleFilter.blur, 10);
    CHECK(!r.battleFilter.enabled);
}

TEST(filter_title_and_title_enabled_are_distinct_keys) {
    // filter.title（旧 ON/OFF）と filter.title.enabled は別のキー。新形式だけで旧キーが現れない。
    Settings r = parseSettings("filter.title.enabled=0\nfilter.title.master=30\n");
    CHECK(!r.titleFilter.enabled);
    CHECK_EQ(r.titleFilter.master, 30);
    CHECK(r.battleFilter.enabled);
    std::string t = serializeSettings(defaultSettings());
    CHECK(!has(t, "filter.title=1"));
    CHECK(!has(t, "filter.battle=1"));
    CHECK(!has(t, "filter.blur=90"));
}

TEST(filter_does_not_disturb_other_settings) {
    Settings r = parseSettings(
        "format=8\nkey.0=90\nvolume.bgm=3\nfleetName=Alpha\nfilter.title.blur=abc\nfilter.title.enabled=7\n"
        "display.fullscreen=1\ncombat.missileInterval=50\n");
    CHECK_EQ(r.keys[0], 90);
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.fleetName, std::string("Alpha"));
    CHECK(r.fullscreen);
    CHECK_EQ(r.missileInterval, 50);

    Settings s = defaultSettings();
    s.titleFilter.highlight = 33;
    s.battleFilter.master = 12;
    s.seVolume = 2;
    s.fullscreen = true;
    CHECK(rebindKey(s, Action::PanUp, 100));
    Settings q = parseSettings(serializeSettings(s));
    CHECK_EQ(q.titleFilter.highlight, 33);
    CHECK_EQ(q.battleFilter.master, 12);
    CHECK_EQ(q.seVolume, 2);
    CHECK_EQ(q.keys[0], 100);
    CHECK(q.fullscreen);
}

TEST(filter_parse_crlf) {
    Settings r = parseSettings("format=5\r\nfilter.title.enabled=0\r\nfilter.battle.master=12\r\n");
    CHECK(!r.titleFilter.enabled);
    CHECK_EQ(r.battleFilter.master, 12);
}
