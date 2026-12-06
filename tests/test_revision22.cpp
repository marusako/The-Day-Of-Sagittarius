// 段階 48（修正 22。段階 89 で距離を本体の大きさに変更）: 主艦隊（index 1）同士の接触ルールと Battle::setMissileIntervalTicks。仕様は docs/plans/33-revision22.md。
// 速度が違う: 遅い側は動かさず、速い側だけが遅い側の中心から距離 R の縁へ戻る。
// 同速: 両方がその tick の移動前の位置に戻る。移動前から重なっているときだけ半分ずつ押して離す。
#include <cmath>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
const double kEps22 = 1e-6;

// 両者とも速度の配分 100（{速度, 防御, 攻撃} の順。レベル n で 1 tick に n × kSpeedScale 進む）。攻撃・防御は 0。
BattleConfig moverConfig(int n = 1) {
    return makeConfig(n, StatusAllocation{100, 0, 0}, StatusAllocation{100, 0, 0});
}

Vec2 center() { return Vec2{testMapW(1) / 2.0, testMapH(1) / 2.0}; }

// 1v1 で、旗艦 id 0（味方）を中心 p、id 1（敵）を右へ gap 離して置く。tick は回さない。
void place(Battle& b, double gap) {
    Vec2 p = center();
    CHECK(b.warpFleet(0, p));
    CHECK(b.warpFleet(1, Vec2{p.x + gap, p.y}));
}

double R(const Battle&) { return 2.0 * kFleetRadius; }  // 旗艦どうしがこれより近づけない距離

// 遅い id slow、速い id fast（左右どちらの配置でも確かめられるよう、位置は place で決める）。
// 速い側を遅い側へ向かって通り抜ける先へ進ませる。
void setFastTowardSlow(Battle& b, int fast, int slow, int fastLevel, int slowLevel) {
    CHECK(b.setSpeed(fast, fastLevel));
    CHECK(b.setSpeed(slow, slowLevel));
    CHECK(b.setDestination(fast, F(b, slow).pos));
}
}  // namespace

TEST(rev22_faster_enemy_stops_at_the_edge_and_slower_ally_stays) {
    Battle b(moverConfig());
    double r = R(b);
    place(b, r + 2.0 * kSpeedScale);                          // 速い側が 1 tick で 3 進むと円の中に入る
    setFastTowardSlow(b, 1, 0, 3, 1);
    Vec2 a0 = F(b, 0).pos;
    b.tick();
    CHECK(near(F(b, 0).pos.x, a0.x) && near(F(b, 0).pos.y, a0.y));  // 遅い側（動く先なし）は動かない
    CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), r, kEps22));
    CHECK(near(F(b, 1).pos.y, a0.y, kEps22));
    CHECK(F(b, 1).pos.x > a0.x);  // 放射状（元の側）の縁
    for (int i = 0; i < 5; ++i) {
        b.tick();
        CHECK(near(F(b, 0).pos.x, a0.x) && near(F(b, 0).pos.y, a0.y));
        CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), r, kEps22));
    }
}

TEST(rev22_faster_ally_stops_at_the_edge_and_slower_enemy_stays) {
    Battle b(moverConfig());
    double r = R(b);
    place(b, r + 2.0 * kSpeedScale);
    setFastTowardSlow(b, 0, 1, 3, 1);
    Vec2 e0 = F(b, 1).pos;
    b.tick();
    CHECK(near(F(b, 1).pos.x, e0.x) && near(F(b, 1).pos.y, e0.y));
    CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), r, kEps22));
    CHECK(F(b, 0).pos.x < e0.x);
}

