// 段階 101: 長門モードを隠し機能にする。仕様は docs/plans/56-revision45.md。
#include <string>

#include "core/cheat.h"
#include "core/save.h"
#include "core/setup.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev45_yuki_opens_only_with_enter) {
    CheatKeyBuffer b;
    for (char c : std::string("yuki")) CHECK(!b.push(c));
    CHECK(b.push('\r'));
    CheatKeyBuffer d;
    for (char c : std::string("yuk")) CHECK(!d.push(c));
    CHECK(!d.push('\r'));
}

TEST(rev45_enemy_does_not_see_the_player_from_far_away) {
    Battle b(fastConfig());  // 距離 3200。以前の「敵のズル」なら見えていた
    CHECK(!b.isVisible(1, 0));
}

TEST(rev45_old_save_with_cheat_lines_is_readable_and_written_without_them) {
    SaveData d;
    d.battle = Battle(BattleConfig{}).snapshot();
    const std::string now = serializeSave(d);
    CHECK(now.compare(0, 13, "TDOS-SAVE 13\n") == 0);
    CHECK(now.find("nagatoMode") == std::string::npos);
    CHECK(now.find("enemyCheat") == std::string::npos);
    // 版 12 は setup.nagatoMode と config.enemyCheat の行がある
    std::string old = "TDOS-SAVE 12\n";
    size_t pos = 13;
    while (pos < now.size()) {
        const size_t eol = now.find('\n', pos);
        const std::string line = now.substr(pos, eol - pos);
        old += line + "\n";
        if (line.compare(0, 20, "setup.playersChoice ") == 0) old += "setup.nagatoMode 1\n";
        if (line.compare(0, 21, "config.playersPerTeam") == 0) old += "config.enemyCheat 1\n";
        pos = eol + 1;
    }
    SaveData back;
    CHECK(parseSave(old, back, nullptr));
    CHECK_EQ(back.battle.fleets.size(), d.battle.fleets.size());
    CHECK(serializeSave(back) == now);
}
