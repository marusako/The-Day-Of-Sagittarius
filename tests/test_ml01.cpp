// ML1（ml 側の修正 1）: 味方の旗艦どうしが並んで止まらない、レーザーは同じ tick に同時に当たる。仕様は docs/plans/ml01-allied-flagships-and-laser.md。
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
int flagshipOf56(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == player && f.index == 1) return f.id;
    return -1;
}
}  // namespace

// 同じチームの同速の旗艦 2 隻が、触れる手前から並んで同じ遠くの点へ向かっても、止まらずに進む。
TEST(ml01_allied_flagships_side_by_side_keep_moving_to_the_same_point) {
    BattleConfig c = makeConfig(3, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    const int a = flagshipOf56(b, 0, 1), d = flagshipOf56(b, 0, 2);
    CHECK(a >= 0 && d >= 0);
    const double r = 2.0 * kFleetRadius;
    const Vec2 p{4000.0, 10000.0};
    CHECK(b.warpFleet(a, p));
    CHECK(b.warpFleet(d, Vec2{p.x + r + 1.0, p.y}));
    CHECK(b.setSpeed(a, 2));
    CHECK(b.setSpeed(d, 2));
    const Vec2 goal{p.x + r / 2.0, p.y - 3000.0};
    CHECK(b.setDestination(a, goal));
    CHECK(b.setDestination(d, goal));
    runSeconds(b, 60.0);
    // 2 隻とも、目標へ向かって大きく進んでいる（止まっていれば y は変わらない）
    CHECK(F(b, a).pos.y < p.y - 500.0);
    CHECK(F(b, d).pos.y < p.y - 500.0);
}

// 敵どうしの同速の旗艦は、従来どおり触れたら移動前の位置に戻る（段階 48 の決まりは敵どうしに残る）。
TEST(ml01_enemy_flagships_of_equal_speed_still_stop_on_contact) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b(c);
    const int a = flagshipOf56(b, 0, 1), e = flagshipOf56(b, 1, 1);
    const double r = 2.0 * kFleetRadius;
    const Vec2 p{2500.0, 5000.0};
    CHECK(b.warpFleet(a, p));
    CHECK(b.warpFleet(e, Vec2{p.x, p.y - r - 0.5}));
    CHECK(b.setSpeed(a, 2));
    CHECK(b.setSpeed(e, 2));
    const Vec2 a0 = F(b, a).pos, e0 = F(b, e).pos;
    CHECK(b.setDestination(a, Vec2{p.x, p.y - 3000.0}));
    CHECK(b.setDestination(e, Vec2{p.x, p.y + 3000.0}));
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK(near(F(b, a).pos.y, a0.y) && near(F(b, e).pos.y, e0.y));
}

// 同じ条件の旗艦どうしの撃ち合いは、同じ tick に両方沈む（並び順で先に撃った側が勝たない）。相打ちは team 0 の勝ち。
TEST(ml01_mirror_laser_duel_sinks_both_in_the_same_tick) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    widenSight(c, 900);
    Battle b(c);
    const int a = flagshipOf56(b, 0, 1), e = flagshipOf56(b, 1, 1);
    CHECK(b.warpFleet(a, Vec2{2500.0, 5300.0}));
    CHECK(b.warpFleet(e, Vec2{2500.0, 4700.0}));
    CHECK(b.fireCannon(a, e));
    CHECK(b.fireCannon(e, a));
    int guard = 0;
    while (b.winner() < 0 && guard++ < 3600 * kTicksPerSec) {
        // 決着までは両方とも同じ隻数で減る
        CHECK_EQ(F(b, a).ships, F(b, e).ships);
        b.tick();
    }
    CHECK(!F(b, a).alive);
    CHECK(!F(b, e).alive);
    CHECK_EQ(b.winner(), 0);
}
