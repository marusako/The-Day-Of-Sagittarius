// 段階 42・43: 武装の調整値（WeaponTuning）の Settings への保存・読み込み・丸め。仕様は docs/plans/27-revision16.md の「2. 武装の調整値（core）」と docs/plans/28-revision17.md の「2. 武装」（13 項目）。
#include "core/settings.h"
#include "core/tuning.h"
#include "test_main.h"

#include <string>

using namespace tdos;

namespace {
bool has(const std::string& t, const std::string& line) { return t.find(line + "\n") != std::string::npos; }

bool sameTune(const WeaponTuning& a, const WeaponTuning& b) {
    return a.laserRange == b.laserRange && a.missileRange == b.missileRange && a.laserDamage == b.laserDamage &&
           a.missileDamage == b.missileDamage && a.laserInterval == b.laserInterval &&
           a.missileSpeed == b.missileSpeed && a.missileHitRadius == b.missileHitRadius &&
           a.missilesPerFullFleet == b.missilesPerFullFleet && a.fleetCircleRadius == b.fleetCircleRadius &&
           a.fleetSearchMin == b.fleetSearchMin && a.fleetSearchMax == b.fleetSearchMax &&
           a.squadSearchRadius == b.squadSearchRadius && a.lockSquadMax == b.lockSquadMax;
}

// 13 項目すべてを既定とは違う、範囲内の値にしたもの。
WeaponTuning distinct() {
    WeaponTuning t = defaultWeaponTuning();
    t.laserRange = 1000;
    t.missileRange = 2000;
    t.laserDamage = 150;
    t.missileDamage = 900;
    t.laserInterval = 12;
    t.missileSpeed = 300;
    t.missileHitRadius = 9;
    t.missilesPerFullFleet = 30;
    t.fleetCircleRadius = 150;
    t.fleetSearchMin = 250;
    t.fleetSearchMax = 700;
    t.squadSearchRadius = 450;
    t.lockSquadMax = 3;
    return t;
}
}  // namespace

TEST(tune_default_values) {
    WeaponTuning t = defaultWeaponTuning();
    CHECK_EQ(t.laserRange, 1800);
    CHECK_EQ(t.missileRange, 1800);
    CHECK_EQ(t.laserDamage, 100);
    CHECK_EQ(t.missileDamage, 750);
    CHECK_EQ(t.laserInterval, 8);
    CHECK_EQ(t.missileSpeed, 200);
    CHECK_EQ(t.missileHitRadius, 6);
    CHECK_EQ(t.missilesPerFullFleet, 20);
    CHECK_EQ(t.fleetCircleRadius, 100);
    CHECK_EQ(t.fleetSearchMin, 300);
    CHECK_EQ(t.fleetSearchMax, 400);
    CHECK_EQ(t.squadSearchRadius, 300);
    CHECK_EQ(t.lockSquadMax, 1);
    CHECK(sameTune(WeaponTuning{}, t));  // 既定構築も既定値
    CHECK(sameTune(defaultSettings().tune, t));
    CHECK(sameTune(parseSettings("").tune, t));
}

TEST(tune_serialize_default_lines_and_format_unchanged) {
    std::string s = serializeSettings(defaultSettings());
    CHECK(s.rfind("format=5\n", 0) == 0);
    CHECK(has(s, "tune.laserRange=1800"));
    CHECK(has(s, "tune.missileRange=1800"));
    CHECK(has(s, "tune.laserDamage=100"));
    CHECK(has(s, "tune.missileDamage=750"));
    CHECK(has(s, "tune.laserInterval=8"));
    CHECK(has(s, "tune.missileSpeed=200"));
    CHECK(has(s, "tune.missileHitRadius=6"));
    CHECK(has(s, "tune.missilesPerFullFleet=20"));
    CHECK(has(s, "tune.fleetCircleRadius=100"));
    CHECK(has(s, "tune.fleetSearchMin=300"));
    CHECK(has(s, "tune.fleetSearchMax=400"));
    CHECK(has(s, "tune.squadSearchRadius=300"));
    CHECK(!has(s, "tune.searchPercent=100"));
    CHECK(!has(s, "tune.speedPercent=100"));
    CHECK(has(s, "tune.lockSquadMax=1"));
}

TEST(tune_serialize_each_item_distinct) {
    Settings s = defaultSettings();
    s.tune = distinct();
    std::string t = serializeSettings(s);
    CHECK(has(t, "tune.laserRange=1000"));
    CHECK(has(t, "tune.missileRange=2000"));
    CHECK(has(t, "tune.laserDamage=150"));
    CHECK(has(t, "tune.missileDamage=900"));
    CHECK(has(t, "tune.laserInterval=12"));
    CHECK(has(t, "tune.missileSpeed=300"));
    CHECK(has(t, "tune.missileHitRadius=9"));
    CHECK(has(t, "tune.missilesPerFullFleet=30"));
    CHECK(has(t, "tune.fleetCircleRadius=150"));
    CHECK(has(t, "tune.fleetSearchMin=250"));
    CHECK(has(t, "tune.fleetSearchMax=700"));
    CHECK(has(t, "tune.squadSearchRadius=450"));
    CHECK(has(t, "tune.lockSquadMax=3"));
}

