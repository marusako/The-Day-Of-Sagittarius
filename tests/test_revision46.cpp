// 段階 104: CPU の分隊は、ユーザーと同じ条件で動かす。仕様は docs/plans/57-revision46.md。
#include <algorithm>
#include <map>
#include <string>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// CPU 同士の対戦（敵 CPU の Lv が ai）を進め、遠くへ移動中の分隊の行き先を変えた回数を数える。
// 戻り値: {1 回の判断で変えた分隊の数の最大, 追従する分隊を替えた間隔の最短（tick。替えがなければ大きな値）}。
struct Retarget {
    int perDecision = 0;
    int minSwitchGap = 1 << 30;
};
Retarget measure(int ai, int seconds) {
    SetupConfig sc;
    sc.allyAi = ai;
    sc.enemyAi = ai;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    Retarget r;
    int last = -1, lastTick = 0;
    for (int i = 0; i < seconds * kTicksPerSec && b.winner() == -1; ++i) {
        std::map<int, Fleet> before;
        const bool counting = b.tickCount() >= cpuOpeningTicks(b, 1);  // 初動は後退を直す指示が混ざるので除く
        for (const Fleet& f : b.fleets())
            if (f.alive && f.team == 1 && !isFlagship(f.index) && f.hasDest) before[f.id] = f;
        runner.update(b);
        int changed = 0;
        for (const auto& kv : before) {
            const Fleet& f = b.fleets()[static_cast<size_t>(kv.first)];
            const Vec2 d = kv.second.dest;
            const bool far = dist(kv.second.pos, d) > kGridStep;  // 着く直前の次の行き先は数えない
            if (!counting || !f.alive || f.gathering || !far || !f.hasDest || (f.dest.x == d.x && f.dest.y == d.y)) continue;
            ++changed;
            if (kv.first != last) {
                if (last >= 0) r.minSwitchGap = std::min(r.minSwitchGap, b.tickCount() - lastTick);
                last = kv.first;
                lastTick = b.tickCount();
            }
        }
        r.perDecision = std::max(r.perDecision, changed);
        b.tick();
    }
    return r;
}
}  // namespace

TEST(rev46_lv1_to_3_follow_only_one_squad_and_switch_no_faster_than_2_seconds) {
    for (int ai : {0, 1, 2}) {
        const Retarget r = measure(ai, 150);
        CHECK(r.perDecision <= 1);
        CHECK(r.minSwitchGap >= 2 * kTicksPerSec);
    }
}

TEST(rev46_lv4_is_added_with_the_same_unit_count_as_lv3) {
    CHECK_EQ(kAiCount, 5);  // Lv5 を足した（ML3）
    CHECK(std::string(aiName(3)) == "CPU Lv4");
    CHECK_EQ(cpuUnitLimit(4), cpuUnitLimit(3));
}
