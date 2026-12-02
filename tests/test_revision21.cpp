// 段階 47（修正 21）: SetupConfig::devMode の core 側の約束。仕様は docs/plans/32-revision21.md。
// devMode は win が activeTune で使うだけ。TDOS-SAVE には書かれず、toBattleConfig の結果にも影響しない。
#include <string>

#include "core/save.h"
#include "core/setup.h"
#include "test_main.h"

using namespace tdos;

TEST(rev21_devmode_default_false) {
    SetupConfig c;
    CHECK(!c.devMode);
}

TEST(rev21_devmode_not_written_to_save) {
    SaveData d;
    d.setup.devMode = true;
    CHECK(serializeSave(d).find("devMode") == std::string::npos);
    // devMode だけが違っても保存文字列は同じ（SAVE の形式は変わらない）。
    SaveData e;
    e.setup.devMode = false;
    CHECK_EQ(serializeSave(d), serializeSave(e));
}

TEST(rev21_devmode_reads_back_false) {
    SaveData d;
    Battle b{BattleConfig()};
    d.battle = b.snapshot();  // parseSave は対戦内容を検証するので、有効なスナップショットを入れる
    d.setup.devMode = true;
    SaveData out;
    out.setup.devMode = true;
    std::string err;
    CHECK(parseSave(serializeSave(d), out, &err));
    CHECK(!out.setup.devMode);
}

TEST(rev21_devmode_does_not_change_battle_config) {
    SetupConfig a;
    a.playersChoice = 1;
    a.nagatoMode = true;
    a.allocation = {20, 30, 50};
    SetupConfig b = a;
    a.devMode = false;
    b.devMode = true;
    BattleConfig x = toBattleConfig(a);
    BattleConfig y = toBattleConfig(b);
    CHECK_EQ(x.playersPerTeam, y.playersPerTeam);
    CHECK_EQ(x.enemyCheat, y.enemyCheat);
    CHECK_EQ(x.missileIntervalTicks, y.missileIntervalTicks);
    for (int i = 0; i < 2; ++i) {
        CHECK_EQ(x.allocation[i].speed, y.allocation[i].speed);
        CHECK_EQ(x.allocation[i].defense, y.allocation[i].defense);
        CHECK_EQ(x.allocation[i].attack, y.allocation[i].attack);
    }
    // tune を含む全体は、同じ BattleConfig を載せた保存文字列の一致で比べる。
    SaveData sx, sy;
    sx.battle.config = x;
    sy.battle.config = y;
    CHECK_EQ(serializeSave(sx), serializeSave(sy));
}