TEST(tune_roundtrip_default_and_modified) {
    Settings d = defaultSettings();
    CHECK(sameTune(parseSettings(serializeSettings(d)).tune, d.tune));
    Settings s = defaultSettings();
    s.tune = distinct();
    CHECK(sameTune(parseSettings(serializeSettings(s)).tune, s.tune));
}

TEST(tune_parse_reads_lines) {
    Settings r = parseSettings(
        "format=5\ntune.laserRange=1000\ntune.missileRange=2000\ntune.laserDamage=150\ntune.missileDamage=900\n"
        "tune.laserInterval=12\ntune.missileSpeed=300\ntune.missileHitRadius=9\ntune.missilesPerFullFleet=30\n"
        "tune.fleetCircleRadius=150\ntune.fleetSearchMin=250\ntune.fleetSearchMax=700\ntune.squadSearchRadius=450\ntune.lockSquadMax=3\n");
    CHECK(sameTune(r.tune, distinct()));
}

TEST(tune_parse_missing_lines_keep_defaults_per_item) {
    Settings r = parseSettings("format=5\ntune.laserDamage=250\n");
    WeaponTuning e = defaultWeaponTuning();
    e.laserDamage = 250;
    CHECK(sameTune(r.tune, e));
}

TEST(tune_parse_non_numeric_keeps_default_only_that_item) {
    Settings r = parseSettings(
        "format=5\ntune.laserRange=abc\ntune.missileRange=\ntune.laserDamage=9x\ntune.missileDamage=1.5\n"
        "tune.laserInterval=20\n");
    WeaponTuning e = defaultWeaponTuning();
    e.laserInterval = 20;
    CHECK(sameTune(r.tune, e));
}

TEST(tune_parse_clamps_to_ranges) {
    // 範囲: 射程 600..5000、火力 1..5000、間隔 1..200、速度 50..1000、当たり判定 1..50、
    // 所持数 0..100、円半径 50..400、艦隊視界 最小/最大 100..1000、分隊視界 100..1000、lockSquadMax 0..5
    Settings lo = parseSettings(
        "tune.laserRange=-1\ntune.missileRange=-1\ntune.laserDamage=-1\ntune.missileDamage=-1\n"
        "tune.laserInterval=-1\ntune.missileSpeed=-1\ntune.missileHitRadius=-1\ntune.missilesPerFullFleet=-1\n"
        "tune.fleetCircleRadius=-1\ntune.fleetSearchMin=-1\ntune.fleetSearchMax=-1\ntune.squadSearchRadius=-1\ntune.lockSquadMax=-1\n");
    CHECK_EQ(lo.tune.laserRange, 600);
    CHECK_EQ(lo.tune.missileRange, 600);
    CHECK_EQ(lo.tune.laserDamage, 1);
    CHECK_EQ(lo.tune.missileDamage, 1);
    CHECK_EQ(lo.tune.laserInterval, 1);
    CHECK_EQ(lo.tune.missileSpeed, 50);
    CHECK_EQ(lo.tune.missileHitRadius, 1);
    CHECK_EQ(lo.tune.missilesPerFullFleet, 0);
    CHECK_EQ(lo.tune.fleetCircleRadius, 50);
    CHECK_EQ(lo.tune.fleetSearchMin, 100);
    CHECK_EQ(lo.tune.fleetSearchMax, 100);
    CHECK_EQ(lo.tune.squadSearchRadius, 100);
    CHECK_EQ(lo.tune.lockSquadMax, 0);

    Settings hi = parseSettings(
        "tune.laserRange=999999\ntune.missileRange=999999\ntune.laserDamage=999999\ntune.missileDamage=999999\n"
        "tune.laserInterval=999999\ntune.missileSpeed=999999\ntune.missileHitRadius=999999\n"
        "tune.missilesPerFullFleet=999999\ntune.fleetCircleRadius=999999\ntune.fleetSearchMin=999999\n"
        "tune.fleetSearchMax=999999\ntune.squadSearchRadius=999999\ntune.lockSquadMax=999999\n");
    CHECK_EQ(hi.tune.laserRange, 5000);
    CHECK_EQ(hi.tune.missileRange, 5000);
    CHECK_EQ(hi.tune.laserDamage, 5000);
    CHECK_EQ(hi.tune.missileDamage, 5000);
    CHECK_EQ(hi.tune.laserInterval, 200);
    CHECK_EQ(hi.tune.missileSpeed, 1000);
    CHECK_EQ(hi.tune.missileHitRadius, 50);
    CHECK_EQ(hi.tune.missilesPerFullFleet, 100);
    CHECK_EQ(hi.tune.fleetCircleRadius, 400);
    CHECK_EQ(hi.tune.fleetSearchMin, 1000);
    CHECK_EQ(hi.tune.fleetSearchMax, 1000);
    CHECK_EQ(hi.tune.squadSearchRadius, 1000);
    CHECK_EQ(hi.tune.lockSquadMax, 5);
}

