// 段階 139c: TORPID の迎撃を「ミサイルが、撃った側から見た敵の生きている旗艦の艦隊円に入ったら」に変える。
// 仕様は docs/plans/68-online.md の「段階 139c」。艦隊円の半径は tune().fleetCircleRadius（境界を含む）。
// 撃った側の旗艦の円・死んだ旗艦の円・分隊の円では消えない。迎撃は BattleEventType::MissileIntercepted（pos = 消えた位置）で知らせる。
// 目標に届いて当たる tick は、迎撃より先（当たった場合は迎撃されない）。そのため境界ぎりぎりの置き方は避け、円の縁から数 tick 分の余裕を取る。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

constexpr int kCircle = 150;                                  // 艦隊円の半径（ゲームの既定と同じ）
constexpr double kStep = 200.0 / kTicksPerSec;                // ミサイルの 1 tick の進み（missileSpeed 既定 200）
const Vec2 kE{2500.0, 3000.0};                                // 敵旗艦（1 対 1）

BattleConfig cfg67(int sight = 200) {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune.fleetCircleRadius = kCircle;
    c.tune.fleetSearchRadius = sight;
    c.tune.squadSearchRadius = 150;
    return c;
}

Vec2 at(Vec2 p, double dx, double dy) { return Vec2{p.x + dx, p.y + dy}; }

struct Scene {
    Battle b;
    int target = -1;    // 狙われる敵分隊の id
    int observer = -1;  // 味方分隊（敵分隊を視界に入れる係。ミサイルの通り道から外す）
    explicit Scene(const BattleConfig& c) : b(c) {}
};

// 1 対 1。敵旗艦 id 1 は kE、味方旗艦 id 0 は kE から (0, shooterDy)。敵分隊（id 2）は kE から (0, targetDy)、
// 味方の見張り分隊（id 3）は敵分隊のすぐ横。ミサイルは味方旗艦から敵分隊へ、y 軸に沿って飛ぶ。
void build(Scene& s, double shooterDy, double targetDy) {
    Battle& b = s.b;
    CHECK(b.warpFleet(1, kE));
    CHECK(b.splitSquadron(1, 1));
    s.target = b.fleets().back().id;
    CHECK(b.splitSquadron(0, 1));
    s.observer = b.fleets().back().id;
    CHECK(b.warpFleet(s.target, at(kE, 0.0, targetDy)));
    CHECK(b.warpFleet(s.observer, at(kE, 100.0, targetDy)));
    CHECK(b.warpFleet(0, at(kE, 0.0, shooterDy)));
    CHECK(b.isVisible(0, s.target));
}

int countEvents(const std::vector<BattleEvent>& ev, BattleEventType t) {
    int n = 0;
    for (const BattleEvent& e : ev)
        if (e.type == t) ++n;
    return n;
}

const BattleEvent* firstEvent(const std::vector<BattleEvent>& ev, BattleEventType t) {
    for (const BattleEvent& e : ev)
        if (e.type == t) return &e;
    return nullptr;
}

// ミサイルが全部なくなるまで進める（最大 limit tick）。
void runUntilNoMissile(Battle& b, int limit = 30 * kTicksPerSec) {
    for (int i = 0; i < limit && aliveMissiles(b) > 0; ++i) b.tick();
}

// 艦隊 id を撃破済みにした Battle（snapshot 経由）。
Battle withDead(const Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

}  // namespace

// ---- 1. 敵旗艦の艦隊円に入ったら消える ----