TEST(rev22_slower_fleet_keeps_its_own_progress_while_faster_stops_at_the_edge) {
    // 遅い側 A（レベル 1）は左へ進み続け（進行優先）、速い側 B（レベル 3）が追いついて縁で止まる。
    Vec2 p = center();
    Battle ctl(moverConfig());
    CHECK(ctl.warpFleet(0, p));
    CHECK(ctl.warpFleet(1, Vec2{p.x + 2000.0, p.y}));  // 対照: 近づかない
    CHECK(ctl.setSpeed(0, 1));
    CHECK(ctl.setDestination(0, Vec2{p.x - 1000.0, p.y}));
    ctl.tick();
    Vec2 aNext = F(ctl, 0).pos;
    CHECK(aNext.x < p.x);

    Battle b(moverConfig());
    double r = R(b);
    place(b, r + 1.0 * kSpeedScale);
    CHECK(b.setSpeed(0, 1));
    CHECK(b.setSpeed(1, 3));
    CHECK(b.setDestination(0, Vec2{p.x - 1000.0, p.y}));
    CHECK(b.setDestination(1, Vec2{p.x - 1000.0, p.y}));  // 同じ向きに追う（速い側が 2 縮める）
    b.tick();
    CHECK(near(F(b, 0).pos.x, aNext.x) && near(F(b, 0).pos.y, aNext.y));
    CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), r, kEps22));
}

TEST(rev22_equal_speed_both_return_to_positions_before_the_tick) {
    Battle b(moverConfig());
    double r = R(b);
    place(b, r + 2.0 * kSpeedScale);
    CHECK(b.setSpeed(0, 2));
    CHECK(b.setSpeed(1, 2));
    Vec2 a0 = F(b, 0).pos, e0 = F(b, 1).pos;
    CHECK(b.setDestination(0, e0));
    CHECK(b.setDestination(1, a0));
    b.tick();  // 2 + 2 近づくと R-2 になる → 両方が元の位置へ
    CHECK(near(F(b, 0).pos.x, a0.x) && near(F(b, 0).pos.y, a0.y));
    CHECK(near(F(b, 1).pos.x, e0.x) && near(F(b, 1).pos.y, e0.y));
    CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= r);
    for (int i = 0; i < 10; ++i) {
        b.tick();
        CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= r - kEps22);
        CHECK(near(F(b, 0).pos.x, a0.x) && near(F(b, 1).pos.x, e0.x));  // ずっと止まったまま
    }
}

TEST(rev22_equal_speed_stops_even_if_only_one_moves) {
    // 同速でも片方だけが動いて円に入るなら、両方が移動前の位置に戻る（動いた側も止まる）。
    Battle b(moverConfig());
    double r = R(b);
    place(b, r + 2.0 * kSpeedScale);
    CHECK(b.setSpeed(0, 3));
    CHECK(b.setSpeed(1, 3));
    Vec2 a0 = F(b, 0).pos, e0 = F(b, 1).pos;
    CHECK(b.setDestination(1, a0));
    b.tick();
    CHECK(near(F(b, 0).pos.x, a0.x) && near(F(b, 0).pos.y, a0.y));
    CHECK(near(F(b, 1).pos.x, e0.x) && near(F(b, 1).pos.y, e0.y));
}

TEST(rev22_equal_speed_already_overlapping_are_pushed_half_and_half) {
    Battle b(moverConfig());
    double r = R(b);
    Vec2 p = center();
    CHECK(b.warpFleet(0, p));
    CHECK(b.warpFleet(1, Vec2{p.x + 10.0, p.y}));
    CHECK(b.setSpeed(0, 2));
    CHECK(b.setSpeed(1, 2));
    b.tick();
    CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= r - kEps22);
    CHECK(F(b, 0).pos.x < p.x - 1.0);  // 両方が動く
    CHECK(F(b, 1).pos.x > p.x + 10.0 + 1.0);
    CHECK(near(F(b, 0).pos.y, p.y, kEps22) && near(F(b, 1).pos.y, p.y, kEps22));
    // 半分ずつ: 2 隻の中点は変わらない
    CHECK(near((F(b, 0).pos.x + F(b, 1).pos.x) / 2.0, p.x + 5.0, 1e-6));
}

TEST(rev22_circle_radius_does_not_change_the_contact_distance) {
    Battle b(moverConfig());
    WeaponTuning t = b.tune();
    t.fleetCircleRadius = 150;
    b.setTune(t);
    place(b, 2.0 * kFleetRadius + 2.0 * kSpeedScale);
    setFastTowardSlow(b, 1, 0, 4, 2);
    Vec2 a0 = F(b, 0).pos;
    b.tick();
    CHECK(near(F(b, 0).pos.x, a0.x));
    CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), 40.0, kEps22));
}

