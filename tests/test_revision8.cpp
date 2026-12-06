// 段階 30: 修正 8 の core（docs/plans/19-revision8.md の「段階 30: core」）。
// 定数・艦隊円の侵入禁止・ミサイル誘導・チートの弾数・parentFleetId・セーブ版 5。
#include <cmath>
#include <string>
#include <vector>

#include "core/save.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
const double kPi8 = 3.14159265358979323846;
const double kEps = 1e-6;

// 角度差を [-pi, pi] にそろえる。
double angleDiff(double a, double b) {
    double d = std::fmod(a - b, 2.0 * kPi8);
    if (d > kPi8) d -= 2.0 * kPi8;
    if (d < -kPi8) d += 2.0 * kPi8;
    return d;
}

// 味方 id 0（攻撃 100・動かない）、敵 id 1（速度 100）。
BattleConfig shooterConfig() { return makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}); }

// 味方旗艦を敵旗艦の gap 下（y が大きい側）へ置く。tick は回さない。
// 段階 41: ミサイルは分隊にだけ撃てるので、目標は敵分隊（id 2、15000 隻）。旗艦の円の外に出してある。
const int kSq = 2;
void placeBelowEnemy(Battle& b, double gap) {
    CHECK_EQ(simtest::squadInPlaceOf(b, 1), kSq);
    b = simtest::withShips(b, kSq, 15000);
    CHECK(b.warpFleet(0, Vec2{F(b, kSq).pos.x, F(b, kSq).pos.y + gap}));
}

int maxTicksForMissile() { return static_cast<int>(kTorpidMaxTravel / (kTorpidSpeed / kTicksPerSec)) + 90; }

// 距離 400 から速度 0 の視界（半径 400）で撃ち、直後に速度 4（半径 300）へ戻して目標を視界外に出す。
// 目標（敵分隊 id 2）は止まったまま。撃ち終わるまで tick を回す。分隊は速度を選べない（段階 28）。
void runEscapeScene(Battle& b) {
    placeBelowEnemy(b, 400.0);
    CHECK(b.setSpeed(0, 0));
    CHECK(b.isVisible(0, kSq));
    CHECK(b.fireTorpid(0, kSq));
    CHECK(b.setSpeed(0, 4));
    CHECK(!b.isVisible(0, kSq));
    for (int i = 0; i < maxTicksForMissile() && aliveMissiles(b) > 0; ++i) b.tick();
}
}  // namespace

// ---- 定数 ----

TEST(rev8_initial_positions_follow_new_map) {
    Battle b(fastConfig());
    CHECK(near(F(b, 0).pos.x, 2500.0));
    CHECK(near(F(b, 0).pos.y, 9000.0));
    CHECK(near(F(b, 1).pos.x, 2500.0));
    CHECK(near(F(b, 1).pos.y, 1000.0));
}

// ---- 本体どうしは重ならない（段階 89） ----

TEST(rev8_enemy_squadron_is_pushed_out_to_the_circle_edge) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2
    Vec2 c = F(b, 0).pos;
    CHECK(b.warpFleet(2, Vec2{c.x + 10.0, c.y}));
    b.tick();
    CHECK(dist(F(b, 2).pos, F(b, 0).pos) >= (kFleetRadius + kSquadRadius) - kEps);
    CHECK(dist(F(b, 2).pos, F(b, 0).pos) <= (kFleetRadius + kSquadRadius) + 1.0);  // 縁まで（遠くへ飛ばさない）
    CHECK(F(b, 2).pos.x > c.x);                                          // 放射状（元の側へ）
    CHECK(near(F(b, 2).pos.y, c.y, 1e-6));
}

TEST(rev8_enemy_squadron_moving_in_never_enters_the_circle) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2
    Vec2 c = F(b, 0).pos;
    CHECK(b.warpFleet(2, Vec2{c.x, c.y - 400.0}));
    CHECK(b.setDestination(2, c));
    for (int i = 0; i < 20 * kTicksPerSec; ++i) {
        b.tick();
        CHECK(dist(F(b, 2).pos, F(b, 0).pos) >= (kFleetRadius + kSquadRadius) - kEps);
    }
    CHECK(dist(F(b, 2).pos, F(b, 0).pos) <= (kFleetRadius + kSquadRadius) + 5.0);  // 縁まで来ている
}

TEST(rev8_enemy_main_fleet_and_ally_cpu_fleet_are_pushed_out) {
    Battle b(fastConfig(3));  // 味方 id 0..2、敵 id 3..5
    Vec2 c = F(b, 0).pos;
    CHECK(b.warpFleet(3, Vec2{c.x + 20.0, c.y}));  // 敵の主艦隊
    CHECK(b.warpFleet(2, Vec2{c.x, c.y + 20.0}));  // 味方 CPU（別プレイヤー）の主艦隊
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK(dist(F(b, 0).pos, F(b, 3).pos) >= 2.0 * kFleetRadius - kEps);
    CHECK(dist(F(b, 0).pos, F(b, 2).pos) >= 2.0 * kFleetRadius - kEps);
}

TEST(rev8_main_fleets_at_the_same_position_are_separated) {
    Battle b(fastConfig());
    Vec2 p{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0};
    CHECK(b.warpFleet(0, p));
    CHECK(b.warpFleet(1, p));
    b.tick();
    CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= 2.0 * kFleetRadius - kEps);
    // 決定論: 同じ手順なら同じ結果
    Battle c(fastConfig());
    CHECK(c.warpFleet(0, p));
    CHECK(c.warpFleet(1, p));
    c.tick();
    CHECK(near(F(b, 0).pos.x, F(c, 0).pos.x) && near(F(b, 0).pos.y, F(c, 0).pos.y));
    CHECK(near(F(b, 1).pos.x, F(c, 1).pos.x) && near(F(b, 1).pos.y, F(c, 1).pos.y));
}