TEST(rev67_missile_entering_enemy_fleet_circle_is_intercepted_there) {
    Scene s(cfg67());
    build(s, 400.0, -400.0);  // 味方旗艦 - 敵旗艦 - 敵分隊 が一直線。ミサイルは敵旗艦の真上を通る
    Battle& b = s.b;
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, s.target));
    CHECK_EQ(aliveMissiles(b), 1);
    (void)b.takeEvents();
    const int shipsBefore = F(b, s.target).ships;
    bool gone = false;
    std::vector<BattleEvent> all;
    for (int i = 0; i < 20 * kTicksPerSec && !gone; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
        gone = aliveMissiles(b) == 0;
    }
    CHECK(gone);
    CHECK_EQ(countEvents(all, BattleEventType::MissileIntercepted), 1);
    const BattleEvent* ev = firstEvent(all, BattleEventType::MissileIntercepted);
    CHECK(ev != nullptr);
    if (ev) {
        CHECK_EQ(ev->team, 0);
        CHECK_EQ(ev->fleetId, 1);
        CHECK(dist(ev->pos, kE) <= kCircle);
        CHECK(dist(ev->pos, kE) >= kCircle - kStep - 1e-6);  // 円に入った最初の tick（縁のすぐ内側）
    }
    CHECK_EQ(countEvents(all, BattleEventType::Destroyed), 0);
    CHECK(F(b, s.target).alive);
    CHECK_EQ(F(b, s.target).ships, shipsBefore);
    CHECK_EQ(F(b, s.target).relaunchAt, 0);
}

// ---- 2. 円に入らない経路は今までどおり撃破 ----

TEST(rev67_missile_that_never_enters_a_circle_still_destroys_the_squad) {
    Scene s(cfg67());
    build(s, 400.0, 1000.0);  // 敵旗艦から遠ざかる向きに撃つ
    Battle& b = s.b;
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, s.target));
    runUntilNoMissile(b);
    CHECK_EQ(aliveMissiles(b), 0);
    const std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 0);
    CHECK_EQ(countEvents(ev, BattleEventType::Destroyed), 1);
    CHECK(!F(b, s.target).alive);
    CHECK(F(b, s.target).relaunchAt > 0);
}

// ---- 3. 自分の旗艦の円の外・視界円の中は守られない ----

TEST(rev67_squad_between_fleet_circle_and_sight_circle_is_destroyed) {
    for (double off : {160.0, 200.0}) {  // 150 < d <= 200
        Scene s(cfg67(200));
        build(s, 600.0, off);
        Battle& b = s.b;
        CHECK(b.inOwnFleetCircle(s.target));  // 旧仕様ではここで迎撃されていた（視界円の中）
        (void)b.takeEvents();
        CHECK(b.fireMissile(0, s.target));
        runUntilNoMissile(b);
        CHECK_EQ(aliveMissiles(b), 0);
        const std::vector<BattleEvent> ev = b.takeEvents();
        CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 0);
        CHECK(!F(b, s.target).alive);
        CHECK(F(b, s.target).relaunchAt > 0);
    }
}

// ---- 4. 自分の旗艦の艦隊円の中の分隊を狙うと、円の縁で消える ----

TEST(rev67_missile_aimed_at_squad_inside_its_fleet_circle_is_removed_at_the_edge) {
    Scene s(cfg67());
    build(s, 600.0, 100.0);  // 分隊は旗艦から 100（円の内側 50）
    Battle& b = s.b;
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, s.target));
    std::vector<BattleEvent> all;
    for (int i = 0; i < 20 * kTicksPerSec && aliveMissiles(b) > 0; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
    }
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(countEvents(all, BattleEventType::MissileIntercepted), 1);
    const BattleEvent* ev = firstEvent(all, BattleEventType::MissileIntercepted);
    CHECK(ev != nullptr);
    if (ev) {
        CHECK_EQ(ev->fleetId, 1);
        CHECK(dist(ev->pos, kE) <= kCircle);
        CHECK(dist(ev->pos, kE) >= kCircle - kStep - 1e-6);
    }
    CHECK(F(b, s.target).alive);
    CHECK_EQ(F(b, s.target).ships, 1);
}

// ---- 5. どの円で消えるか ----

TEST(rev67_own_flagship_circle_and_squad_circles_do_not_intercept) {
    // 味方旗艦（id 0）から発射 = 自分の旗艦の円の中から飛び出す。道の途中に別の敵分隊がいても消えない。
    BattleConfig c = cfg67();
    Battle b(c);
    CHECK(b.warpFleet(1, Vec2{2500.0, 1500.0}));
    CHECK(b.splitSquadron(1, 2));
    const int target = b.fleets().back().id;
    const int inTheWay = target - 1;  // 敵分隊（道の途中。分隊の円では消えない）
    CHECK(b.splitSquadron(0, 1));
    const int observer = b.fleets().back().id;
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(inTheWay, Vec2{2500.0, 3300.0}));
    CHECK(b.warpFleet(target, Vec2{2500.0, 3800.0}));
    CHECK(b.warpFleet(observer, Vec2{2600.0, 3800.0}));
    CHECK(b.isVisible(0, target));
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, target));
    runUntilNoMissile(b);
    const std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 0);
    CHECK(!F(b, target).alive);
    CHECK(F(b, inTheWay).alive);
    CHECK_EQ(F(b, inTheWay).ships, 1);
}

