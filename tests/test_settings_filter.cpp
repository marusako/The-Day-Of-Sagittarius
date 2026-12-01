#include "core/settings.h"
#include "test_main.h"

#include <string>

using namespace tdos;

namespace {
bool has(const std::string& t, const std::string& line) { return t.find(line + "\n") != std::string::npos; }

bool sameFilter(const FilterSettings& a, const FilterSettings& b) {
    return a.title == b.title && a.battle == b.battle && a.blur == b.blur && a.shift == b.shift &&
           a.block == b.block && a.grain == b.grain && a.dirt == b.dirt && a.scan == b.scan &&
           a.vignette == b.vignette && a.highlight == b.highlight;
}

bool allValues(const FilterSettings& f, int v) {
    return f.blur == v && f.shift == v && f.block == v && f.grain == v && f.dirt == v && f.scan == v &&
           f.vignette == v && f.highlight == v;
}
}  // namespace

TEST(filter_default_values) {
    FilterSettings f = defaultFilterSettings();
    CHECK(f.title);
    CHECK(f.battle);
    CHECK(allValues(f, 90));
    CHECK(sameFilter(defaultSettings().filter, f));
    CHECK(sameFilter(parseSettings("").filter, f));
}

TEST(filter_serialize_default_lines_and_format_unchanged) {
    std::string t = serializeSettings(defaultSettings());
    CHECK(t.rfind("format=5\n", 0) == 0);
    CHECK(has(t, "filter.title=1"));
    CHECK(has(t, "filter.battle=1"));
    const char* const names[] = {"blur", "shift", "block", "grain", "dirt", "scan", "vignette", "highlight"};
    for (const char* n : names) CHECK(has(t, std::string("filter.") + n + "=90"));
}

TEST(filter_serialize_each_item_distinct) {
    Settings s = defaultSettings();
    s.filter.title = false;
    s.filter.battle = false;
    s.filter.blur = 1;
    s.filter.shift = 2;
    s.filter.block = 3;
    s.filter.grain = 4;
    s.filter.dirt = 5;
    s.filter.scan = 6;
    s.filter.vignette = 7;
    s.filter.highlight = 8;
    std::string t = serializeSettings(s);
    CHECK(has(t, "filter.title=0"));
    CHECK(has(t, "filter.battle=0"));
    CHECK(has(t, "filter.blur=1"));
    CHECK(has(t, "filter.shift=2"));
    CHECK(has(t, "filter.block=3"));
    CHECK(has(t, "filter.grain=4"));
    CHECK(has(t, "filter.dirt=5"));
    CHECK(has(t, "filter.scan=6"));
    CHECK(has(t, "filter.vignette=7"));
    CHECK(has(t, "filter.highlight=8"));
}

TEST(filter_serialize_clamps_out_of_range) {
    Settings s = defaultSettings();
    s.filter.blur = -5;
    s.filter.shift = 101;
    s.filter.block = 99999;
    s.filter.grain = 0;
    s.filter.dirt = 100;
    std::string t = serializeSettings(s);
    CHECK(has(t, "filter.blur=0"));
    CHECK(has(t, "filter.shift=100"));
    CHECK(has(t, "filter.block=100"));
    CHECK(has(t, "filter.grain=0"));
    CHECK(has(t, "filter.dirt=100"));
}

TEST(filter_roundtrip_default_and_modified) {
    Settings d = defaultSettings();
    CHECK(sameFilter(parseSettings(serializeSettings(d)).filter, d.filter));

    Settings s = defaultSettings();
    s.filter.title = false;
    s.filter.battle = true;
    s.filter.blur = 0;
    s.filter.shift = 100;
    s.filter.block = 12;
    s.filter.grain = 34;
    s.filter.dirt = 56;
    s.filter.scan = 78;
    s.filter.vignette = 1;
    s.filter.highlight = 99;
    CHECK(sameFilter(parseSettings(serializeSettings(s)).filter, s.filter));

    s.filter.title = true;
    s.filter.battle = false;
    CHECK(sameFilter(parseSettings(serializeSettings(s)).filter, s.filter));
}

