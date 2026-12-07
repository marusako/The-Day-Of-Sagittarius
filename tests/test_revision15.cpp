// 段階 41（修正 15）: 武装の対象制限・射程 9 マス・迎撃・複数ロックオン。仕様は docs/plans/26-revision15.md の「1. core」。
// レーザーは旗艦だけ、ミサイルは分隊だけを撃つ。射程はどちらも 900。自分側の艦隊円の中の分隊を狙うミサイルは消える。
#include <vector>

#include "core/ai.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
using Ids = std::vector<int>;

// 味方（攻撃 100）と敵（防御 0）。発射間隔なし。
BattleConfig cfg() { return makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}); }

bool noBeams(const Battle& b) {
    for (const Fleet& f : b.fleets())
        if (f.beamTarget != -1) return false;
    return true;
}

// 味方旗艦 id 0 を (2500,1250) に置く。敵旗艦 id 1 は初期位置（2500,1000）の 250 先。
// 敵分隊: id 2 (2600,1200) 距離約 112、id 3 (2700,1100) 距離 250、id 4 (2500,1480) 距離 230。すべて見える。
Battle squadScene() {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // id 2
    CHECK(b.splitSquadron(1, 1));  // id 3
    CHECK(b.splitSquadron(1, 1));  // id 4
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2600.0, 1200.0}));
    CHECK(b.warpFleet(3, Vec2{2700.0, 1100.0}));
    CHECK(b.warpFleet(4, Vec2{2500.0, 1480.0}));
    CHECK(b.warpFleet(1, Vec2{2400.0, 1450.0}));  // 段階 113: 敵旗艦を分隊 2・3 から離す（その視界の円の外にして、迎撃されないようにする）
    for (int id : {1, 2, 3, 4}) CHECK(b.isVisible(0, id));
    return b;
}

// 3 対 3（味方 id 0..2、敵 id 3..5）。味方 id 0 を (4000,4000) に置き、敵旗艦を 3: 距離 200、5: 距離 250、4: 距離 400 に置く。
// 敵 id 4 は味方 id 1 (4000,3500) が見ている。
Battle flagScene() {
    Battle b(makeConfig(3, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.warpFleet(0, Vec2{4000.0, 4000.0}));
    CHECK(b.warpFleet(1, Vec2{4000.0, 3500.0}));
    CHECK(b.warpFleet(3, Vec2{4000.0, 3800.0}));
    CHECK(b.warpFleet(4, Vec2{4000.0, 3600.0}));
    CHECK(b.warpFleet(5, Vec2{4150.0, 4200.0}));
    for (int id : {3, 4, 5}) CHECK(b.isVisible(0, id));
    return b;
}

// 艦隊 id を死亡扱いにした Battle（snapshot 経由）。
Battle withDead(const Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}
}  // namespace

// ---- 定数 ----

TEST(rev15_constants) {
    CHECK(near(kLaserRange, 900.0));
    CHECK(near(kMissileRange, 900.0));
    CHECK(near(kMissileMaxTravel, 910.0));
    CHECK(near(kMissileMaxTravel, kMissileRange + 10.0));
    CHECK(near(kFleetCircleRadius, 100.0));
}

// ---- 射程の境界 ----

TEST(rev15_laser_range_boundary_900) {
    for (double d : {900.0, 901.0}) {
        Battle b(cfg());
        CHECK(b.splitSquadron(0, 1));  // id 2 が視界を作る
        CHECK(b.warpFleet(0, Vec2{2500.0, 1000.0 + d}));
        CHECK(b.warpFleet(2, Vec2{2500.0, 1250.0}));
        CHECK(b.isVisible(0, 1));
        if (d <= 900.0) {
            CHECK(b.fireCannon(0, 1));
            CHECK_EQ(F(b, 0).beamTarget, 1);
        } else {
            CHECK(!b.fireCannon(0, 1));
            CHECK(noBeams(b));
            CHECK_EQ(F(b, 0).beamCarry, 0);
        }
    }
}