TEST(rev67_dead_flagship_circle_does_not_intercept) {
    // 3 対 3（味方 id 0..2、敵 id 3..5）。敵旗艦 id 4 は撃破済みで、その円の中を通っても消えない。
    BattleConfig c = makeConfig(3, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune.fleetCircleRadius = kCircle;
    c.tune.fleetSearchRadius = 200;
    c.tune.squadSearchRadius = 150;
    Battle b(c);
    CHECK(b.warpFleet(3, Vec2{1000.0, 12000.0}));
    CHECK(b.warpFleet(5, Vec2{7000.0, 12000.0}));
    CHECK(b.warpFleet(4, Vec2{4000.0, 4000.0}));
    CHECK(b.splitSquadron(3, 1));
    const int target = b.fleets().back().id;  // 敵分隊（親は敵旗艦 id 3）
    CHECK(b.splitSquadron(0, 1));
    const int observer = b.fleets().back().id;
    CHECK(b.warpFleet(target, Vec2{4000.0, 3700.0}));
    CHECK(b.warpFleet(observer, Vec2{4100.0, 3700.0}));
    CHECK(b.warpFleet(0, Vec2{4000.0, 4500.0}));
    CHECK(b.warpFleet(1, Vec2{500.0, 500.0}));
    CHECK(b.warpFleet(2, Vec2{1500.0, 500.0}));
    CHECK(b.isVisible(0, target));
    Battle dead = withDead(b, 4);
    CHECK(!F(dead, 4).alive);
    (void)dead.takeEvents();
    CHECK(dead.fireMissile(0, target));
    runUntilNoMissile(dead);
    const std::vector<BattleEvent> ev = dead.takeEvents();
    CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 0);
    CHECK(!F(dead, target).alive);  // 撃破された
    // 比べるために、同じ場面で旗艦 4 が生きていれば消える
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, target));
    runUntilNoMissile(b);
    CHECK_EQ(countEvents(b.takeEvents(), BattleEventType::MissileIntercepted), 1);
    CHECK(F(b, target).alive);
}

TEST(rev67_any_enemy_flagship_circle_intercepts_not_only_the_targets_parent) {
    // 3 対 3。狙う敵分隊の親は敵旗艦 id 3。道の途中にいる別の敵旗艦 id 4 の円で消える。
    BattleConfig c = makeConfig(3, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune.fleetCircleRadius = kCircle;
    c.tune.fleetSearchRadius = 200;
    c.tune.squadSearchRadius = 150;
    Battle b(c);
    CHECK(b.warpFleet(3, Vec2{1000.0, 12000.0}));
    CHECK(b.warpFleet(5, Vec2{7000.0, 12000.0}));
    CHECK(b.warpFleet(4, Vec2{4000.0, 4000.0}));
    CHECK(b.splitSquadron(3, 1));
    const int target = b.fleets().back().id;
    CHECK(b.splitSquadron(0, 1));
    const int observer = b.fleets().back().id;
    CHECK(b.warpFleet(target, Vec2{4000.0, 3700.0}));
    CHECK(b.warpFleet(observer, Vec2{4100.0, 3700.0}));
    CHECK(b.warpFleet(0, Vec2{4000.0, 4500.0}));
    CHECK(b.warpFleet(1, Vec2{500.0, 500.0}));
    CHECK(b.warpFleet(2, Vec2{1500.0, 500.0}));
    CHECK(b.isVisible(0, target));
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, target));
    runUntilNoMissile(b);
    const std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 1);
    const BattleEvent* e = firstEvent(ev, BattleEventType::MissileIntercepted);
    CHECK(e != nullptr);
    if (e) {
        CHECK_EQ(e->team, 0);
        CHECK_EQ(e->fleetId, 4);
        CHECK(dist(e->pos, Vec2{4000.0, 4000.0}) <= kCircle);
    }
    CHECK(F(b, target).alive);
    CHECK_EQ(F(b, target).ships, 1);
}

