// Lv5（出撃配分を選ぶ CPU）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「Lv5 の方針の変更」。
#include <cstring>

#include "core/match.h"
#include "core/save.h"
#include "core/setup.h"
#include "test_main.h"

using namespace tdos;

TEST(lv5_ai_count_and_name) {
    CHECK_EQ(kAiCount, 5);
    CHECK(std::strcmp(aiName(4), "CPU Lv5") == 0);
    CHECK(std::strcmp(aiName(3), "CPU Lv4") == 0);
    CHECK(std::strcmp(aiName(5), "CPU") == 0);
}

TEST(lv5_enemy_uses_attack_leaning_allocation_and_lower_levels_stay_even) {
    SetupConfig c;
    c.allocation = {34, 33, 33};
    for (int lv = 0; lv < 4; ++lv) {
        c.enemyAi = lv;
        const BattleConfig b = toBattleConfig(c);
        CHECK_EQ(b.allocation[1].speed, 34);
        CHECK_EQ(b.allocation[1].defense, 33);
        CHECK_EQ(b.allocation[1].attack, 33);
    }
    c.enemyAi = 4;
    const BattleConfig b = toBattleConfig(c);
    CHECK_EQ(b.allocation[1].speed, 40);
    CHECK_EQ(b.allocation[1].defense, 0);
    CHECK_EQ(b.allocation[1].attack, 60);
    CHECK(isValidAllocation(b.allocation[1]));
    // ユーザー（team 0）の配分は変わらない
    CHECK_EQ(b.allocation[0].speed, 34);
}

TEST(lv5_set_cpu_level_accepts_4_and_clamps_above) {
    SetupConfig c;
    setCpuLevel(c, 4);
    CHECK_EQ(c.allyAi, 4);
    CHECK_EQ(c.enemyAi, 4);
    setCpuLevel(c, 9);
    CHECK_EQ(c.allyAi, 4);
    CHECK_EQ(c.enemyAi, 4);
}

// Lv5 は戦い方（分隊の判断）が Lv4 と同じ。配分を同じにすれば、同じ試合になる。
TEST(lv5_plays_like_lv4_when_allocation_is_the_same) {
    MatchSpec a, b;
    a.playersChoice = b.playersChoice = 0;
    a.level[0] = a.level[1] = 3;
    b.level[0] = b.level[1] = 4;
    a.maxTicks = b.maxTicks = 4000;
    const MatchResult ra = runMatch(a), rb = runMatch(b);
    CHECK_EQ(ra.winner, rb.winner);
    CHECK_EQ(ra.ticks, rb.ticks);
    CHECK_EQ(ra.flagshipsAlive[0], rb.flagshipsAlive[0]);
    CHECK_EQ(ra.flagshipsAlive[1], rb.flagshipsAlive[1]);
}
