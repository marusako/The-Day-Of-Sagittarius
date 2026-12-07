// 段階 142: 出撃配分のバランス（防御の効きを強く + 攻撃を頭打ち）。仕様は docs/plans/68-online.md の「段階 142」。
// 毎秒火力 = 攻撃 × max(0, 200 − 攻撃) × 倍率 × defenseFactorPermille(防御) / 200000（整数）。
#include <string>

#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 配分（速度/防御/攻撃）a が b を撃つ毎秒火力（倍率 10）。
int dps(StatusAllocation a, StatusAllocation b) { return laserPerSecond(a.attack, b.defense, 10); }

// 左→右 ÷ 右→左。
double ratio(StatusAllocation l, StatusAllocation r) { return static_cast<double>(dps(l, r)) / static_cast<double>(dps(r, l)); }

// 味方（攻撃 atk）が敵（防御 def）の旗艦を撃ち、ticks 進めたときの敵旗艦の HP 減少。
int laserLoss68(int atk, int def, int mul, int ticks) {
    BattleConfig c = makeConfig(1, StatusAllocation{100 - atk, 0, atk}, StatusAllocation{100 - def, def, 0});
    c.tune.laserMultiplier = mul;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.fireCannon(0, 1));
    for (int i = 0; i < ticks; ++i) b.tick();
    return 15000 - F(b, 1).ships;
}

}  // namespace

// 1. defenseFactorPermille
TEST(rev68_defense_factor_values) {
    CHECK_EQ(defenseFactorPermille(0), 1000);
    CHECK_EQ(defenseFactorPermille(20), 800);
    CHECK_EQ(defenseFactorPermille(33), 670);
    CHECK_EQ(defenseFactorPermille(50), 500);
    CHECK_EQ(defenseFactorPermille(60), 450);
    CHECK_EQ(defenseFactorPermille(100), 250);
}

TEST(rev68_defense_factor_negative_is_zero_and_never_increases_or_reaches_zero) {
    CHECK_EQ(defenseFactorPermille(-1), defenseFactorPermille(0));
    CHECK_EQ(defenseFactorPermille(-1000), 1000);
    int prev = defenseFactorPermille(0);
    for (int d = 0; d <= 200; ++d) {
        int v = defenseFactorPermille(d);
        CHECK(v <= prev);
        CHECK(v > 0);
        prev = v;
    }
}

// 2. laserPerSecond
TEST(rev68_laser_per_second_examples) {
    CHECK_EQ(laserPerSecond(100, 0, 10), 500);
    CHECK_EQ(laserPerSecond(34, 33, 10), 189);
    CHECK_EQ(laserPerSecond(100, 100, 10), 125);
    CHECK_EQ(laserPerSecond(34, 33, 15), 283);  // 既定の倍率 15 で、均等どうしは旧式と同じ 283
}

TEST(rev68_laser_per_second_zero_attack_and_capped_attack) {
    for (int d : {0, 33, 100}) CHECK_EQ(laserPerSecond(0, d, 10), 0);
    for (int a : {200, 201, 500}) CHECK_EQ(laserPerSecond(a, 0, 10), 0);
    CHECK(laserPerSecond(199, 0, 10) > 0);
}

// 3. 配分の比（配分は 速度/防御/攻撃）
TEST(rev68_allocation_ratios) {
    const StatusAllocation all100{0, 0, 100};
    double r1 = ratio(StatusAllocation{34, 33, 33}, all100);
    CHECK(r1 >= 0.75 && r1 <= 0.90);
    double r2 = ratio(StatusAllocation{20, 20, 60}, all100);
    CHECK(r2 >= 0.90 && r2 <= 1.20);
    double r4 = ratio(StatusAllocation{80, 0, 20}, all100);
    CHECK(r4 < 0.5);
}

TEST(rev68_zero_attack_allocation_cannot_hurt) {
    CHECK_EQ(dps(StatusAllocation{50, 50, 0}, StatusAllocation{0, 0, 100}), 0);
    CHECK_EQ(dps(StatusAllocation{100, 0, 0}, StatusAllocation{34, 33, 33}), 0);
    CHECK(dps(StatusAllocation{0, 0, 100}, StatusAllocation{50, 50, 0}) > 0);
}

// 4. 既定の倍率
TEST(rev68_default_laser_multiplier) {
    CHECK_EQ(gameDefaultTuning().laserMultiplier, 15);
    CHECK_EQ(WeaponTuning{}.laserMultiplier, 10);
}

// 5. 設定
TEST(rev68_settings_format_16_and_laser_multiplier_version_gate) {
    CHECK(serializeSettings(defaultSettings()).rfind("format=16\n", 0) == 0);
    CHECK_EQ(parseSettings("format=15\ntune.laserMultiplier=30\n").tune.laserMultiplier, gameDefaultTuning().laserMultiplier);
    CHECK_EQ(parseSettings("format=15\ntune.laserMultiplier=30\n").tune.laserMultiplier, 15);
    CHECK_EQ(parseSettings("format=16\ntune.laserMultiplier=30\n").tune.laserMultiplier, 30);
    // 保存して読み直しても値が保たれる。
    Settings s = defaultSettings();
    s.tune.laserMultiplier = 30;
    CHECK_EQ(parseSettings(serializeSettings(s)).tune.laserMultiplier, 30);
}

// 6. 戦闘（Battle）
TEST(rev68_battle_laser_follows_new_formula) {
    CHECK_EQ(laserLoss68(100, 0, 10, 30), 500);
    CHECK_EQ(laserLoss68(100, 0, 10, 3), 50);
    CHECK_EQ(laserLoss68(100, 0, 10, 90), 1500);
    CHECK_EQ(laserLoss68(100, 100, 10, 30), 125);
    CHECK_EQ(laserLoss68(34, 33, 10, 30), 189);
    CHECK_EQ(laserLoss68(34, 33, 15, 30), 283);
    CHECK_EQ(laserLoss68(0, 0, 10, 90), 0);
}