TEST(filter_parse_reads_lines) {
    Settings r = parseSettings(
        "format=5\nfilter.title=0\nfilter.battle=0\nfilter.blur=10\nfilter.shift=20\nfilter.block=30\n"
        "filter.grain=40\nfilter.dirt=50\nfilter.scan=60\nfilter.vignette=70\nfilter.highlight=80\n");
    CHECK(!r.filter.title);
    CHECK(!r.filter.battle);
    CHECK_EQ(r.filter.blur, 10);
    CHECK_EQ(r.filter.shift, 20);
    CHECK_EQ(r.filter.block, 30);
    CHECK_EQ(r.filter.grain, 40);
    CHECK_EQ(r.filter.dirt, 50);
    CHECK_EQ(r.filter.scan, 60);
    CHECK_EQ(r.filter.vignette, 70);
    CHECK_EQ(r.filter.highlight, 80);
}

TEST(filter_parse_missing_lines_keep_defaults_per_item) {
    Settings r = parseSettings("format=5\nfilter.grain=5\n");
    CHECK_EQ(r.filter.grain, 5);
    CHECK(r.filter.title);
    CHECK(r.filter.battle);
    CHECK_EQ(r.filter.blur, 90);
    CHECK_EQ(r.filter.shift, 90);
    CHECK_EQ(r.filter.block, 90);
    CHECK_EQ(r.filter.dirt, 90);
    CHECK_EQ(r.filter.scan, 90);
    CHECK_EQ(r.filter.vignette, 90);
    CHECK_EQ(r.filter.highlight, 90);
}

TEST(filter_parse_non_numeric_keeps_default_only_that_item) {
    Settings r = parseSettings(
        "format=5\nfilter.blur=abc\nfilter.shift=\nfilter.block=9x\nfilter.grain=15\nfilter.dirt=1.5\n");
    CHECK_EQ(r.filter.blur, 90);
    CHECK_EQ(r.filter.shift, 90);
    CHECK_EQ(r.filter.block, 90);
    CHECK_EQ(r.filter.grain, 15);
    CHECK_EQ(r.filter.dirt, 90);
}

TEST(filter_parse_title_battle_only_0_or_1) {
    const char* const bad[] = {"2", "-1", "yes", "", "true", "10", "0x"};
    for (const char* b : bad) {
        Settings r = parseSettings(std::string("filter.title=") + b + "\nfilter.battle=" + b + "\n");
        CHECK(r.filter.title);
        CHECK(r.filter.battle);
    }
    Settings r = parseSettings("filter.title=0\nfilter.battle=1\n");
    CHECK(!r.filter.title);
    CHECK(r.filter.battle);
}

TEST(filter_parse_clamps_range) {
    Settings r = parseSettings(
        "filter.blur=-3\nfilter.shift=101\nfilter.block=99999\nfilter.grain=0\nfilter.dirt=100\n"
        "filter.scan=-99999\nfilter.vignette=50\n");
    CHECK_EQ(r.filter.blur, 0);
    CHECK_EQ(r.filter.shift, 100);
    CHECK_EQ(r.filter.block, 100);
    CHECK_EQ(r.filter.grain, 0);
    CHECK_EQ(r.filter.dirt, 100);
    CHECK_EQ(r.filter.scan, 0);
    CHECK_EQ(r.filter.vignette, 50);
    CHECK_EQ(r.filter.highlight, 90);
}

TEST(filter_does_not_disturb_other_settings) {
    // フィルター行が壊れていても、keys などは読める。
    Settings r = parseSettings(
        "format=5\nkey.0=90\nvolume.bgm=3\nfleetName=Alpha\nfilter.blur=abc\nfilter.title=7\n"
        "display.fullscreen=1\ncombat.missileInterval=50\n");
    CHECK_EQ(r.keys[0], 90);
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.fleetName, std::string("Alpha"));
    CHECK(r.fullscreen);
    CHECK_EQ(r.missileInterval, 50);

    // 逆に、他の項目を変えてもフィルターの往復は崩れない。
    Settings s = defaultSettings();
    s.filter.highlight = 33;
    s.seVolume = 2;
    s.fullscreen = true;
    CHECK(rebindKey(s, Action::PanUp, 100));
    Settings q = parseSettings(serializeSettings(s));
    CHECK_EQ(q.filter.highlight, 33);
    CHECK_EQ(q.seVolume, 2);
    CHECK_EQ(q.keys[0], 100);
    CHECK(q.fullscreen);
}

TEST(filter_parse_crlf) {
    Settings r = parseSettings("format=5\r\nfilter.title=0\r\nfilter.highlight=12\r\n");
    CHECK(!r.filter.title);
    CHECK_EQ(r.filter.highlight, 12);
}
