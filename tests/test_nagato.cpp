// 段階 5: 特定のプレイヤーの艦隊だけを選ぶ関数（pickPlayerFleet・nextPlayerFleetId）を確かめる。段階 115 で長門モードの一括命令は廃止。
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

BattleConfig threeVsThree() {
    BattleConfig c;
    c.playersPerTeam = 3;
    return c;
}
}  // namespace

// ---- pickPlayerFleet ----

TEST(nagato_pickPlayerFleet_only_that_player) {
    Battle b(threeVsThree());  // team 0: id 0,1,2 が player 1,2,3（x=500,1000,1500）
    Camera cam = makeCam(Vec2{testMapW(1) / 2.0, testAllyBaseY(1)}, 0.5);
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
    Camera cam = makeCam(Vec2{testMapW(1) / 2.0, testAllyBaseY(1)}, 0.5);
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
