#include "core/rules.h"
#include "core/setup.h"
#include "core/sim.h"
#include "test_main.h"

#include <string>

using namespace tdos;

namespace {
std::string S(const char* s) { return std::string(s); }
bool eq(const StatusAllocation& a, int s, int d, int at) {
    return a.speed == s && a.defense == d && a.attack == at;
}
}  // namespace

TEST(setup_ai_names) {
    CHECK_EQ(kAiCount, 1);
    CHECK_EQ(S(aiName(0)), S("旧型 AI"));
    CHECK_EQ(S(aiName(-1)), S("旧型 AI"));
    CHECK_EQ(S(aiName(1)), S("旧型 AI"));
    CHECK_EQ(S(aiName(999)), S("旧型 AI"));
}

TEST(setup_config_defaults) {
    SetupConfig c;
    CHECK_EQ(c.playersChoice, 2);
    CHECK(!c.nagatoMode);
    CHECK_EQ(c.allyAi, 0);
    CHECK_EQ(c.enemyAi, 0);
    CHECK(eq(c.allocation, 84, 10, 6));
}

TEST(setup_playersFromChoice) {
    CHECK_EQ(playersFromChoice(0), 1);
    CHECK_EQ(playersFromChoice(1), 3);
    CHECK_EQ(playersFromChoice(2), 5);
    CHECK_EQ(playersFromChoice(3), 1);
    CHECK_EQ(playersFromChoice(-1), 1);
    CHECK_EQ(playersFromChoice(100), 1);
}

TEST(setup_toBattleConfig_default) {
    BattleConfig b = toBattleConfig(SetupConfig{});
    CHECK_EQ(b.playersPerTeam, 5);
    CHECK(eq(b.allocation[0], 84, 10, 6));
    CHECK(eq(b.allocation[1], 34, 33, 33));
}

TEST(setup_toBattleConfig_player_counts) {
    for (int choice = 0; choice < 3; ++choice) {
        SetupConfig c;
        c.playersChoice = choice;
        CHECK_EQ(toBattleConfig(c).playersPerTeam, playersFromChoice(choice));
    }
    SetupConfig c;
    c.playersChoice = 7;
    CHECK_EQ(toBattleConfig(c).playersPerTeam, 1);
}

TEST(setup_toBattleConfig_invalid_allocation_falls_back) {
    SetupConfig c;
    c.allocation = {50, 50, 50};  // 合計 150
    BattleConfig b = toBattleConfig(c);
    CHECK(eq(b.allocation[0], 34, 33, 33));
    CHECK(eq(b.allocation[1], 34, 33, 33));

    c.allocation = {-10, 60, 50};  // 合計 100 でも負
    b = toBattleConfig(c);
    CHECK(eq(b.allocation[0], 34, 33, 33));

    c.allocation = {10, 10, 10};  // 合計不足
    b = toBattleConfig(c);
    CHECK(eq(b.allocation[0], 34, 33, 33));
}

TEST(setup_toBattleConfig_valid_allocation_kept) {
    SetupConfig c;
    c.allocation = {100, 0, 0};
    CHECK(eq(toBattleConfig(c).allocation[0], 100, 0, 0));
    c.allocation = {0, 0, 100};
    CHECK(eq(toBattleConfig(c).allocation[0], 0, 0, 100));
}

TEST(setup_toBattleConfig_enemy_side_fixed) {
    SetupConfig c;
    c.allocation = {0, 100, 0};
    c.nagatoMode = true;
    c.allyAi = 3;
    c.enemyAi = 5;
    BattleConfig b = toBattleConfig(c);
    CHECK(eq(b.allocation[1], 34, 33, 33));
    CHECK(eq(b.allocation[0], 0, 100, 0));
}

TEST(setup_toBattleConfig_result_makes_battle) {
    // 生成した設定で Battle が作れ、各陣営 playersPerTeam 隊で始まる
    SetupConfig c;
    c.playersChoice = 1;
    Battle battle(toBattleConfig(c));
    CHECK(!battle.fleets().empty());
}

TEST(setup_title) {
    SetupConfig c;
    c.playersChoice = 0;
    CHECK_EQ(setupTitle(c), S("1v1"));
    c.playersChoice = 1;
    CHECK_EQ(setupTitle(c), S("3v3"));
    c.playersChoice = 2;
    CHECK_EQ(setupTitle(c), S("5v5"));
    c.nagatoMode = true;
    CHECK_EQ(setupTitle(c), S("5v5 長門モード"));
    c.playersChoice = 0;
    CHECK_EQ(setupTitle(c), S("1v1 長門モード"));
}

TEST(setup_title_invalid_choice_matches_players) {
    SetupConfig c;
    c.playersChoice = 9;  // playersFromChoice → 1
    CHECK_EQ(setupTitle(c), S("1v1"));
}
