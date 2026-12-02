// 段階 42: 武装の調整値（WeaponTuning）の Settings への保存・読み込み・丸め。仕様は docs/plans/27-revision16.md の「2. 武装の調整値（core）」。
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
           a.searchPercent == b.searchPercent && a.speedPercent == b.speedPercent &&
           a.lockSquadMax == b.lockSquadMax;
}

// 12 項目すべてを既定とは違う、範囲内の値にしたもの。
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
    t.searchPercent = 120;
    t.speedPercent = 80;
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
    CHECK_EQ(t.searchPercent, 100);
    CHECK_EQ(t.speedPercent, 100);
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
    CHECK(has(s, "tune.searchPercent=100"));
    CHECK(has(s, "tune.speedPercent=100"));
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
    CHECK(has(t, "tune.searchPercent=120"));
    CHECK(has(t, "tune.speedPercent=80"));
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
        "tune.fleetCircleRadius=150\ntune.searchPercent=120\ntune.speedPercent=80\ntune.lockSquadMax=3\n");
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
    // 所持数 0..100、円半径 50..400、視界% 50..200、速度% 50..200、lockSquadMax 0..5
    Settings lo = parseSettings(
        "tune.laserRange=-1\ntune.missileRange=-1\ntune.laserDamage=-1\ntune.missileDamage=-1\n"
        "tune.laserInterval=-1\ntune.missileSpeed=-1\ntune.missileHitRadius=-1\ntune.missilesPerFullFleet=-1\n"
        "tune.fleetCircleRadius=-1\ntune.searchPercent=-1\ntune.speedPercent=-1\ntune.lockSquadMax=-1\n");
    CHECK_EQ(lo.tune.laserRange, 600);
    CHECK_EQ(lo.tune.missileRange, 600);
    CHECK_EQ(lo.tune.laserDamage, 1);
    CHECK_EQ(lo.tune.missileDamage, 1);
    CHECK_EQ(lo.tune.laserInterval, 1);
    CHECK_EQ(lo.tune.missileSpeed, 50);
    CHECK_EQ(lo.tune.missileHitRadius, 1);
    CHECK_EQ(lo.tune.missilesPerFullFleet, 0);
    CHECK_EQ(lo.tune.fleetCircleRadius, 50);
    CHECK_EQ(lo.tune.searchPercent, 50);
    CHECK_EQ(lo.tune.speedPercent, 50);
    CHECK_EQ(lo.tune.lockSquadMax, 0);

    Settings hi = parseSettings(
        "tune.laserRange=999999\ntune.missileRange=999999\ntune.laserDamage=999999\ntune.missileDamage=999999\n"
        "tune.laserInterval=999999\ntune.missileSpeed=999999\ntune.missileHitRadius=999999\n"
        "tune.missilesPerFullFleet=999999\ntune.fleetCircleRadius=999999\ntune.searchPercent=999999\n"
        "tune.speedPercent=999999\ntune.lockSquadMax=999999\n");
    CHECK_EQ(hi.tune.laserRange, 5000);
    CHECK_EQ(hi.tune.missileRange, 5000);
    CHECK_EQ(hi.tune.laserDamage, 5000);
    CHECK_EQ(hi.tune.missileDamage, 5000);
    CHECK_EQ(hi.tune.laserInterval, 200);
    CHECK_EQ(hi.tune.missileSpeed, 1000);
    CHECK_EQ(hi.tune.missileHitRadius, 50);
    CHECK_EQ(hi.tune.missilesPerFullFleet, 100);
    CHECK_EQ(hi.tune.fleetCircleRadius, 400);
    CHECK_EQ(hi.tune.searchPercent, 200);
    CHECK_EQ(hi.tune.speedPercent, 200);
    CHECK_EQ(hi.tune.lockSquadMax, 5);
}

TEST(tune_parse_range_edges_kept) {
    Settings r = parseSettings(
        "tune.laserRange=600\ntune.missileRange=5000\ntune.laserDamage=1\ntune.missileDamage=5000\n"
        "tune.laserInterval=200\ntune.missileSpeed=50\ntune.missileHitRadius=50\ntune.missilesPerFullFleet=0\n"
        "tune.fleetCircleRadius=400\ntune.searchPercent=50\ntune.speedPercent=200\ntune.lockSquadMax=5\n");
    CHECK_EQ(r.tune.laserRange, 600);
    CHECK_EQ(r.tune.missileRange, 5000);
    CHECK_EQ(r.tune.laserDamage, 1);
    CHECK_EQ(r.tune.missileDamage, 5000);
    CHECK_EQ(r.tune.laserInterval, 200);
    CHECK_EQ(r.tune.missileSpeed, 50);
    CHECK_EQ(r.tune.missileHitRadius, 50);
    CHECK_EQ(r.tune.missilesPerFullFleet, 0);
    CHECK_EQ(r.tune.fleetCircleRadius, 400);
    CHECK_EQ(r.tune.searchPercent, 50);
    CHECK_EQ(r.tune.speedPercent, 200);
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

TEST(tune_does_not_disturb_other_settings) {
    Settings r = parseSettings(
        "format=5\nkey.0=90\nvolume.bgm=3\ntune.laserRange=abc\ntune.lockSquadMax=2\nfilter.blur=12\n"
        "combat.missileInterval=50\n");
    CHECK_EQ(r.keys[0], 90);
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.filter.blur, 12);
    CHECK_EQ(r.missileInterval, 50);
    CHECK_EQ(r.tune.lockSquadMax, 2);
    CHECK_EQ(r.tune.laserRange, 1800);

    Settings s = defaultSettings();
    s.tune.lockSquadMax = 4;
    s.filter.highlight = 33;
    s.missileInterval = 77;
    Settings q = parseSettings(serializeSettings(s));
    CHECK_EQ(q.tune.lockSquadMax, 4);
    CHECK_EQ(q.filter.highlight, 33);
    CHECK_EQ(q.missileInterval, 77);
}

TEST(tune_parse_crlf) {
    Settings r = parseSettings("format=5\r\ntune.laserDamage=222\r\ntune.lockSquadMax=2\r\n");
    CHECK_EQ(r.tune.laserDamage, 222);
    CHECK_EQ(r.tune.lockSquadMax, 2);
}
