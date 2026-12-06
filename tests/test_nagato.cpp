// 段階 5: 長門モード。enemyCheat（sim.h）、view.h の追加関数、setup.h の連動を確かめる。
#include <vector>

#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
Camera makeCam(Vec2 center, double zoom, int w = 800, int h = 600) {
    Camera c;
    c.center = center;
    c.zoom = zoom;
    c.viewW = w;
    c.viewH = h;
    return c;
}

BattleConfig cheatConfig(int n, bool cheat) {
    BattleConfig c = fastConfig(n);
    c.enemyCheat = cheat;
    return c;
}

BattleConfig threeVsThree() {
    BattleConfig c;
    c.playersPerTeam = 3;
    return c;
}
}  // namespace

// ---- enemyCheat ----

TEST(nagato_enemyCheat_default_false) {
    BattleConfig c;
    CHECK(!c.enemyCheat);
}

TEST(nagato_enemyCheat_enemy_flagship_starts_with_60_missiles) {
    Battle b(cheatConfig(1, true));
    CHECK_EQ(F(b, 0).missiles, 20);  // team 0 は従来どおり
    CHECK_EQ(F(b, 1).missiles, 40);
    CHECK_EQ(F(b, 1).missiles, initialMissiles(kFleetShips) * 2);
}

TEST(nagato_enemyCheat_5v5_all_enemy_fleets_double) {
    Battle b(cheatConfig(5, true));
    for (const Fleet& f : b.fleets()) CHECK_EQ(f.missiles, f.team == 1 ? 40 : 20);
}

TEST(nagato_enemyCheat_false_is_unchanged) {
    Battle b(cheatConfig(1, false));
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK_EQ(F(b, 1).missiles, 20);
    CHECK(!b.isVisible(1, 0));
    CHECK(!b.isVisible(0, 1));
}

TEST(nagato_enemyCheat_team1_sees_all_team0_fleets) {
    Battle b(cheatConfig(3, true));  // 距離は遠く、従来なら見えない
    CHECK(b.splitSquadron(0, 2));
    for (const Fleet& f : b.fleets())
        if (f.team == 0 && f.alive) CHECK(b.isVisible(1, f.id));
}

TEST(nagato_enemyCheat_team0_visibility_unchanged) {
    Battle b(cheatConfig(1, true));
    CHECK(!b.isVisible(0, 1));  // 遠い敵は team 0 には見えない
    Battle c(cheatConfig(1, false));
    CHECK(moveTo(c, 0, Vec2{2500.0, 1250.0}));
    Battle d(cheatConfig(1, true));
    CHECK(moveTo(d, 0, Vec2{2500.0, 1250.0}));
    CHECK_EQ(c.isVisible(0, 1), d.isVisible(0, 1));
    CHECK(d.isVisible(0, 1));
}

TEST(nagato_enemyCheat_does_not_extend_missile_range) {
    Battle b(cheatConfig(1, true));  // 距離 3200
    CHECK(!b.fireMissile(1, 0));
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 1).missiles, 40);
}

TEST(nagato_enemyCheat_team0_split_missiles_same_as_without_cheat) {
    Battle a(cheatConfig(1, true));
    Battle c(cheatConfig(1, false));
    CHECK(a.splitSquadron(0, 3));
    CHECK(c.splitSquadron(0, 3));
    CHECK_EQ(a.fleets().size(), c.fleets().size());
    for (const Fleet& f : c.fleets())
        if (f.team == 0) CHECK_EQ(F(a, f.id).missiles, f.missiles);
}

// ---- setup 連動 ----

TEST(nagato_setup_toBattleConfig_links_enemyCheat_to_nagatoMode) {
    SetupConfig s;
    s.nagatoMode = true;
    CHECK(toBattleConfig(s).enemyCheat);
    s.nagatoMode = false;
    CHECK(!toBattleConfig(s).enemyCheat);
    CHECK(!toBattleConfig(SetupConfig{}).enemyCheat);
}

