// 段階 125: 敵の分隊はクリックの対象ではない（pickEnemyFleet は敵の艦隊だけを返す）。味方の分隊のそばに敵の分隊があっても、味方の分隊を選べる。
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
Camera cam57(Vec2 center) {
    Camera c;
    c.center = center;
    c.zoom = 1.0;
    c.viewW = 800;
    c.viewH = 600;
    return c;
}
}  // namespace

TEST(rev57_pickEnemyFleet_ignores_enemy_squads) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    const Vec2 p{2500.0, 2500.0};
    CHECK(b.warpFleet(2, p));
    CHECK(b.warpFleet(0, Vec2{2500.0, 4200.0}));
    const Camera c = cam57(p);
    CHECK_EQ(pickEnemyFleet(b, 0, c, Vec2{400.0, 300.0}), -1);  // 敵分隊の真上でも -1
}

TEST(rev57_pickEnemyFleet_still_picks_a_visible_enemy_flagship) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3100.0}));  // 視界内
    CHECK(b.isVisible(0, 1));
    const Camera c = cam57(Vec2{2500.0, 3100.0});
    CHECK_EQ(pickEnemyFleet(b, 0, c, Vec2{400.0, 300.0}), 1);
}

TEST(rev57_ally_squad_next_to_an_enemy_squad_can_be_picked) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 3
    const Vec2 p{2500.0, 2500.0};
    CHECK(b.warpFleet(0, Vec2{2500.0, 2600.0}));
    CHECK(b.warpFleet(2, p));
    CHECK(b.warpFleet(3, Vec2{p.x + 3.0, p.y}));
    const Camera c = cam57(p);
    CHECK_EQ(pickEnemyFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), 2);
}
