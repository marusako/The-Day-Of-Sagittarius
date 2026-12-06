// 段階 18: 戦闘イベント（BattleEvent / Battle::takeEvents）。仕様は docs/plans/08-revision4.md の段階 18。
#include <vector>

#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 味方（team 0）は攻撃 100、敵（team 1）は防御 0。味方旗艦 id 0 を敵旗艦 id 1 (1000,400) の 250 下に置く。
Battle duel() {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    return b;
}

// 段階 41: ミサイルは分隊しか撃てない。duel() に敵分隊 id 2 (2630,1030) と味方分隊 id 3 (2630,1220) を足す。
// ミサイルは (0, 2)、(1, 3) で撃つ。
// 分隊は旗艦の視界（段階 50 の安全圏）の中なので、命中まで見るテストは敵旗艦を遠くへ退ける。
Battle duelSq() {
    Battle b = duel();
    CHECK(b.splitSquadron(1, 1));
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    CHECK(b.warpFleet(3, Vec2{2630.0, 1220.0}));
    return b;
}

int countType(const std::vector<BattleEvent>& ev, BattleEventType t) {
    int n = 0;
    for (const BattleEvent& e : ev)
        if (e.type == t) ++n;
    return n;
}

}  // namespace

TEST(events_empty_at_start) {
    Battle b = duel();
    CHECK(b.takeEvents().empty());
}

TEST(events_missile_fired_success) {
    Battle b = duelSq();
    CHECK(b.fireMissile(0, 2));
    std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(ev.size(), 1u);
    if (ev.size() == 1) {
        CHECK(ev[0].type == BattleEventType::MissileFired);
        CHECK_EQ(ev[0].team, 0);
        CHECK_EQ(ev[0].fleetId, 0);
    }
}

TEST(events_missile_fired_by_enemy_has_team1_and_fleet_id) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.enemyCheat = true;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2（旗艦の艦隊円の外）
    CHECK(b.warpFleet(2, Vec2{2630.0, 1220.0}));
    CHECK(b.fireMissile(1, 2));
    std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(ev.size(), 1u);
    if (ev.size() == 1) {
        CHECK(ev[0].type == BattleEventType::MissileFired);
        CHECK_EQ(ev[0].team, 1);
        CHECK_EQ(ev[0].fleetId, 1);
    }
}

TEST(events_missile_fire_failure_adds_nothing) {
    Battle b = duel();
    CHECK(!b.fireMissile(0, 0));    // 自分
    CHECK(!b.fireMissile(0, 99));   // 存在しない
    CHECK(!b.fireMissile(99, 1));
    CHECK(b.takeEvents().empty());
}

TEST(events_missile_fire_blocked_by_interval_adds_nothing) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = 60;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2（旗艦の艦隊円の外）
    CHECK(b.warpFleet(2, Vec2{2630.0, 1030.0}));
    CHECK(b.fireMissile(0, 2));
    CHECK(!b.fireMissile(0, 2));
    CHECK_EQ(b.takeEvents().size(), 1u);
}

TEST(events_cannon_fired_success) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    std::vector<BattleEvent> ev = b.takeEvents();
    CHECK_EQ(countType(ev, BattleEventType::CannonFired), 1);
    for (const BattleEvent& e : ev) {
        if (e.type != BattleEventType::CannonFired) continue;
        CHECK_EQ(e.team, 0);
        CHECK_EQ(e.fleetId, 0);
    }
}

TEST(events_cannon_fire_failure_adds_nothing) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    b.takeEvents();
    CHECK(!b.fireCannon(0, 0));  // 自分
    CHECK(!b.fireCannon(0, 99));
    CHECK(b.takeEvents().empty());
}

TEST(events_cannon_out_of_range_adds_nothing) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.enemyCheat = true;
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 1901.0}));  // 距離 901（射程 900 の外）
    CHECK(!b.fireCannon(1, 0));
    CHECK(b.takeEvents().empty());
}

TEST(events_missile_hit_after_ticks) {
    Battle b = withShips(duelSq(), 2, 15000);  // 1 発で沈まない大きさの敵分隊
    CHECK(b.warpFleet(1, Vec2{1500.0, 1000.0}));  // 敵分隊を安全圏の外にする
    CHECK(b.fireMissile(0, 2));
    b.takeEvents();
    int ships = F(b, 2).ships;
    std::vector<BattleEvent> all;
    for (int i = 0; i < 3 * kTicksPerSec && F(b, 2).ships == ships; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
    }
    CHECK(F(b, 2).ships < ships);
    // 1 発で撃破するので、命中（Hit）と撃破（Destroyed）の 2 件。
    CHECK_EQ(all.size(), 2u);
    CHECK_EQ(countType(all, BattleEventType::Hit), 1);
    CHECK_EQ(countType(all, BattleEventType::Destroyed), 1);
    for (const BattleEvent& e : all) {
        CHECK_EQ(e.team, 1);
        CHECK_EQ(e.fleetId, 2);
    }
}