TEST(nagato_setup_nagato_battle_enemy_has_60_missiles) {
    SetupConfig s;
    s.nagatoMode = true;
    s.playersChoice = 0;
    Battle b(toBattleConfig(s));
    CHECK_EQ(F(b, 0).missiles, 20);
    CHECK_EQ(F(b, 1).missiles, 40);
    CHECK(b.isVisible(1, 0));
}

// ---- pickPlayerFleet ----

TEST(nagato_pickPlayerFleet_only_that_player) {
    Battle b(threeVsThree());  // team 0: id 0,1,2 が player 1,2,3（x=500,1000,1500）
    Camera cam = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 0.5);
    Vec2 p2 = worldToScreen(cam, F(b, 1).pos);
    CHECK_EQ(pickPlayerFleet(b, 0, 2, cam, p2), 1);
    CHECK_EQ(pickPlayerFleet(b, 0, 1, cam, p2), -1);  // 別 player の艦隊は対象外
    CHECK_EQ(pickPlayerFleet(b, 0, 3, cam, p2), -1);
    CHECK_EQ(pickFleet(b, 0, cam, p2), 1);
    Vec2 p1 = worldToScreen(cam, F(b, 0).pos);
    CHECK_EQ(pickPlayerFleet(b, 0, 1, cam, p1), 0);
}

TEST(nagato_pickPlayerFleet_radius) {
    Battle b(threeVsThree());
    Camera cam = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 0.5);
    Vec2 p = worldToScreen(cam, F(b, 1).pos);
    CHECK_EQ(pickPlayerFleet(b, 0, 2, cam, Vec2{p.x + 10.0, p.y}), 1);
    CHECK_EQ(pickPlayerFleet(b, 0, 2, cam, Vec2{p.x + 30.0, p.y}), -1);
    CHECK_EQ(pickPlayerFleet(b, 0, 2, cam, Vec2{p.x + 30.0, p.y}, 40.0), 1);
}

// ---- nextPlayerFleetId ----

TEST(nagato_nextPlayerFleetId_cycles_only_that_player) {
    Battle b(threeVsThree());
    CHECK(b.splitSquadron(1, 2));  // player 2 は id 1, 6, 7
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, 1), 6);
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, 6), 7);
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, 7), 1);
    CHECK_EQ(nextPlayerFleetId(b, 0, 1, 0), 0);  // 1 つだけなら自分自身
}

TEST(nagato_nextPlayerFleetId_invalid_current_gives_first) {
    Battle b(threeVsThree());
    CHECK(b.splitSquadron(1, 2));
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, -1), 1);
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, 99), 1);
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, 0), 1);  // 別 player の艦隊
    CHECK_EQ(nextPlayerFleetId(b, 0, 2, 3), 1);  // 別 team の艦隊
}

TEST(nagato_nextPlayerFleetId_none_gives_minus_one) {
    Battle b(threeVsThree());
    CHECK_EQ(nextPlayerFleetId(b, 0, 9, -1), -1);
    CHECK_EQ(nextPlayerFleetId(b, 0, 9, 0), -1);
    CHECK_EQ(nextPlayerFleetId(b, 2, 1, 0), -1);
}

