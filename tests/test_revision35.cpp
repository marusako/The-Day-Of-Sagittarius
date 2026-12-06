// 段階 76: CPU の初動の長さ。
// 仕様は docs/plans/46-revision35.md。
#include <cmath>
#include <string>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

// 初動の長さ = CPU の旗艦（速度 2。最高速 4 の半分）が開始位置からマップ中央の線に着くおおよその時間。
TEST(rev35_cpu_opening_lasts_until_flagship_reaches_middle) {
    for (int choice = 0; choice <= 2; ++choice) {
        SetupConfig sc;
        sc.playersChoice = choice;
        Battle b(toBattleConfig(sc));
        const double sec = (b.allyBaseY() - b.mapH() / 2) / fleetSpeed(2, b.speedStat(1));
        CHECK_EQ(cpuOpeningTicks(b, 1), static_cast<int>(sec * kTicksPerSec));
    }
}