TEST(rev15_missile_range_boundary_900_at_squad) {
    for (double d : {900.0, 901.0}) {
        Battle b(cfg());
        CHECK(b.splitSquadron(0, 1));  // id 2（味方分隊。視界を作る）
        CHECK(b.splitSquadron(1, 1));  // id 3（敵分隊）
        CHECK(b.warpFleet(3, Vec2{2500.0, 1300.0}));
        CHECK(b.warpFleet(2, Vec2{2500.0, 1500.0}));
        CHECK(b.warpFleet(0, Vec2{2500.0, 1300.0 + d}));
        CHECK(b.isVisible(0, 3));
        const size_t m0 = b.missiles().size();
        if (d <= 900.0) {
            CHECK(b.fireMissile(0, 3));
            CHECK_EQ(b.missiles().size(), m0 + 1);
            CHECK_EQ(aliveMissiles(b), 1);
        } else {
            CHECK(!b.fireMissile(0, 3));
            CHECK_EQ(b.missiles().size(), m0);
            CHECK_EQ(aliveMissiles(b), 0);
        }
    }
}

// ---- 対象の種類の制限 ----

TEST(rev15_fireCannon_fails_at_squadron_and_changes_nothing) {
    Battle b = squadScene();
    for (int sq : {2, 3, 4}) {
        CHECK(!b.fireCannon(0, sq));
        CHECK(noBeams(b));
        CHECK_EQ(F(b, 0).beamCarry, 0);
    }
    for (const Fleet& f : b.fleets())
        if (f.index >= 2) CHECK_EQ(f.ships, 1);  // 何も変わっていない
}

TEST(rev15_fireCannon_succeeds_at_flagship_even_with_squadrons_around) {
    Battle b = squadScene();
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(F(b, 0).beamCarry, 0);  // つないだだけ（ダメージは次の tick から）
}

TEST(rev15_fireMissile_fails_at_flagship_and_changes_nothing) {
    Battle b = squadScene();
    const size_t m0 = b.missiles().size();
    CHECK(!b.fireMissile(0, 1));
    CHECK_EQ(b.missiles().size(), m0);
    CHECK_EQ(b.missiles().size(), 0u);
}

TEST(rev15_fireMissile_succeeds_at_squadron) {
    Battle b = squadScene();
    const size_t m0 = b.missiles().size();
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(b.missiles().size(), m0 + 1);
    CHECK_EQ(b.missiles().size(), 1u);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK(b.missiles().back().alive);
}

// ---- inOwnFleetCircle（段階 50 から半径は自軍旗艦の視界半径）----

TEST(rev15_inOwnFleetCircle_enemy_squad_boundary_sight_inclusive) {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // id 2
    Vec2 e = F(b, 1).pos;
    const double r = b.searchRadiusOf(1);
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + r}));
    CHECK(b.inOwnFleetCircle(2));
    CHECK(b.warpFleet(2, Vec2{e.x + r, e.y}));
    CHECK(b.inOwnFleetCircle(2));
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 50.0}));
    CHECK(b.inOwnFleetCircle(2));
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + r + 1.0}));
    CHECK(!b.inOwnFleetCircle(2));
    CHECK(b.warpFleet(2, Vec2{e.x - r - 100.0, e.y}));
    CHECK(!b.inOwnFleetCircle(2));
}

TEST(rev15_inOwnFleetCircle_ally_squad_uses_ally_flagship) {
    Battle b(cfg());
    CHECK(b.splitSquadron(0, 1));  // id 2
    Vec2 a = F(b, 0).pos;
    const double r = b.searchRadiusOf(0);
    CHECK(b.warpFleet(2, Vec2{a.x, a.y - r}));
    CHECK(b.inOwnFleetCircle(2));
    CHECK(b.warpFleet(2, Vec2{a.x, a.y - r - 1.0}));
    CHECK(!b.inOwnFleetCircle(2));
    // 敵の旗艦の円の中でも、自分側ではないので false。
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 50.0}));
    CHECK(!b.inOwnFleetCircle(2));
}

