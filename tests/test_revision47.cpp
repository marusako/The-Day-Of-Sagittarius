// 段階 105: MAP の艦隊名・CPU レベルの統一。仕様は docs/plans/58-revision47.md。
#include <string>

#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev47_map_name_of_own_flagship_is_the_settings_name_with_star) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK_EQ(mapFleetName(F(b, 0), "アルファ"), std::string("★アルファ"));
}

TEST(rev47_map_name_of_other_flagships) {
    Battle b(makeConfig(5, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    int ally2 = -1, enemy1 = -1, enemy3 = -1;
    for (const Fleet& f : b.fleets()) {
        if (f.index != 1) continue;
        if (f.team == 0 && f.player == 2) ally2 = f.id;
        if (f.team == 1 && f.player == 1) enemy1 = f.id;
        if (f.team == 1 && f.player == 3) enemy3 = f.id;
    }
    CHECK(ally2 >= 0 && enemy1 >= 0 && enemy3 >= 0);
    CHECK_EQ(mapFleetName(F(b, ally2), "アルファ"), std::string("味方第2艦隊"));
    CHECK_EQ(mapFleetName(F(b, enemy1), "アルファ"), std::string("★敵第1艦隊"));
    CHECK_EQ(mapFleetName(F(b, enemy3), "アルファ"), std::string("敵第3艦隊"));
}

TEST(rev47_cpu_level_is_shared_by_both_teams_in_setup) {
    SetupConfig c;
    setCpuLevel(c, 2);
    CHECK_EQ(c.allyAi, 2);
    CHECK_EQ(c.enemyAi, 2);
    setCpuLevel(c, 99);  // 範囲外は最後の Lv
    CHECK_EQ(c.allyAi, kAiCount - 1);
    CHECK_EQ(c.enemyAi, kAiCount - 1);
    setCpuLevel(c, -3);
    CHECK_EQ(c.allyAi, 0);
    CHECK_EQ(c.enemyAi, 0);
}
