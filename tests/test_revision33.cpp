// 段階 64〜66: CPU の Lv は 3 段階／初動はお椀形の内側に散る。
// 仕様は docs/plans/44-revision33.md。
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/save.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 1v1。旗艦 0 は味方、1 は敵。
Battle duel() { return Battle(BattleConfig{}); }

}  // namespace

TEST(rev33_three_cpu_levels_with_10_15_20_units) {
    CHECK_EQ(kAiCount, 5);  // Lv4 は Lv3 と同じ数（段階 104）。Lv5 を足した（ML3）
    CHECK_EQ(std::string(aiName(2)), std::string("CPU Lv3"));
    CHECK_EQ(std::string(aiName(3)), std::string("CPU Lv4"));
    CHECK_EQ(std::string(aiName(4)), std::string("CPU Lv5"));
    CHECK_EQ(std::string(aiName(5)), std::string("CPU"));
    CHECK_EQ(cpuUnitLimit(1), 10);
    CHECK_EQ(cpuUnitLimit(2), 15);
    CHECK_EQ(cpuUnitLimit(3), 20);
    CHECK_EQ(cpuUnitLimit(0), 10);
    CHECK_EQ(cpuUnitLimit(4), 20);
}

// 初動の分隊は、旗艦の前方で横にも奥行きにも散る（一列の弧にならない）。
TEST(rev33_opening_fills_a_bowl_in_front) {
    SetupConfig sc;
    sc.enemyAi = 2;
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    for (int i = 0; i < 40 * kTicksPerSec; ++i) {
        r.update(b);
        b.tick();
    }
    const double start = b.enemyBaseY();
    double x0 = 1e9, x1 = -1e9;
    std::vector<double> centerDepth;
    for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team != 1 || f.index < 2) continue;
        x0 = std::min(x0, f.dest.x);
        x1 = std::max(x1, f.dest.x);
        if (std::fabs(f.pos.x - b.mapW() / 2) < b.mapW() * 0.2) centerDepth.push_back(f.dest.y - start);
    }
    CHECK(x1 - x0 > b.mapW() * 0.6);
    CHECK(centerDepth.size() >= 4u);
    if (centerDepth.size() >= 2u) {
        const auto m = std::minmax_element(centerDepth.begin(), centerDepth.end());
        CHECK(*m.second - *m.first > 600.0);  // 中央でも前後にばらける
    }
}

TEST(rev33_too_large_level_is_loaded_as_the_highest_level) {
    SaveData d;
    d.battle = duel().snapshot();
    d.setup.allyAi = 9;
    d.setup.enemyAi = 9;
    SaveData out;
    CHECK(parseSave(serializeSave(d), out, nullptr));
    CHECK_EQ(out.setup.allyAi, kAiCount - 1);
    CHECK_EQ(out.setup.enemyAi, kAiCount - 1);
}

// 段階 68・69: 撃破エフェクトは「＋」→ 8 本の短い線 → 小さな点 → 消える。旗艦は 15 tick、分隊は 8 tick。
TEST(rev33_destroy_effect_phases) {
    CHECK_EQ(destroyEffectTicks(true), 15);
    CHECK_EQ(destroyEffectTicks(false), 8);
    CHECK(destroyEffectPhase(0, true) == DestroyPhase::Cross);
    CHECK(destroyEffectPhase(4, true) == DestroyPhase::Cross);
    CHECK(destroyEffectPhase(5, true) == DestroyPhase::Rays);
    CHECK(destroyEffectPhase(11, true) == DestroyPhase::Rays);
    CHECK(destroyEffectPhase(12, true) == DestroyPhase::Dots);
    CHECK(destroyEffectPhase(14, true) == DestroyPhase::Dots);
    CHECK(destroyEffectPhase(15, true) == DestroyPhase::None);
    CHECK(destroyEffectPhase(2, false) == DestroyPhase::Cross);
    CHECK(destroyEffectPhase(3, false) == DestroyPhase::Rays);
    CHECK(destroyEffectPhase(6, false) == DestroyPhase::Dots);
    CHECK(destroyEffectPhase(8, false) == DestroyPhase::None);
    CHECK(destroyEffectPhase(-1, false) == DestroyPhase::None);
}

// 段階 72: 持ち場を追う CPU の分隊は、動く・止まるを繰り返さない。
TEST(rev34_cpu_squads_move_without_stop_and_go) {  // 到着に合わせた速さの調整は Lv4（従来の Lv3）だけ
    SetupConfig sc;
    sc.enemyAi = 3;
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    int samples = 0, still = 0;
    for (int i = 0; i < 60 * kTicksPerSec; ++i) {
        r.update(b);
        std::vector<Vec2> before;
        for (const Fleet& f : b.fleets()) before.push_back(f.pos);
        b.tick();
        if (i < 30 * kTicksPerSec) continue;
        for (size_t k = 0; k < before.size(); ++k) {
            const Fleet& f = b.fleets()[k];
            if (!f.alive || f.team != 1 || f.index < 2) continue;
            ++samples;
            if (dist(before[k], f.pos) < 0.05) ++still;
        }
    }
    CHECK(samples > 0);
    CHECK(still * 20 < samples);  // 止まっている tick は 5% 未満
}