TEST(rev15_inOwnFleetCircle_false_for_invalid_ids_and_dead_parent) {
    Battle b(cfg());
    CHECK(!b.inOwnFleetCircle(-1));
    CHECK(!b.inOwnFleetCircle(99));
    CHECK(b.splitSquadron(1, 1));  // id 2
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 50.0}));
    CHECK(b.inOwnFleetCircle(2));
    Battle r = withDead(b, 1);  // 敵旗艦が死んでいる
    CHECK(!r.inOwnFleetCircle(2));
}

// ---- 迎撃（moveMissiles の先頭）----

TEST(rev15_missile_at_squad_inside_enemy_fleet_circle_is_removed_at_the_circle_edge) {
    // 段階 139c: 迎撃は「ミサイルが敵旗艦の艦隊円（既定 100）に入った tick」。撃った直後には消えず、円の縁で消える。
    for (double off : {80.0, 50.0}) {
        Battle b(cfg());
        CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
        Vec2 e = F(b, 1).pos;
        CHECK(b.warpFleet(0, Vec2{e.x, e.y + 250.0}));
        CHECK(b.warpFleet(2, Vec2{e.x, e.y + off}));
        CHECK(b.fireMissile(0, 2));
        CHECK_EQ(aliveMissiles(b), 1);
        b.tick();
        CHECK_EQ(aliveMissiles(b), 1);  // まだ円の外を飛んでいる
        runSeconds(b, 3.0);
        CHECK_EQ(aliveMissiles(b), 0);
        CHECK_EQ(F(b, 2).ships, 1);
        CHECK(F(b, 2).alive);
    }
}

TEST(rev15_missile_at_squad_outside_circle_keeps_flying_and_hits) {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{e.x, e.y + b.searchRadiusOf(1) + 150.0}));
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + b.searchRadiusOf(1) + 1.0}));
    CHECK(b.fireMissile(0, 2));
    b.tick();
    CHECK_EQ(aliveMissiles(b), 1);
    runSeconds(b, 3.0);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK(F(b, 2).ships < 1 || !F(b, 2).alive);  // 当たって沈んだ
}

TEST(rev15_intercept_happens_before_reaching_the_squad) {
    // 段階 139c: 円の中の分隊（旗艦から 60）に、円の外（140）から撃つ。円の縁（100）で消えるので、分隊（80 先）には届かない。
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 60.0}));
    CHECK(b.warpFleet(0, Vec2{e.x, e.y + 140.0}));
    CHECK(b.fireMissile(0, 2));
    for (int i = 0; i < 15; ++i) b.tick();
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 2).ships, 1);
    CHECK(F(b, 2).alive);
}

TEST(rev15_missile_in_flight_is_removed_when_it_reaches_the_circle_the_squad_entered) {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{e.x, e.y + 750.0}));
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 600.0}));  // 視界の外
    CHECK(b.fireMissile(0, 2));
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK_EQ(aliveMissiles(b), 1);  // まだ飛んでいる
    CHECK(b.warpFleet(2, Vec2{e.x, e.y + 60.0}));  // 円に入る
    CHECK(b.inOwnFleetCircle(2));
    b.tick();
    CHECK_EQ(aliveMissiles(b), 1);  // 段階 139c: 分隊が円に入っただけでは消えない。ミサイルが円の縁に着いたときに消える
    runSeconds(b, 5.0);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 2).ships, 1);
    CHECK(F(b, 2).alive);
}

TEST(rev15_only_the_missile_that_enters_the_circle_is_removed) {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2（円の中）
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 3（円の外）
    Vec2 e = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{e.x, e.y + 300.0}));
    CHECK(b.warpFleet(2, Vec2{e.x - 60.0, e.y + 60.0}));
    CHECK(b.warpFleet(3, Vec2{e.x + 150.0, e.y + 300.0}));
    CHECK(b.inOwnFleetCircle(2));
    CHECK(!b.inOwnFleetCircle(3));
    CHECK(b.fireMissile(0, 2));
    CHECK(b.fireMissile(0, 3));
    CHECK_EQ(aliveMissiles(b), 2);
    // 段階 139c: 2 へのミサイルは円の縁で消え（分隊は無傷）、3 へのミサイルは円に入らず届いて撃破する。
    runSeconds(b, 3.0);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK(F(b, 2).alive);
    CHECK_EQ(F(b, 2).ships, 1);
    CHECK(!F(b, 3).alive);
}

