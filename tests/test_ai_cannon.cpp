// 段階 20: CPU の砲撃。仕様は docs/plans/10-revision5.md の「6. CPU の砲撃」。
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// CPU の判断を 1 回（段階 52: AiRunner。tick が kAiIntervalTicks の倍数のときに呼ぶ）。
void cpuStep(Battle& b, int choice = 0) {
    SetupConfig sc;
    sc.playersChoice = choice;
    AiRunner(sc).update(b);
}
// 味方 id 0 を敵旗艦 id 1 (1000,400) の 250 下に置く。敵（team 1）の弾は 0 発にする。
Battle duelEnemyNoMissiles() {
    // 段階 45: レーザーは攻撃の配分値に比例するので、撃つ敵（CPU）は攻撃 100、味方は防御 0。
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 0, 100}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    BattleSnapshot s = b.snapshot();
    s.fleets[1].missiles = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}
}  // namespace

TEST(ai_cannon_fires_at_visible_enemy_in_range_even_without_missiles) {
    Battle b = duelEnemyNoMissiles();
    cpuStep(b);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 1).beamTarget, 0);  // 線がつながる
    CHECK_EQ(F(b, 0).ships, 15000);   // つないだ tick にはまだ減らない
    b.tick();
    CHECK(F(b, 0).ships < 15000);     // 次の tick から
}

TEST(ai_cannon_repeated_calls_do_not_change_damage_and_do_not_depend_on_cooldown) {
    Battle b = duelEnemyNoMissiles();
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, 0);
    cpuStep(b);
    cpuStep(b);
    CHECK_EQ(F(b, 0).ships, 15000);  // 同じ tick に何度呼んでもダメージは入らない
    // CPU が 10 tick ごとに判断しても、毎秒の火力（敵の攻撃 100・味方の防御 0 で 1000）のまま
    const Vec2 home = F(b, 1).pos;
    for (int i = 0; i < 30; ++i) {
        if (i % 10 == 0) cpuStep(b);
        CHECK(b.warpFleet(1, home));  // CPU の旗艦は動くので留める
        b.tick();
    }
    CHECK_EQ(F(b, 1).beamTarget, 0);
    CHECK_EQ(15000 - F(b, 0).ships, beamLoss(100, 0, 30));
    CHECK_EQ(15000 - F(b, 0).ships, 1000);
}

TEST(ai_cannon_does_not_fire_when_enemy_not_visible_or_out_of_range) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));  // 距離 3200
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, -1);
    // 見えるが射程（900）の外: 距離 950。敵のチートで味方が見える
    BattleConfig cc = makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0});
    cc.enemyCheat = true;
    Battle c(cc);
    CHECK(c.warpFleet(0, Vec2{2500.0, 1950.0}));
    CHECK(c.isVisible(1, 0));
    cpuStep(c);
    CHECK_EQ(F(c, 1).beamTarget, -1);
    CHECK_EQ(F(c, 0).ships, 15000);
}

TEST(ai_cannon_targets_nearest_visible_flagship_not_a_nearer_squadron) {
    // 段階 41: レーザーは旗艦だけ。3 対 3 で、CPU（敵 player 1 = id 3）の近くに味方旗艦 id 0, 1, 2 と味方分隊 id 6 を置く。
    Battle b(makeConfig(3, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 6
    CHECK(b.warpFleet(3, Vec2{4000.0, 4000.0}));
    CHECK(b.warpFleet(0, Vec2{4000.0, 4300.0}));   // 距離 300
    CHECK(b.warpFleet(1, Vec2{4000.0, 4150.0}));   // 距離 150（旗艦で最寄り）
    CHECK(b.warpFleet(2, Vec2{4000.0, 3800.0}));   // 距離 200
    CHECK(b.warpFleet(6, Vec2{4000.0, 4040.0}));   // 距離 40（分隊。全体で最寄り）
    BattleSnapshot s = b.snapshot();
    s.fleets[3].missiles = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    cpuStep(r, 1);
    CHECK_EQ(F(r, 3).beamTarget, 1);  // 最寄りの旗艦 id 1（分隊 id 6 ではない）
}

TEST(ai_cannon_squadrons_do_not_fire) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(1, 3));  // 敵（CPU）の分隊 id 2..（撃てない）
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    for (int id = 2; id < 5; ++id) {
        CHECK_EQ(F(b, id).missiles, 0);
        CHECK(b.warpFleet(id, Vec2{2500.0, 1100.0}));  // 味方まで 150
    }
    BattleSnapshot s = b.snapshot();
    s.fleets[1].missiles = 0;  // 旗艦の弾も 0 にして、ミサイルが出ないことを見る
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    b = r;
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, 0);  // 撃つのは敵旗艦だけ。分隊は撃たない
    for (int id = 2; id < 5; ++id) CHECK_EQ(F(b, id).beamTarget, -1);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(ai_zero_missile_squadron_does_not_hang_and_keeps_acting) {
    Battle b(BattleConfig{});
    for (int i = 0; i < 20; ++i) {
        cpuStep(b);  // 分隊（0 発）を出して動かす
        for (int t = 0; t < 10; ++t) b.tick();
    }
    CHECK(aliveFleets(b, 1, 1) >= 1);
    bool anyDest = false;
    for (const Fleet& f : b.fleets())
        if (f.team == 1 && f.index >= 2) anyDest = anyDest || f.hasDest || !near(f.pos.y, enemyBaseYFor(1));
    CHECK(anyDest);
}

TEST(ai_human_side_autoFire_still_missiles_only) {
    Battle b = duelEnemyNoMissiles();
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2（段階 41: ミサイルの目標は分隊）
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    runAutoFire(b, 0, 1);
    CHECK_EQ(F(b, 0).beamTarget, -1);  // 人間側の autoFire はレーザーを撃たない
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(ai_beam_keeps_reducing_the_enemy_without_further_calls_and_can_decide_the_battle) {
    Battle b = duelEnemyNoMissiles();
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, 0);
    CHECK_EQ(F(b, 0).ships, 15000);  // つないだ tick には減らない
    // CPU を呼ばなくても、線がつながっている間は毎秒 1000（敵の攻撃 100・味方の防御 0）ずつ減る
    for (int i = 0; i < 60; ++i) b.tick();
    CHECK_EQ(F(b, 0).ships, 15000 - 2 * 1000);
    // 以後 CPU が 10 tick ごとに判断しても、線で敵を倒し切れる（15000 / 1000 = 15 秒）
    const Vec2 home = F(b, 1).pos;
    for (int i = 0; i < 90 * kTicksPerSec && F(b, 0).alive; ++i) {
        if (b.tickCount() % kAiIntervalTicks == 0) cpuStep(b);
        CHECK(b.warpFleet(1, home));
        b.tick();
    }
    CHECK(!F(b, 0).alive);
    CHECK_EQ(F(b, 0).ships, 0);
    CHECK_EQ(b.winner(), 1);
}
