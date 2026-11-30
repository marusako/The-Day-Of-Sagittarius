// 段階 20: CPU の砲撃。仕様は docs/plans/10-revision5.md の「6. CPU の砲撃」。
#include <vector>

#include "core/ai.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方 id 0 を敵旗艦 id 1 (1000,400) の 250 下に置く。敵（team 1）の弾は 0 発にする。
Battle duelEnemyNoMissiles() {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    BattleSnapshot s = b.snapshot();
    s.fleets[1].missiles = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}
}  // namespace

TEST(ai_cannon_fires_at_visible_enemy_in_range_even_without_missiles) {
    Battle b = duelEnemyNoMissiles();
    runAi(b, 1, 1);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK(!b.shells().empty());
    CHECK_EQ(b.shells().back().team, 1);
    CHECK(F(b, 1).cannonCooldown > 0);
    // 目標（真下 = +y）へ向かう
    CHECK(near(b.shells().back().dir.x, 0.0, 1e-6));
    CHECK(near(b.shells().back().dir.y, 1.0, 1e-6));
}

TEST(ai_cannon_respects_cooldown) {
    Battle b = duelEnemyNoMissiles();
    runAi(b, 1, 1);
    size_t n = b.shells().size();
    CHECK(n >= 1);
    runAi(b, 1, 1);
    runAi(b, 1, 1);
    CHECK_EQ(b.shells().size(), n);
    for (int i = 0; i < kCannonIntervalTicks; ++i) b.tick();
    runAi(b, 1, 1);
    CHECK(F(b, 1).cannonCooldown > 0);
}

TEST(ai_cannon_does_not_fire_when_enemy_not_visible_or_out_of_range) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));  // 距離 3200
    runAi(b, 1, 1);
    CHECK(b.shells().empty());
    // 見えるが射程（350）の外: 距離 400、速度 0 の味方は索敵半径が広い…ではなく敵側を速度 0 にして見えるようにする
    Battle c(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(c.warpFleet(0, Vec2{1000.0, 800.0}));
    CHECK(c.setSpeed(1, 0));
    CHECK(c.isVisible(1, 0));
    runAi(c, 1, 1);
    CHECK(c.shells().empty());
}

TEST(ai_cannon_targets_nearest_visible_enemy) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 500, 1));  // 味方分隊 id 2
    CHECK(b.warpFleet(0, Vec2{1200.0, 650.0}));  // 敵旗艦まで約 320、射程内
    CHECK(b.warpFleet(2, Vec2{1000.0, 550.0}));  // 敵旗艦まで 150（最寄り）
    BattleSnapshot s = b.snapshot();
    s.fleets[1].missiles = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    runAi(r, 1, 1);
    CHECK(!r.shells().empty());
    // 最寄り = 分隊 (1000,550)。真下へ撃つ（旗艦 (1200,650) なら dir.x が正になる）
    CHECK(near(r.shells().back().dir.x, 0.0, 1e-6));
    CHECK(near(r.shells().back().dir.y, 1.0, 1e-6));
}

TEST(ai_cannon_squadrons_fire_too_with_zero_missiles) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(1, 500, kAiScoutCount));  // 敵（CPU）の分隊 id 2.. 。弾は 0 発
    CHECK(b.warpFleet(0, Vec2{1000.0, 650.0}));
    for (int id = 2; id < 2 + kAiScoutCount; ++id) {
        CHECK_EQ(F(b, id).missiles, 0);
        CHECK(b.warpFleet(id, Vec2{1000.0, 500.0}));  // 味方まで 150
    }
    BattleSnapshot s = b.snapshot();
    s.fleets[1].missiles = 0;  // 旗艦の弾も 0 にして、ミサイルが出ないことを見る
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    b = r;
    runAi(b, 1, 1);
    for (int id = 2; id < 2 + kAiScoutCount; ++id) CHECK(F(b, id).cannonCooldown > 0);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(ai_zero_missile_squadron_does_not_hang_and_keeps_acting) {
    Battle b(BattleConfig{});
    for (int i = 0; i < 20; ++i) {
        runAi(b, 1, 1);  // 偵察分隊（500 隻 = 0 発）を切り出して動かす
        for (int t = 0; t < 10; ++t) b.tick();
    }
    CHECK(aliveFleets(b, 1, 1) >= 1);
    bool anyDest = false;
    for (const Fleet& f : b.fleets())
        if (f.team == 1 && f.index >= 2) anyDest = anyDest || f.hasDest || !near(f.pos.y, 400.0);
    CHECK(anyDest);
}

TEST(ai_human_side_autoFire_still_missiles_only) {
    Battle b = duelEnemyNoMissiles();
    CHECK(b.warpFleet(1, Vec2{1000.0, 400.0}));
    runAutoFire(b, 0, 1);
    CHECK(b.shells().empty());
    CHECK_EQ(aliveMissiles(b), 1);
}