TEST(rev15_enemy_missile_at_ally_squad_is_removed_by_the_ally_flagship_circle) {
    // 段階 139c: 敵のミサイルも、味方旗艦の艦隊円（既定 100）に入ると消える。円の外の分隊は届いて撃破される。
    BattleConfig c = cfg();
    for (double off : {60.0, 250.0}) {
        Battle b(c);
        CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
        Vec2 a = F(b, 0).pos;
        CHECK(b.warpFleet(2, Vec2{a.x, a.y + off}));
        CHECK(b.warpFleet(1, Vec2{a.x + 400.0, a.y + off}));  // 敵旗艦は味方分隊の真横。ミサイルは横から来る
        CHECK(b.splitSquadron(1, 1));  // 敵の分隊を味方分隊のすぐ横に置き、その視界で味方分隊を見る
        CHECK(b.warpFleet(b.fleets().back().id, Vec2{a.x + 30.0, a.y + off}));
        CHECK(b.isVisible(1, 2));
        CHECK(b.fireMissile(1, 2));
        runSeconds(b, 4.0);
        CHECK_EQ(aliveMissiles(b), 0);
        CHECK_EQ(F(b, 2).alive, off > 100.0 ? false : true);
    }
}

// ---- view: 複数ロックの選び方 ----

TEST(rev15_view_missile_prefers_locked_squad_over_nearest) {
    Battle b = squadScene();
    autoFireFor(b, Ids{}, Ids{0}, Ids{3});
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 3);  // 最寄りは 2 だがロック済みの 3
}

TEST(rev15_view_missile_fires_at_every_locked_squad) {
    // 段階 49: ロックした有効な分隊すべてへ 1 発ずつ（ロックの順）。
    Battle b = squadScene();
    autoFireFor(b, Ids{}, Ids{0}, Ids{3, 4});
    CHECK_EQ(b.missiles().size(), 2u);
    if (b.missiles().size() == 2u) {
        CHECK_EQ(b.missiles()[0].targetFleetId, 3);
        CHECK_EQ(b.missiles()[1].targetFleetId, 4);
    }
    Battle c = squadScene();
    autoFireFor(c, Ids{}, Ids{0}, Ids{4, 3});
    CHECK_EQ(c.missiles().size(), 2u);
    if (c.missiles().size() == 2u) {
        CHECK_EQ(c.missiles()[0].targetFleetId, 4);
        CHECK_EQ(c.missiles()[1].targetFleetId, 3);
    }
}

TEST(rev15_view_missile_empty_lock_uses_nearest_squad) {
    Battle b = squadScene();
    autoFireFor(b, Ids{}, Ids{0}, Ids{});
    CHECK_EQ(b.missiles().front().targetFleetId, 2);  // 旗艦 (250) ではなく最寄りの分隊（約 112）
}

TEST(rev15_view_missile_ignores_flagship_in_lock_and_falls_back_to_squad) {
    Battle b = squadScene();
    autoFireFor(b, Ids{}, Ids{0}, Ids{1});
    CHECK_EQ(aliveMissiles(b), 3);  // 段階 139c: ロックなしは射程内の見える敵分隊すべて（旗艦の円の中の分隊 2 も外さない）
    CHECK_EQ(b.missiles().front().targetFleetId, 2);
}

TEST(rev15_view_missile_lock_with_flagship_and_squad_picks_the_squad) {
    Battle b = squadScene();
    autoFireFor(b, Ids{}, Ids{0}, Ids{1, 3});
    CHECK_EQ(b.missiles().back().targetFleetId, 3);
}