TEST(nagato_nextPlayerFleetId_skips_dead) {
    Battle b(makeConfig(1, StatusAllocation{50, 0, 50}, StatusAllocation{0, 0, 100}));
    CHECK(b.splitSquadron(0, 2));  // 味方 id 0, 2, 3
    CHECK(moveTo(b, 2, Vec2{2500.0, 1300.0}));
    for (int i = 0; i < 40 && F(b, 2).alive; ++i) {
        b.fireMissile(1, 2);
        runSeconds(b, 3.0);
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(nextPlayerFleetId(b, 0, 1, 0), 3);
    CHECK_EQ(nextPlayerFleetId(b, 0, 1, 3), 0);
    CHECK_EQ(nextPlayerFleetId(b, 0, 1, 2), 0);  // current が死亡なら最初の 1 つ
}

// ---- orderAll* ----

TEST(nagato_orderAllDestination_sets_all_alive_fleets_of_player_only) {
    Battle b(threeVsThree());
    CHECK(b.splitSquadron(1, 2));  // player 2 は id 1, 6, 7
    Vec2 d{700.0, 2500.0};
    CHECK_EQ(orderAllDestination(b, 0, 2, d), 3);
    for (int id : {1, 6, 7}) {
        CHECK(F(b, id).hasDest);
        CHECK(near(F(b, id).dest.x, d.x));
        CHECK(near(F(b, id).dest.y, d.y));
    }
    for (int id : {0, 2, 3, 4, 5}) CHECK(!F(b, id).hasDest);  // 他 player・他 team は無傷
}

TEST(nagato_orderAllDestination_does_not_count_dead) {
    Battle b(makeConfig(1, StatusAllocation{50, 0, 50}, StatusAllocation{0, 0, 100}));
    CHECK(b.splitSquadron(0, 2));
    CHECK(moveTo(b, 2, Vec2{2500.0, 1300.0}));
    for (int i = 0; i < 40 && F(b, 2).alive; ++i) {
        b.fireMissile(1, 2);
        runSeconds(b, 3.0);
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(orderAllDestination(b, 0, 1, Vec2{1300.0, 3200.0}), 2);
    CHECK(F(b, 0).hasDest);
    CHECK(F(b, 3).hasDest);
}

TEST(nagato_orderAll_returns_zero_for_nonexistent_player) {
    Battle b(threeVsThree());
    CHECK_EQ(orderAllDestination(b, 0, 9, Vec2{1.0, 1.0}), 0);
    CHECK_EQ(orderAllSpeed(b, 0, 9, 1), 0);
    CHECK_EQ(orderAllTorpid(b, 0, 9), 0);
}

TEST(nagato_orderAllSpeed_sets_all_alive_fleets_of_player_only) {
    Battle b(threeVsThree());
    CHECK(b.splitSquadron(1, 2));
    CHECK_EQ(orderAllSpeed(b, 0, 2, 1), 1);  // 分隊の速度は固定なので、効くのは艦隊 1 つだけ
    CHECK_EQ(F(b, 1).speedLevel, 1);
    for (int id : {6, 7}) CHECK_EQ(F(b, id).speedLevel, 0);
    for (int id : {0, 2, 3, 4, 5}) CHECK_EQ(F(b, id).speedLevel, 4);
}

TEST(nagato_orderAllTorpid_counts_fleets_that_fired) {
    Battle b(fastConfig());
    CHECK(squadInPlaceOf(b, 1) >= 2);  // 段階 41: ミサイルの目標は分隊。敵分隊を (2500,1000) に置く
    CHECK(moveTo(b, 0, Vec2{2500.0, 1250.0}));
    CHECK(b.splitSquadron(0, 2));  // 味方分隊（弾 0 発）は旗艦と同じ位置
    std::vector<int> before;
    for (const Fleet& f : b.fleets()) before.push_back(f.missiles);
    int n = orderAllTorpid(b, 0, 1);
    int decreased = 0;
    for (const Fleet& f : b.fleets()) {
        int d = before[static_cast<size_t>(f.id)] - f.missiles;
        if (f.team == 0 && d == 1) ++decreased;
        if (f.team == 1) CHECK_EQ(d, 0);  // 敵は撃たない
    }
    CHECK(n >= 1);
    CHECK_EQ(n, decreased);
    CHECK_EQ(F(b, 0).missiles, 19);  // 分隊は撃てない。旗艦が 1 発撃って 29
    CHECK_EQ(n, 1);
    CHECK(aliveMissiles(b) >= n);
}

TEST(nagato_orderAllTorpid_zero_when_no_enemy_visible) {
    Battle b(fastConfig());  // 距離 3200
    CHECK_EQ(orderAllTorpid(b, 0, 1), 0);
    CHECK_EQ(aliveMissiles(b), 0);
}