TEST(tune_parse_range_edges_kept) {
    Settings r = parseSettings(
        "tune.laserRange=600\ntune.missileRange=5000\ntune.laserDamage=1\ntune.missileDamage=5000\n"
        "tune.laserInterval=200\ntune.missileSpeed=50\ntune.missileHitRadius=50\ntune.missilesPerFullFleet=0\n"
        "tune.fleetCircleRadius=400\ntune.fleetSearchMin=100\ntune.fleetSearchMax=1000\ntune.squadSearchRadius=100\ntune.lockSquadMax=5\n");
    CHECK_EQ(r.tune.laserRange, 600);
    CHECK_EQ(r.tune.missileRange, 5000);
    CHECK_EQ(r.tune.laserDamage, 1);
    CHECK_EQ(r.tune.missileDamage, 5000);
    CHECK_EQ(r.tune.laserInterval, 200);
    CHECK_EQ(r.tune.missileSpeed, 50);
    CHECK_EQ(r.tune.missileHitRadius, 50);
    CHECK_EQ(r.tune.missilesPerFullFleet, 0);
    CHECK_EQ(r.tune.fleetCircleRadius, 400);
    CHECK_EQ(r.tune.fleetSearchMin, 100);
    CHECK_EQ(r.tune.fleetSearchMax, 1000);
    CHECK_EQ(r.tune.squadSearchRadius, 100);
    CHECK_EQ(r.tune.lockSquadMax, 5);
}

TEST(tune_serialize_clamps_out_of_range) {
    Settings s = defaultSettings();
    s.tune.laserRange = -1;
    s.tune.missileRange = 999999;
    s.tune.laserInterval = 0;
    s.tune.lockSquadMax = 99;
    std::string t = serializeSettings(s);
    CHECK(has(t, "tune.laserRange=600"));
    CHECK(has(t, "tune.missileRange=5000"));
    CHECK(has(t, "tune.laserInterval=1"));
    CHECK(has(t, "tune.lockSquadMax=5"));
}

TEST(tune_parse_search_max_raised_to_min) {
    Settings a = parseSettings("tune.fleetSearchMin=800\ntune.fleetSearchMax=200\n");
    CHECK_EQ(a.tune.fleetSearchMin, 800);
    CHECK_EQ(a.tune.fleetSearchMax, 800);
    // 最大だけが既定の最小（300）より小さい。
    Settings b = parseSettings("tune.fleetSearchMax=150\n");
    CHECK_EQ(b.tune.fleetSearchMin, 300);
    CHECK_EQ(b.tune.fleetSearchMax, 300);
    // 最大 = 最小は許す。
    Settings c = parseSettings("tune.fleetSearchMin=500\ntune.fleetSearchMax=500\n");
    CHECK_EQ(c.tune.fleetSearchMax, 500);
    // 最小が既定の最大（400）より大きいだけ。
    Settings d = parseSettings("tune.fleetSearchMin=600\n");
    CHECK_EQ(d.tune.fleetSearchMin, 600);
    CHECK_EQ(d.tune.fleetSearchMax, 600);
}

TEST(tune_serialize_search_max_raised_to_min) {
    Settings s = defaultSettings();
    s.tune.fleetSearchMin = 700;
    s.tune.fleetSearchMax = 200;
    std::string t = serializeSettings(s);
    CHECK(has(t, "tune.fleetSearchMin=700"));
    CHECK(has(t, "tune.fleetSearchMax=700"));
    Settings q = parseSettings(t);
    CHECK(q.tune.fleetSearchMax >= q.tune.fleetSearchMin);
}

TEST(tune_does_not_disturb_other_settings) {
    Settings r = parseSettings(
        "format=5\nkey.0=90\nvolume.bgm=3\ntune.laserRange=abc\ntune.lockSquadMax=2\nfilter.title.blur=12\n"
        "combat.missileInterval=50\n");
    CHECK_EQ(r.keys[0], 90);
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.titleFilter.blur, 12);
    CHECK_EQ(r.missileInterval, 50);
    CHECK_EQ(r.tune.lockSquadMax, 2);
    CHECK_EQ(r.tune.laserRange, 1800);

    Settings s = defaultSettings();
    s.tune.lockSquadMax = 4;
    s.titleFilter.highlight = 33;
    s.missileInterval = 77;
    Settings q = parseSettings(serializeSettings(s));
    CHECK_EQ(q.tune.lockSquadMax, 4);
    CHECK_EQ(q.titleFilter.highlight, 33);
    CHECK_EQ(q.missileInterval, 77);
}

TEST(tune_parse_crlf) {
    Settings r = parseSettings("format=5\r\ntune.laserDamage=222\r\ntune.lockSquadMax=2\r\n");
    CHECK_EQ(r.tune.laserDamage, 222);
    CHECK_EQ(r.tune.lockSquadMax, 2);
}