TEST(rev67_enemy_missile_is_intercepted_by_the_ally_flagship_circle) {
    // 逆向き（敵が味方の分隊を撃つ）でも同じ。味方旗艦の円に入ると消える。
    BattleConfig c = cfg67();
    Battle b(c);
    const Vec2 a = F(b, 0).pos;
    CHECK(b.splitSquadron(0, 1));
    const int sq = b.fleets().back().id;
    CHECK(b.splitSquadron(1, 1));
    const int watcher = b.fleets().back().id;
    CHECK(b.warpFleet(sq, at(a, 0.0, 60.0)));
    CHECK(b.warpFleet(1, at(a, 400.0, 60.0)));
    CHECK(b.warpFleet(watcher, at(a, 30.0, 60.0)));
    CHECK(b.isVisible(1, sq));
    (void)b.takeEvents();
    CHECK(b.fireMissile(1, sq));
    runUntilNoMissile(b);
    const std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 1);
    const BattleEvent* e = firstEvent(ev, BattleEventType::MissileIntercepted);
    CHECK(e != nullptr);
    if (e) {
        CHECK_EQ(e->team, 1);   // 撃った側
        CHECK_EQ(e->fleetId, 0);  // 迎撃した旗艦
        CHECK(dist(e->pos, a) <= kCircle);
    }
    CHECK(F(b, sq).alive);
}

// ---- 6. 撃った時点で円の中なら最初の tick で消える ----

TEST(rev67_missile_fired_from_inside_the_enemy_circle_is_removed_on_the_first_tick) {
    Scene s(cfg67());
    build(s, 100.0, 400.0);  // 味方旗艦は敵旗艦から 100（円の中）。分隊は遠ざかる向き
    Battle& b = s.b;
    (void)b.takeEvents();
    CHECK(b.fireMissile(0, s.target));
    CHECK_EQ(aliveMissiles(b), 1);
    b.tick();
    CHECK_EQ(aliveMissiles(b), 0);
    const std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(countEvents(ev, BattleEventType::MissileIntercepted), 1);
    const BattleEvent* e = firstEvent(ev, BattleEventType::MissileIntercepted);
    CHECK(e != nullptr);
    if (e) {
        CHECK_EQ(e->team, 0);
        CHECK_EQ(e->fleetId, 1);
        CHECK(dist(e->pos, kE) <= kCircle);
    }
    CHECK(F(b, s.target).alive);
    CHECK_EQ(F(b, s.target).ships, 1);
}

// ---- 7. orderTorpidAt は円の中の敵分隊も撃つ ----

namespace {
// 味方旗艦 id 0 は敵旗艦 id 1 から 300。敵分隊 id 2 は敵旗艦の円の中（100）、敵分隊 id 3 は円の外（約 424）。視界は 400 に広げる。
Battle torpidScene() {
    BattleConfig c = cfg67(400);
    Battle b(c);
    CHECK(b.warpFleet(1, kE));
    CHECK(b.splitSquadron(1, 2));  // 敵分隊 id 2, 3
    CHECK(b.warpFleet(2, at(kE, 0.0, 100.0)));
    CHECK(b.warpFleet(3, at(kE, 300.0, 300.0)));
    CHECK(b.warpFleet(0, at(kE, 0.0, 300.0)));
    CHECK(b.isVisible(0, 2) && b.isVisible(0, 3));
    return b;
}
}  // namespace

TEST(rev67_unlocked_torpid_also_fires_at_squads_inside_their_fleet_circle) {
    Battle b = torpidScene();
    CHECK(dist(F(b, 2).pos, F(b, 1).pos) <= b.tune().fleetCircleRadius);
    CHECK(dist(F(b, 3).pos, F(b, 1).pos) > b.tune().fleetCircleRadius);
    const int left = F(b, 0).torpidLeft;
    CHECK(left >= 2);
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(b), 2);
    bool to2 = false, to3 = false;
    for (const Missile& m : b.missiles()) {
        if (m.targetFleetId == 2) to2 = true;
        if (m.targetFleetId == 3) to3 = true;
    }
    CHECK(to2);
    CHECK(to3);
    CHECK_EQ(F(b, 0).torpidLeft, left - 1);  // 1 発動 = 1 回
}