TEST(rev22_main_fleets_of_different_players_on_the_same_team_follow_the_same_rule) {
    Battle b(moverConfig(3));  // 味方の主艦隊 id 0, 1, 2（別 player）、敵 id 3..5
    double r = R(b);
    Vec2 p = center();
    CHECK(b.warpFleet(0, p));
    CHECK(b.warpFleet(1, Vec2{p.x + r + 2.0 * kSpeedScale, p.y}));
    CHECK_EQ(F(b, 0).team, F(b, 1).team);
    CHECK(F(b, 0).player != F(b, 1).player);
    CHECK(b.setSpeed(0, 1));
    CHECK(b.setSpeed(1, 3));
    CHECK(b.setDestination(1, p));
    b.tick();
    CHECK(near(F(b, 0).pos.x, p.x) && near(F(b, 0).pos.y, p.y));
    CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), r, kEps22));
}

TEST(rev22_enemy_squadron_is_still_pushed_to_the_edge_of_a_main_fleet_body) {
    Battle b(moverConfig());
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2
    Vec2 c = F(b, 0).pos;
    CHECK(b.warpFleet(2, Vec2{c.x + 10.0, c.y}));
    b.tick();
    CHECK(near(dist(F(b, 2).pos, F(b, 0).pos), kFleetRadius + kSquadRadius, 1e-6));
    CHECK(near(F(b, 0).pos.x, c.x) && near(F(b, 0).pos.y, c.y));  // 主艦隊は動かない
}

TEST(rev22_enemy_main_fleet_is_not_pushed_by_a_squadron_rule_but_stops_at_other_main_edge) {
    // 主艦隊 id 1 が敵分隊を持っていても、主艦隊どうしの規則は変わらない。
    Battle b(moverConfig());
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2（自分の円の中なので動かされない）
    double r = R(b);
    place(b, r + 2.0 * kSpeedScale);
    CHECK(b.setSpeed(0, 1));
    CHECK(b.setSpeed(1, 3));
    Vec2 a0 = F(b, 0).pos;
    CHECK(b.setDestination(1, a0));
    b.tick();
    CHECK(near(F(b, 0).pos.x, a0.x));
    CHECK(near(dist(F(b, 0).pos, F(b, 1).pos), r, kEps22));
}

// ---- ミサイル間隔の差し替え ----

namespace {
// 味方旗艦 id 0（攻撃 100）が、敵分隊 id 2 を撃てる状況（test_cannon.cpp の duelSq と同じ配置）。間隔は最初 0。
Battle missileDuel(int interval) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = interval;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.splitSquadron(1, 1));
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    return withShips(b, 2, 15000);
}
}  // namespace

TEST(rev22_setMissileIntervalTicks_changes_the_cooldown_from_the_next_shot) {
    Battle b = missileDuel(0);
    CHECK(b.splitSquadron(1, 1));  // 当たると分隊 2 は沈むので、間隔明けの目標 id 3
    CHECK(b.warpFleet(3, Vec2{2370.0, 1030.0}));
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    b.setMissileIntervalTicks(60);
    CHECK_EQ(b.snapshot().config.missileIntervalTicks, 60);
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    CHECK(!b.fireMissile(0, 2));
    for (int i = 0; i < 60; ++i) b.tick();
    CHECK(b.fireMissile(0, 3));
    CHECK_EQ(F(b, 0).missileCooldown, 60);
}

TEST(rev22_setMissileIntervalTicks_to_a_shorter_value) {
    Battle b = missileDuel(60);
    b.setMissileIntervalTicks(10);
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(F(b, 0).missileCooldown, 10);
    for (int i = 0; i < 10; ++i) b.tick();
    CHECK(b.fireMissile(0, 2));
}

TEST(rev22_setMissileIntervalTicks_zero_means_no_interval) {
    Battle b = missileDuel(60);
    b.setMissileIntervalTicks(0);
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    CHECK(b.fireMissile(0, 2));
    CHECK(b.fireMissile(0, 2));
}
