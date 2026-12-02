// 段階 45（修正 19）: レーザー火力は攻撃の配分値に対する割合。仕様は docs/plans/30-revision19.md の「2. レーザー火力」。
// laserPerSecond の式そのものは test_sim.cpp、WeaponTuning::laserPercent の保存は test_settings_tune.cpp にある。
// ここでは戦闘の中で、レーザーとミサイルが配分（攻撃・防御）と割合どおりに HP を減らすことを確かめる。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 味方が攻撃 atk、敵が防御 def の 1 対 1（合計 100 になるよう残りは速度）。割合は pct。
BattleConfig cfg(int atk, int def, int pct) {
    BattleConfig c = makeConfig(1, StatusAllocation{100 - atk, 0, atk}, StatusAllocation{100 - def, def, 0});
    c.tune.laserPercent = pct;
    return c;
}

// 味方旗艦 id 0 を敵旗艦 id 1 (1000,400) の 250 下に置き、レーザーをつないで ticks だけ進めたときの敵旗艦の HP 減少。
int laserLoss(int atk, int def, int pct, int ticks) {
    Battle b(cfg(atk, def, pct));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < ticks; ++i) b.tick();
    return 15000 - F(b, 1).ships;
}

// ミサイル 1 発（味方旗艦 → 敵分隊）の HP。敵分隊は 15000 隻にして、1 発で沈まないようにする。
int missileLoss(int atk, int def, int pct, int ratio) {
    BattleConfig c = cfg(atk, def, pct);
    c.tune.missileDamageRatio = ratio;
    Battle b(c);
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2（旗艦の艦隊円の外へ）
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    BattleSnapshot s = b.snapshot();
    s.fleets[2].ships = 15000;
    s.config.tune = c.tune;
    Battle r(c);
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(r.fireMissile(0, 2));
    for (int i = 0; i < 3000 && aliveMissiles(r) > 0; ++i) r.tick();
    CHECK_EQ(aliveMissiles(r), 0);
    return 15000 - F(r, 2).ships;
}

}  // namespace

// ---- 既定値 ----

TEST(rev19_default_laser_percent_and_range) {
    CHECK_EQ(kDefaultLaserPercent, 1000);
    WeaponTuning t = defaultWeaponTuning();
    CHECK_EQ(t.laserPercent, 1000);
    BattleConfig c;
    CHECK_EQ(c.tune.laserPercent, 1000);
}

// ---- レーザー ----

TEST(rev19_laser_default_allocation_loses_204_per_second) {
    CHECK_EQ(laserLoss(34, 33, kDefaultLaserPercent, 30), 204);  // 34 × 1000 × 50 / (100 × 83)
    CHECK_EQ(laserLoss(34, 33, kDefaultLaserPercent, 90), 3 * 204);
}

TEST(rev19_laser_exact_values_by_allocation_and_percent) {
    struct Case { int atk, def, pct, expect; };  // expect は 30 tick（≒1 秒）の減少 = laserPerSecond（毎 tick の値が同じで、端数は繰り越し）
    for (Case k : {Case{100, 0, 1000, 1000}, Case{50, 0, 1000, 500}, Case{100, 50, 1000, 500}, Case{100, 100, 1000, 333},
                   Case{40, 30, 1000, 250}, Case{100, 0, 100, 100}, Case{100, 0, 10, 10}, Case{100, 0, 0, 0},
                   Case{60, 20, 500, 214}}) {
        CHECK_EQ(laserLoss(k.atk, k.def, k.pct, 30), k.expect);
        CHECK_EQ(beamDps(k.atk, k.def, k.pct), k.expect);
    }
}

TEST(rev19_laser_zero_attack_never_damages_even_at_max_percent) {
    CHECK_EQ(laserLoss(0, 0, 1000, 90), 0);
    CHECK_EQ(laserLoss(0, 100, 1000, 90), 0);
}

TEST(rev19_laser_percent_zero_never_damages) {
    CHECK_EQ(laserLoss(100, 0, 0, 90), 0);
    CHECK_EQ(laserLoss(34, 33, 0, 90), 0);
}

TEST(rev19_laser_scales_with_attack_and_percent_and_falls_with_defense) {
    int prev = -1;
    for (int atk : {10, 30, 50, 70, 100}) {
        int v = laserLoss(atk, 33, 1000, 30);
        CHECK(v > prev);
        prev = v;
    }
    prev = 1 << 30;
    for (int def : {0, 25, 50, 75, 100}) {
        int v = laserLoss(50, def, 1000, 30);
        CHECK(v < prev);
        prev = v;
    }
    CHECK_EQ(laserLoss(100, 0, 1000, 30), 2 * laserLoss(100, 0, 500, 30));
    CHECK_EQ(laserLoss(100, 0, 250, 30), laserLoss(100, 0, 1000, 30) / 4);
}

TEST(rev19_laser_carry_adds_up_over_many_ticks) {
    // 毎秒 204（攻撃 34・防御 33）。端数を繰り越すので、何 tick 目でも自前の累計と一致する。
    for (int ticks : {1, 2, 3, 4, 7, 29, 30, 31, 59, 60, 61, 120}) CHECK_EQ(laserLoss(34, 33, kDefaultLaserPercent, ticks), beamLoss(34, 33, ticks));
}

// ---- ミサイル ----

TEST(rev19_missile_default_is_408) {
    CHECK_EQ(missileLoss(34, 33, kDefaultLaserPercent, 20), 408);  // 204 × 20 / 10
}

TEST(rev19_missile_is_laser_per_second_times_ratio_without_double_multiplying_allocation) {
    struct Case { int atk, def, pct, ratio, expect; };
    // expect = laserPerSecond × ratio / 10。配分の係数 (50+攻撃)/(50+防御) を更に掛けない。
    for (Case k : {Case{100, 0, 1000, 20, 2000}, Case{60, 100, 1000, 20, 400}, Case{40, 10, 1000, 20, 666}, Case{100, 0, 1000, 10, 1000},
                   Case{100, 0, 1000, 40, 4000}, Case{100, 0, 500, 20, 1000}, Case{34, 33, 500, 20, 204}}) {
        CHECK_EQ(missileLoss(k.atk, k.def, k.pct, k.ratio), k.expect);
        CHECK_EQ(missileHp(k.atk, k.def, k.pct, k.ratio), k.expect);
    }
}

TEST(rev19_missile_follows_laser_percent_proportionally) {
    int base = missileLoss(100, 0, 1000, 20);
    CHECK_EQ(base, 2000);
    CHECK_EQ(missileLoss(100, 0, 500, 20), base / 2);
    CHECK_EQ(missileLoss(100, 0, 250, 20), base / 4);
}

TEST(rev19_missile_is_at_least_one_even_when_laser_is_zero) {
    CHECK_EQ(missileLoss(0, 0, 1000, 20), 1);
    CHECK_EQ(missileLoss(100, 0, 0, 20), 1);      // 割合 0 → レーザー 0、ミサイルは最低 1     // 攻撃 0 → レーザー 0、ミサイルは最低 1
    CHECK_EQ(missileLoss(1, 100, 10, 10), 1);     // laserPerSecond が切り捨てで 0 になる小ささ
    CHECK_EQ(missileHp(0, 0), 1);
}
