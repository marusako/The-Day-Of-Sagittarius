// P0d（main の段階 134・135 に CPU を合わせる）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P0d」。
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;

namespace {

// 条件 1: 3v3 の CPU どうしを回し、AI の判断の直後に「生きている艦隊の数 >= min(上限, kMaxFleets - pendingSlots)」を確かめる。
// 戻り値は破れた回数。minAlive（確かめた中で最も余裕がなかった差）と、確かめた回数・撃破された枠が出た回数を返す。
struct Probe {
    int violations = 0;
    int checks = 0;
    int pendingSeen = 0;  // pendingSlots > 0 の場面を確かめた回数（枠が戻るのを待つ場面が実際にあったか）
    int firstViolationTick = -1;
};

Probe runInvariant(int level, int ticks, const StatusAllocation& alloc, bool gameTune) {
    SetupConfig sc;
    sc.playersChoice = 1;  // 3v3
    sc.allyAi = level;
    sc.enemyAi = level;
    sc.allocation = alloc;
    BattleConfig bc = toBattleConfig(sc);
    if (gameTune) bc.tune = gameDefaultTuning();
    Battle b(bc);
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    Probe p;
    const int limit = cpuUnitLimit(level);
    for (int i = 0; i < ticks && b.winner() == -1; ++i) {
        runner.update(b);
        if (b.tickCount() % kAiIntervalTicks == 0) {
            for (const Fleet& f : b.fleets()) {
                if (!f.alive || f.index != 1) continue;
                int alive = 0;
                for (const Fleet& g : b.fleets())
                    if (g.alive && g.team == f.team && g.player == f.player) ++alive;
                const int pending = b.pendingSlots(f.team, f.player);
                const int need = std::min(limit, kMaxFleets - pending);
                ++p.checks;
                if (pending > 0) ++p.pendingSeen;
                if (alive < need) {
                    ++p.violations;
                    if (p.firstViolationTick < 0) p.firstViolationTick = b.tickCount();
                }
            }
        }
        b.tick();
    }
    return p;
}

// 条件 2 の場面: 1v1。team 1 の旗艦（CPU）の近くに、team 0 の分隊を n 隻置く。
// 分隊は team 1 旗艦の視界の 6 割（既定の視界 300 なら 180）より内側に、互いに離して置く。team 0 旗艦は遠くに置く。
struct Scene {
    int torpidBefore = 0;
    int torpidAfter = 0;
    int missilesFired = 0;  // update の直後に飛んでいる team 1 の旗艦のミサイルの数
};

Scene runScene(int nSquads, int minTargets, int cap) {
    BattleConfig bc = simtest::makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    bc.tune.torpidCount = 10;
    bc.tune.lockSquadMax = 2;  // ゲームの既定（ふだんは 1 回の発動で 2 発）
    Battle b(bc);
    SetupConfig sc;
    sc.playersChoice = 0;
    sc.allyAi = 3;
    sc.enemyAi = 3;
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    CpuOptions o;
    o.torpidMinTargets = minTargets;
    o.torpidTargetCap = cap;
    runner.setTeamOptions(1, o);

    int flag0 = -1, flag1 = -1;
    for (const Fleet& f : b.fleets()) {
        if (f.index != 1) continue;
        (f.team == 0 ? flag0 : flag1) = f.id;
    }
    const Vec2 base = simtest::F(b, flag1).pos;
    // team 0 の旗艦は遠く（team 1 の視界に入らない所）へ。
    b.warpFleet(flag0, Vec2{base.x, base.y - 2000.0});
    b.splitSquadron(flag0, nSquads);
    std::vector<int> squads;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 0 && f.index != 1) squads.push_back(f.id);
    for (size_t i = 0; i < squads.size(); ++i) {
        const double ang = 0.6 + 0.9 * static_cast<double>(i);
        const double r = 110.0 + 15.0 * static_cast<double>(i);
        b.warpFleet(squads[i], Vec2{base.x + r * std::cos(ang), base.y + r * std::sin(ang)});
    }
    Scene s;
    s.torpidBefore = simtest::F(b, flag1).torpidLeft;
    runner.update(b);  // tickCount 0 は kAiIntervalTicks の倍数
    s.torpidAfter = simtest::F(b, flag1).torpidLeft;
    for (const Missile& m : b.missiles())
        if (m.alive && m.team == 1 && m.shooterId == flag1) ++s.missilesFired;
    return s;
}

}  // namespace

// 条件 1: 再発艦の数は「入る分」に合わせる。上限 20 の Lv3（level 2）と Lv4（level 3）を、3v3・既定の武装とゲームの既定の武装で回す。
// 試合の後半（7000 tick ごろ〜）に破れる場面があるので、9000 tick まで回す。
namespace {
void checkRelaunch(int level) {
    int violations = 0, pendingSeen = 0, checks = 0;
    for (bool gameTune : {false, true}) {
        Probe p = runInvariant(level, 9000, StatusAllocation{34, 33, 33}, gameTune);
        violations += p.violations;
        pendingSeen += p.pendingSeen;
        checks += p.checks;
    }
    CHECK(checks > 0);
    CHECK(pendingSeen > 0);  // 枠が戻るのを待つ場面が一度も無ければ、何も確かめていない
    CHECK_EQ(violations, 0);
}
}  // namespace

TEST(cputorpid_relaunch_fills_available_slots_lv3) { checkRelaunch(2); }

TEST(cputorpid_relaunch_fills_available_slots_lv4) { checkRelaunch(3); }

// 条件 2: 既定（0）なら、射程内に 1 隻でもいれば撃つ（場面が正しいことの確認）。
TEST(cputorpid_default_fires_at_single_target) {
    Scene s = runScene(1, 0, 0);
    CHECK_EQ(s.torpidBefore, 10);
    CHECK_EQ(s.torpidAfter, 9);
    CHECK(s.missilesFired >= 1);
}

TEST(cputorpid_min_targets_0_and_1_mean_any_target) {
    CHECK_EQ(runScene(1, 1, 0).torpidAfter, 9);
    CHECK_EQ(runScene(1, 0, 0).torpidAfter, 9);
}

// 条件 2: torpidMinTargets = 2 は、1 隻だけなら撃たず、2 隻以上なら撃つ。
TEST(cputorpid_min_targets_2_holds_fire_with_one_target) {
    Scene s = runScene(1, 2, 0);
    CHECK_EQ(s.torpidAfter, s.torpidBefore);
    CHECK_EQ(s.missilesFired, 0);
}

TEST(cputorpid_min_targets_2_fires_with_two_or_more_targets) {
    for (int n = 2; n <= 3; ++n) {
        Scene s = runScene(n, 2, 0);
        CHECK_EQ(s.torpidAfter, s.torpidBefore - 1);
        CHECK(s.missilesFired >= 1);
    }
}

// 条件 2: torpidTargetCap = 1 なら、3 隻いても 1 発。ふだんは（ロック上限 2 で）2 発。
TEST(cputorpid_default_fires_two_missiles_at_three_targets) {
    Scene s = runScene(3, 0, 0);
    CHECK_EQ(s.torpidAfter, s.torpidBefore - 1);
    CHECK_EQ(s.missilesFired, 2);
}

TEST(cputorpid_target_cap_1_fires_one_missile_at_three_targets) {
    Scene s = runScene(3, 0, 1);
    CHECK_EQ(s.torpidAfter, s.torpidBefore - 1);
    CHECK_EQ(s.missilesFired, 1);
}
