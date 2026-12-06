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

TEST(rev45_yuki_opens_without_enter) {  // 段階 108: Enter は要らない
    CheatKeyBuffer b;
    for (char c : std::string("yuk")) CHECK(!b.push(c));
    CHECK(b.push('i'));
    CheatKeyBuffer d;
    for (char c : std::string("yuk")) CHECK(!d.push(c));
    CHECK(!d.push('\r'));
    CHECK(!d.push('i'));
}

TEST(rev45_enemy_does_not_see_the_player_from_far_away) {
    Battle b(fastConfig());  // 距離 3200。以前の「敵のズル」なら見えていた
    CHECK(!b.isVisible(1, 0));
}

TEST(rev45_save_has_no_cheat_lines) {
    SaveData d;
    d.battle = Battle(BattleConfig{}).snapshot();
    const std::string now = serializeSave(d);
    CHECK(now.find("nagatoMode") == std::string::npos);
    CHECK(now.find("enemyCheat") == std::string::npos);
}