TEST(events_no_hit_event_while_missile_in_flight) {
    Battle b = duelSq();
    CHECK(b.warpFleet(1, Vec2{1500.0, 1000.0}));  // 敵分隊を安全圏の外にする
    CHECK(b.fireMissile(0, 2));
    b.takeEvents();
    b.tick();
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(countType(b.takeEvents(), BattleEventType::Hit), 0);
}

TEST(events_beam_hit_while_beam_continues_without_cannon_fired) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    b.takeEvents();
    std::vector<BattleEvent> all;
    for (int i = 0; i < 30; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
    }
    CHECK(countType(all, BattleEventType::Hit) >= 1);  // 線が続く間、ダメージが入るので Hit が出る（頻度は問わない）
    CHECK(countType(all, BattleEventType::Hit) <= 30);
    CHECK_EQ(countType(all, BattleEventType::CannonFired), 0);
    for (const BattleEvent& e : all) {
        CHECK(e.type == BattleEventType::Hit);
        CHECK_EQ(e.team, 1);
        CHECK_EQ(e.fleetId, 1);
    }
}

TEST(events_cut_beam_adds_nothing) {
    Battle b = duel();
    CHECK(b.fireCannon(0, 1));
    b.takeEvents();
    b.stopCannon(0);
    for (int i = 0; i < 70; ++i) b.tick();
    CHECK_EQ(F(b, 1).ships, 15000);  // つないだだけで切ったので、ダメージは無い
    CHECK(b.takeEvents().empty());
}

TEST(events_beam_destroyed_follows_hit) {
    // 段階 41: レーザーは旗艦だけ。敵旗艦を 100 隻にする（毎秒 1000 = 1 tick 33〜34 で 3 tick 目に沈む（33+33+34=100））。
    Battle b = withShips(duel(), 1, 100);
    b.takeEvents();
    CHECK(b.fireCannon(0, 1));
    std::vector<BattleEvent> all = b.takeEvents();
    CHECK(F(b, 1).alive);  // つないだ時点では沈まない
    CHECK_EQ(countType(all, BattleEventType::CannonFired), 1);
    CHECK_EQ(countType(all, BattleEventType::Destroyed), 0);
    for (int i = 0; i < 3; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
    }
    CHECK(!F(b, 1).alive);
    CHECK_EQ(countType(all, BattleEventType::CannonFired), 1);
    CHECK_EQ(countType(all, BattleEventType::Destroyed), 1);
    for (int i = 0; i < 90; ++i) b.tick();
    CHECK(b.takeEvents().empty());  // 死んだ相手へは続けない
}

TEST(events_destroyed_follows_hit) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    c.missileIntervalTicks = 0;
    Battle b(c);
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 1200.0}));
    CHECK(b.warpFleet(1, Vec2{1500.0, 1000.0}));  // 安全圏の外にする
    b.takeEvents();
    CHECK(b.fireMissile(0, 2));
    std::vector<BattleEvent> all = b.takeEvents();  // MissileFired
    CHECK_EQ(all.size(), 1u);
    for (int i = 0; i < 3 * kTicksPerSec && F(b, 2).alive; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(all.size(), 3u);
    if (all.size() == 3) {
        CHECK(all[0].type == BattleEventType::MissileFired);
        CHECK(all[1].type == BattleEventType::Hit);
        CHECK_EQ(all[1].team, 1);
        CHECK_EQ(all[1].fleetId, 2);
        CHECK(all[2].type == BattleEventType::Destroyed);
        CHECK_EQ(all[2].team, 1);
        CHECK_EQ(all[2].fleetId, 2);
    }
}

TEST(events_order_is_chronological) {
    Battle b = duelSq();
    CHECK(b.fireMissile(0, 2));
    CHECK(b.fireCannon(0, 1));
    std::vector<BattleEvent> ev = b.takeEvents();
    CHECK(ev.size() >= 2u);
    CHECK(ev[0].type == BattleEventType::MissileFired);
    CHECK_EQ(countType(ev, BattleEventType::CannonFired), 1);
}

TEST(events_takeEvents_clears) {
    Battle b = duelSq();
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(b.takeEvents().size(), 1u);
    CHECK(b.takeEvents().empty());
}

TEST(events_not_added_by_split_warp_setDestination) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1240.0}));
    CHECK(b.setDestination(0, Vec2{2000.0, 1100.0}));
    CHECK(b.takeEvents().empty());
}

TEST(events_snapshot_restore_starts_empty) {
    Battle b = duelSq();
    CHECK(b.fireMissile(0, 2));  // 未回収のイベントがある状態
    BattleSnapshot s = b.snapshot();
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(r.takeEvents().empty());
}