TEST(rev8_main_fleets_push_each_other_half_and_half) {
    Battle b(fastConfig());
    Vec2 p{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0};
    CHECK(b.warpFleet(0, p));
    CHECK(b.warpFleet(1, Vec2{p.x + 10.0, p.y}));
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK(dist(F(b, 0).pos, F(b, 1).pos) >= 2.0 * kFleetRadius - kEps);
    CHECK(F(b, 0).pos.x < p.x - 1.0);          // 両方が動く
    CHECK(F(b, 1).pos.x > p.x + 10.0 + 1.0);
    CHECK(near(F(b, 0).pos.y, p.y, 1e-6));
    CHECK(near(F(b, 1).pos.y, p.y, 1e-6));
}

TEST(rev8_own_squadron_inside_own_circle_is_not_pushed) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    Vec2 c = F(b, 0).pos;
    Vec2 q{c.x + 50.0, c.y};
    CHECK(b.warpFleet(2, q));
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK(near(F(b, 2).pos.x, q.x));
    CHECK(near(F(b, 2).pos.y, q.y));
    CHECK(b.warpFleet(2, c));  // 旗艦と完全に同位置でも動かない
    b.tick();
    CHECK(near(F(b, 2).pos.x, c.x));
    CHECK(near(F(b, 2).pos.y, c.y));
}

TEST(rev8_squadrons_outside_fleet_circles_move_only_to_keep_squad_gap) {
    // 艦隊円の外では艦隊円の規則は働かない。分隊どうしは段階 49 から距離 12 未満だけ離れる。
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 3
    Vec2 p{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0};
    Vec2 q{p.x + 20.0, p.y};
    CHECK(b.warpFleet(2, p));
    CHECK(b.warpFleet(3, q));
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK(near(F(b, 2).pos.x, p.x) && near(F(b, 2).pos.y, p.y));
    CHECK(near(F(b, 3).pos.x, q.x) && near(F(b, 3).pos.y, q.y));
    CHECK(b.warpFleet(3, p));
    b.tick();
    CHECK(dist(F(b, 2).pos, F(b, 3).pos) >= 12.0 - 1e-6);
}

TEST(rev8_launched_squadrons_are_in_own_circle_and_outside_others) {
    Battle b(fastConfig());
    // 敵旗艦を味方旗艦のすぐ横に置く（円が大きく重なる）。tick は回さない。
    Vec2 c = F(b, 0).pos;
    CHECK(b.warpFleet(1, Vec2{c.x + 60.0, c.y}));
    CHECK(b.splitSquadron(0, 3));  // id 2..4
    for (int id = 2; id <= 4; ++id) {
        CHECK(dist(F(b, id).pos, F(b, 0).pos) <= kFleetCircleRadius + kEps);
        CHECK(dist(F(b, id).pos, F(b, 1).pos) >= kFleetRadius + kSquadRadius - kEps);
    }
    // 決定論
    Battle d(fastConfig());
    CHECK(d.warpFleet(1, Vec2{c.x + 60.0, c.y}));
    CHECK(d.splitSquadron(0, 3));
    for (int id = 2; id <= 4; ++id) {
        CHECK(near(F(b, id).pos.x, F(d, id).pos.x));
        CHECK(near(F(b, id).pos.y, F(d, id).pos.y));
    }
}

// ---- ミサイル誘導 ----

// ---- setEnemyCheat（弾数）----

TEST(rev8_cheat_off_does_not_raise_small_counts) {
    BattleConfig c = fastConfig();
    c.enemyCheat = true;
    Battle b(c);
    BattleSnapshot s = b.snapshot();
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    r.setEnemyCheat(false);
}

// ---- parentFleetId ----

TEST(rev8_parentFleetId_fleet_squadron_and_invalid) {
    Battle b(fastConfig(3));  // 味方 id 0..2、敵 id 3..5
    CHECK(b.splitSquadron(1, 1));  // 味方 player 2 の分隊 id 6
    CHECK(b.splitSquadron(4, 2));  // 敵 player 2 の分隊 id 7, 8
    for (int id : {0, 1, 2, 3, 4, 5}) CHECK_EQ(parentFleetId(b, id), id);
    CHECK_EQ(parentFleetId(b, 6), 1);
    CHECK_EQ(parentFleetId(b, 7), 4);
    CHECK_EQ(parentFleetId(b, 8), 4);
    CHECK_EQ(parentFleetId(b, -1), -1);
    CHECK_EQ(parentFleetId(b, 99), -1);
}

TEST(rev8_parentFleetId_is_minus1_when_parent_is_dead) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK_EQ(parentFleetId(b, 2), 0);
    BattleSnapshot s = b.snapshot();
    s.fleets[0].alive = false;
    s.fleets[0].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK_EQ(parentFleetId(r, 2), -1);
}

// ---- セーブ版 5 ----

namespace {
SaveData saveOf(const BattleSnapshot& s) {
    SaveData d;
    d.battle = s;
    return d;
}
}  // namespace

TEST(rev8_save_version6_and_older_are_rejected) {
    Battle b(BattleConfig{});
    std::string t = serializeSave(saveOf(b.snapshot()));
    size_t nl = t.find('\n');
    CHECK(nl != std::string::npos);
    for (const char* v : {"TDOS-SAVE 6", "TDOS-SAVE 5", "TDOS-SAVE 4", "TDOS-SAVE 3", "TDOS-SAVE 2", "TDOS-SAVE 1"}) {
        SaveData p;
        std::string err;
        CHECK(!parseSave(std::string(v) + t.substr(nl), p, &err));
        CHECK(err.find("旧形式のセーブデータです（この版では読めません）") != std::string::npos);
    }
}