TEST(rev67_torpid_with_only_a_squad_inside_the_circle_still_fires) {
    Battle b = torpidScene();
    BattleSnapshot s = b.snapshot();
    s.fleets[3].alive = false;
    s.fleets[3].ships = 0;
    Battle d(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, d));
    const int left = F(d, 0).torpidLeft;
    CHECK(orderTorpidAt(d, 0, std::vector<int>{}));
    CHECK_EQ(aliveMissiles(d), 1);
    CHECK(!d.missiles().empty());
    if (!d.missiles().empty()) CHECK_EQ(d.missiles().back().targetFleetId, 2);
    CHECK_EQ(F(d, 0).torpidLeft, left - 1);
}

TEST(rev67_locked_squad_is_still_preferred_over_the_automatic_choice) {
    Battle b = torpidScene();
    CHECK(orderTorpidAt(b, 0, std::vector<int>{3}));
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK(!b.missiles().empty());
    if (!b.missiles().empty()) CHECK_EQ(b.missiles().back().targetFleetId, 3);
}

TEST(rev67_intercepted_volley_does_not_give_back_the_torpid_count) {
    Battle b = torpidScene();
    const int left = F(b, 0).torpidLeft;
    CHECK(orderTorpidAt(b, 0, std::vector<int>{2}));  // 円の中の分隊だけ（ロック）
    runUntilNoMissile(b);
    CHECK_EQ(F(b, 0).torpidLeft, left - 1);
}

// ---- 8. 決定性 ----

namespace {
Battle mixedScene() {
    Scene s(cfg67());
    build(s, 400.0, -400.0);
    Battle& b = s.b;
    CHECK(b.splitSquadron(1, 1));
    const int second = b.fleets().back().id;
    CHECK(b.warpFleet(second, at(kE, 0.0, 900.0)));  // 円の外へ向かう 2 発目
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(b.fleets().back().id, at(kE, 100.0, 900.0)));  // 2 発目の見張り
    CHECK(b.fireMissile(0, s.target));
    CHECK(b.fireMissile(0, second));
    return s.b;
}

void sameSnapshot(const BattleSnapshot& x, const BattleSnapshot& y) {
    CHECK_EQ(x.tickCount, y.tickCount);
    CHECK_EQ(x.winner, y.winner);
    CHECK_EQ(x.fleets.size(), y.fleets.size());
    CHECK_EQ(x.missiles.size(), y.missiles.size());
    if (x.fleets.size() != y.fleets.size() || x.missiles.size() != y.missiles.size()) return;
    for (size_t i = 0; i < x.fleets.size(); ++i) {
        CHECK_EQ(x.fleets[i].ships, y.fleets[i].ships);
        CHECK_EQ(x.fleets[i].alive, y.fleets[i].alive);
        CHECK_EQ(x.fleets[i].relaunchAt, y.fleets[i].relaunchAt);
        CHECK(x.fleets[i].pos.x == y.fleets[i].pos.x && x.fleets[i].pos.y == y.fleets[i].pos.y);
    }
    for (size_t i = 0; i < x.missiles.size(); ++i) {
        CHECK_EQ(x.missiles[i].alive, y.missiles[i].alive);
        CHECK_EQ(x.missiles[i].targetFleetId, y.missiles[i].targetFleetId);
        CHECK(x.missiles[i].pos.x == y.missiles[i].pos.x && x.missiles[i].pos.y == y.missiles[i].pos.y);
    }
}
}  // namespace

TEST(rev67_interception_is_deterministic) {
    Battle a = mixedScene();
    Battle b = mixedScene();
    int intercepted = 0;
    for (int i = 0; i < 12 * kTicksPerSec; ++i) {
        a.tick();
        b.tick();
        intercepted += countEvents(a.takeEvents(), BattleEventType::MissileIntercepted);
        (void)b.takeEvents();
        if (i % 15 == 0) sameSnapshot(a.snapshot(), b.snapshot());
    }
    sameSnapshot(a.snapshot(), b.snapshot());
    CHECK_EQ(intercepted, 1);  // 場面が「迎撃 1 + 撃破 1」になっていること（比べる意味がある）
}