TEST(rev15_view_missile_invalid_lock_ids_fall_back) {
    Battle b = squadScene();
    autoFireFor(b, Ids{}, Ids{0}, Ids{-1, 99, 0});  // 無効・存在しない・味方自身
    CHECK_EQ(b.missiles().front().targetFleetId, 2);
}

TEST(rev15_view_missile_never_targets_flagship_when_only_flagship_is_visible) {
    Battle b(cfg());
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.isVisible(0, 1));
    const size_t m0 = b.missiles().size();
    autoFireFor(b, Ids{}, Ids{0}, Ids{1});
    autoFireFor(b, Ids{}, Ids{0}, Ids{});
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(b.missiles().size(), m0);
}

TEST(rev15_view_laser_ignores_squad_in_lock_and_nearest_squad) {
    Battle b = squadScene();
    autoFireFor(b, Ids{0}, Ids{}, Ids{2});
    CHECK_EQ(F(b, 0).beamTarget, 1);  // 最寄りは分隊でも、レーザーは旗艦だけ
    Battle c = squadScene();
    autoFireFor(c, Ids{0}, Ids{}, Ids{});
    CHECK_EQ(F(c, 0).beamTarget, 1);
    CHECK_EQ(aliveMissiles(c), 0);
}

TEST(rev15_view_laser_never_fires_when_only_squadrons_are_visible) {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 5000.0}));  // 敵旗艦は見えない
    CHECK(b.warpFleet(2, Vec2{2500.0, 4800.0}));
    CHECK(b.isVisible(0, 2));
    CHECK(!b.isVisible(0, 1));
    autoFireFor(b, Ids{0}, Ids{}, Ids{2});
    autoFireFor(b, Ids{0}, Ids{}, Ids{});
    CHECK(noBeams(b));
    CHECK_EQ(F(b, 0).beamCarry, 0);
}

TEST(rev15_view_laser_prefers_locked_flagship_over_nearest) {
    Battle b = flagScene();
    autoFireFor(b, Ids{0}, Ids{}, Ids{4});
    CHECK_EQ(F(b, 0).beamTarget, 4);  // 最寄りは 3 だがロック済みの 4
}

TEST(rev15_view_laser_picks_nearest_among_locked_flagships) {
    Battle b = flagScene();
    autoFireFor(b, Ids{0}, Ids{}, Ids{4, 5});
    CHECK_EQ(F(b, 0).beamTarget, 5);  // 距離 250 < 400
    Battle c = flagScene();
    autoFireFor(c, Ids{0}, Ids{}, Ids{});
    CHECK_EQ(F(c, 0).beamTarget, 3);  // ロック無しは最寄り（200）
}

TEST(rev15_view_laser_locked_but_out_of_range_falls_back_to_nearest_in_range) {
    Battle b = flagScene();
    CHECK(b.warpFleet(4, Vec2{4000.0, 5900.0}));  // 味方 id 0 から 1900（射程外）
    CHECK(b.warpFleet(1, Vec2{4000.0, 5800.0}));  // 味方 id 1 が見ている
    CHECK(b.isVisible(0, 4));
    autoFireFor(b, Ids{0}, Ids{}, Ids{4});
    CHECK_EQ(F(b, 0).beamTarget, 3);
}

TEST(rev15_view_orderCannon_uses_locks_flagships_only) {
    Battle b = flagScene();
    CHECK(orderCannon(b, 0, Ids{4, 5}));
    CHECK_EQ(F(b, 0).beamTarget, 5);
    Battle c = flagScene();
    CHECK(orderCannon(c, 0, Ids{}));
    CHECK_EQ(F(c, 0).beamTarget, 3);
    Battle d = squadScene();
    CHECK(orderCannon(d, 0, Ids{2}));  // 分隊のロックは無視して旗艦へ
    CHECK_EQ(F(d, 0).beamTarget, 1);
}

