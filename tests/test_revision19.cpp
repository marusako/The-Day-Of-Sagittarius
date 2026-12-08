// 段階 45・46（修正 19・20）: レーザー火力は攻撃の配分値 × 倍率（防御で最大半分に減る）。仕様は docs/plans/31-revision20.md の「1. レーザー式」。
// laserPerSecond の式そのものは test_sim.cpp、WeaponTuning::laserMultiplier の保存は test_settings_tune.cpp にある。
// ここでは戦闘の中で、レーザーが配分（攻撃・防御）と倍率どおりに HP を減らすことを確かめる。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 味方が攻撃 atk、敵が防御 def の 1 対 1（合計 100 になるよう残りは速度）。倍率は mul。
BattleConfig cfg(int atk, int def, int mul) {
    BattleConfig c = makeConfig(1, StatusAllocation{100 - atk, 0, atk}, StatusAllocation{100 - def, def, 0});
    c.tune.laserMultiplier = mul;
    return c;
}

// 味方旗艦 id 0 を敵旗艦 id 1 (1000,400) の 250 下に置き、レーザーをつないで ticks だけ進めたときの敵旗艦の HP 減少。
int laserLoss(int atk, int def, int mul, int ticks) {
    Battle b(cfg(atk, def, mul));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < ticks; ++i) b.tick();
    return 15000 - F(b, 1).ships;
}

}  // namespace

// ---- 既定値 ----

TEST(rev19_default_laser_multiplier_is_10) {
    CHECK_EQ(kDefaultLaserMultiplier, 10);
    WeaponTuning t = defaultWeaponTuning();
    CHECK_EQ(t.laserMultiplier, 10);
    BattleConfig c;
    CHECK_EQ(c.tune.laserMultiplier, 10);
}

// ---- レーザー ----

TEST(rev19_laser_default_allocation_loses_189_per_second) {
    CHECK_EQ(laserLoss(34, 33, kDefaultLaserMultiplier, 30), 189);  // 34 × 166 × 10 × 670 / 200000（段階 142。ゲームの既定の倍率 15 なら 283）
    CHECK_EQ(laserLoss(34, 33, kDefaultLaserMultiplier, 90), 3 * 189);
}

TEST(rev19_laser_exact_values_by_allocation_and_multiplier) {
    struct Case { int atk, def, mul, expect; };  // expect は 30 tick（≒1 秒）の減少 = laserPerSecond（端数は繰り越し）
    for (Case k : {Case{100, 0, 10, 500}, Case{50, 0, 10, 375}, Case{100, 50, 10, 250}, Case{100, 100, 10, 125},
                   Case{100, 0, 1, 50}, Case{100, 100, 1, 12}, Case{40, 30, 10, 224}, Case{100, 0, 100, 5000},
                   Case{60, 20, 5, 168}, Case{0, 0, 10, 0}}) {
        CHECK_EQ(laserLoss(k.atk, k.def, k.mul, 30), k.expect);
        CHECK_EQ(beamDps(k.atk, k.def, k.mul), k.expect);
    }
}

TEST(rev19_laser_zero_attack_never_damages_even_at_max_multiplier) {
    CHECK_EQ(laserLoss(0, 0, 100, 90), 0);
    CHECK_EQ(laserLoss(0, 100, 100, 90), 0);
}

TEST(rev19_laser_scales_with_attack_and_multiplier_and_falls_with_defense) {
    int prev = -1;
    for (int atk : {10, 30, 50, 70, 100}) {
        int v = laserLoss(atk, 33, 10, 30);
        CHECK(v > prev);
        prev = v;
    }
    prev = 1 << 30;
    for (int def : {0, 25, 50, 75, 100}) {
        int v = laserLoss(50, def, 10, 30);
        CHECK(v < prev);
        prev = v;
    }
    CHECK_EQ(laserLoss(100, 0, 10, 30), 2 * laserLoss(100, 0, 5, 30));
    CHECK_EQ(laserLoss(100, 0, 20, 30), 2 * laserLoss(100, 0, 10, 30));
    CHECK_EQ(laserLoss(100, 100, 10, 30), laserLoss(100, 0, 10, 30) / 4);  // 防御 100 で 1/4
}

TEST(rev19_laser_carry_adds_up_over_many_ticks) {
    // 毎秒 189（攻撃 34・防御 33）。端数を繰り越すので、何 tick 目でも自前の累計と一致する。
    for (int ticks : {1, 2, 3, 4, 7, 29, 30, 31, 59, 60, 61, 120}) CHECK_EQ(laserLoss(34, 33, kDefaultLaserMultiplier, ticks), beamLoss(34, 33, ticks));
}