TEST(rev15_view_orderCannon_fails_when_only_squadron_is_visible) {
    Battle b(cfg());
    CHECK(b.splitSquadron(1, 1));
    CHECK(b.warpFleet(0, Vec2{2500.0, 5000.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 4800.0}));
    CHECK(!orderCannon(b, 0, Ids{2}));
    CHECK(!orderCannon(b, 0, Ids{}));
    CHECK(noBeams(b));
}

TEST(rev15_view_orderCannonFor_passes_locks_to_each_fleet) {
    Battle b = flagScene();
    orderCannonFor(b, Ids{0, 1}, Ids{4});
    CHECK_EQ(F(b, 0).beamTarget, 4);
    CHECK_EQ(F(b, 1).beamTarget, 4);  // 味方 id 1 (4000,3500) からも 4 (4000,3600) が射程内
}

TEST(rev15_view_orderTorpidAt_uses_locks_squads_only) {
    Battle b = squadScene();
    CHECK(orderTorpidAt(b, 0, Ids{3, 4}));
    CHECK_EQ(b.missiles().back().targetFleetId, 4);
    Battle c = squadScene();
    CHECK(orderTorpidAt(c, 0, Ids{}));
    CHECK_EQ(c.missiles().front().targetFleetId, 2);  // 段階 108: ロックなしは最寄りの 2 分隊（2、次に 3）
    Battle d = squadScene();
    CHECK(orderTorpidAt(d, 0, Ids{1}));  // 旗艦のロックは無視して最寄りの分隊へ
    CHECK_EQ(d.missiles().front().targetFleetId, 2);
}

TEST(rev15_view_orderTorpidAt_fails_when_only_flagship_is_visible) {
    Battle b(cfg());
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    const size_t m0 = b.missiles().size();
    CHECK(!orderTorpidAt(b, 0, Ids{1}));
    CHECK(!orderTorpidAt(b, 0, Ids{}));
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(b.missiles().size(), m0);
}

TEST(rev15_view_orderTorpid_without_lock_targets_nearest_squad_not_flagship) {
    Battle b = squadScene();
    CHECK(orderTorpid(b, 0));
    CHECK_EQ(b.missiles().front().targetFleetId, 2);
    Battle c(cfg());
    CHECK(c.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(!orderTorpid(c, 0));
}

// ---- AI ----

namespace {
// CPU の判断を 1 回（tick 0 の 1v1。動くのは敵だけ）。
void cpuStep(Battle& b) { AiRunner(SetupConfig{}).update(b); }
}  // namespace

TEST(rev15_ai_fires_laser_at_flagship_but_no_missile) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    const size_t m1 = b.missiles().size();
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, 0);   // レーザーは旗艦へ
    CHECK_EQ(aliveMissiles(b), 0);     // ミサイルは分隊にしか撃たない
    CHECK_EQ(b.missiles().size(), m1);
}

TEST(rev15_ai_fires_missile_at_visible_squad_only_and_laser_at_flagship) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2600.0, 1100.0}));  // 味方旗艦から約 180（艦隊円の外）、敵旗艦から約 141
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, 0);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    for (const Missile& m : b.missiles())
        if (m.team == 1) CHECK(m.targetFleetId != 0);
}

TEST(rev15_ai_laser_does_not_fire_at_squad_when_flagship_is_not_visible) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
    CHECK(b.warpFleet(2, Vec2{2500.0, 1150.0}));  // 味方旗艦は遠く（初期位置）に残る
    CHECK(!b.isVisible(1, 0));
    CHECK(b.isVisible(1, 2));
    cpuStep(b);
    CHECK_EQ(F(b, 1).beamTarget, -1);
    CHECK_EQ(F(b, 1).beamCarry, 0);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(rev15_runAutoFire_does_not_shoot_flagship_with_missiles) {
    Battle b(cfg());
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    const size_t m0 = b.missiles().size();
    runAutoFire(b, 0, 1);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(b.missiles().size(), m0);
    Battle c = squadScene();
    runAutoFire(c, 0, 1);
    CHECK_EQ(aliveMissiles(c), 1);
    CHECK(c.missiles().back().targetFleetId >= 2);
}
