// 段階 135: ミサイルで撃破された分隊の枠は、kSquadRelaunchSeconds（20 秒）の間、再発艦に使えない。
// 集合した分隊と、旗艦が沈んだことによる沈没は対象外。表示用の数 = 発艦中 /（発艦中 + 発艦可能）。
#include "core/save.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
constexpr int kRelaunchTicks = kSquadRelaunchSeconds * kTicksPerSec;

// 味方旗艦 0 (2500,3000) と、その近くの敵分隊（敵旗艦 1 は遠く）。味方が敵分隊をミサイルで撃破できる。
Battle scene65(int* victim) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 800.0}));
    CHECK(b.splitSquadron(1, 1));
    *victim = b.fleets().back().id;
    CHECK(b.warpFleet(*victim, Vec2{2500.0, 2900.0}));
    return b;
}

void killWithMissile(Battle& b, int victim) {
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    for (int i = 0; i < 3 * kTicksPerSec && F(b, victim).alive; ++i) b.tick();
    CHECK(!F(b, victim).alive);
}
}  // namespace

TEST(rev65_constants) {
    CHECK_EQ(kSquadRelaunchSeconds, 20);
}

TEST(rev65_destroyed_squad_slot_returns_after_twenty_seconds) {
    int v = 0;
    Battle b = scene65(&v);
    CHECK_EQ(launchLimit(b, 1), 18);  // 敵は旗艦 + 分隊 1 = 2 隻、あと 18
    killWithMissile(b, v);
    CHECK_EQ(b.pendingSlots(1, 1), 1);
    CHECK_EQ(launchLimit(b, 1), 18);  // 生きているのは旗艦 1 隻だが、枠が 1 つ戻っていない（19 - 1）
    const int t0 = b.tickCount();
    while (b.tickCount() < t0 + kRelaunchTicks - 60 && b.winner() == -1) b.tick();
    CHECK(b.pendingSlots(1, 1) == 1);  // まだ戻らない
    while (b.tickCount() < t0 + kRelaunchTicks + 40 && b.winner() == -1) b.tick();
    CHECK_EQ(b.pendingSlots(1, 1), 0);  // 戻った
    CHECK_EQ(launchLimit(b, 1), 19);
}

TEST(rev65_pending_slots_block_launching_beyond_the_cap) {
    int v = 0;
    Battle b = scene65(&v);
    killWithMissile(b, v);
    // 生きている 1 + 戻っていない枠 1 = 2。あと 18 まで出せて、19 は出せない
    CHECK(b.splitSquadron(1, 18));
    CHECK(!b.splitSquadron(1, 1));
    CHECK(!splitFailureReason(b, 1, 1).empty());
}

TEST(rev65_each_destroyed_squad_has_its_own_timer) {
    int v1 = 0;
    Battle b = scene65(&v1);
    CHECK(b.splitSquadron(1, 1));
    const int v2 = b.fleets().back().id;
    CHECK(b.warpFleet(v2, Vec2{2540.0, 2900.0}));
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    for (int i = 0; i < 3 * kTicksPerSec; ++i) b.tick();
    CHECK(!F(b, v1).alive && !F(b, v2).alive);
    CHECK_EQ(b.pendingSlots(1, 1), 2);
}

TEST(rev65_a_gathered_squad_frees_its_slot_at_once) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100}));
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.orderGather(2));
    for (int i = 0; i < 20 * kTicksPerSec && F(b, 2).alive; ++i) b.tick();
    CHECK(!F(b, 2).alive);
    CHECK_EQ(b.pendingSlots(0, 1), 0);
    CHECK_EQ(launchLimit(b, 0), 19);
}

TEST(rev65_slot_counts_deployed_and_available) {
    int v = 0;
    Battle b = scene65(&v);
    SlotCounts c = slotCounts(b, 1);
    CHECK_EQ(c.deployed, 2);   // 旗艦 + 分隊
    CHECK_EQ(c.available, 18);
    CHECK_EQ(c.deployed + c.available, kMaxFleets);
    killWithMissile(b, v);
    c = slotCounts(b, 1);
    CHECK_EQ(c.deployed, 1);
    CHECK_EQ(c.available, 18);
    CHECK_EQ(c.deployed + c.available, 19);  // 分母が小さくなる
    CHECK_EQ(slotCounts(b, 99).deployed, 0);
}

TEST(rev65_relaunch_time_survives_the_save_round_trip_and_old_saves_are_rejected) {
    int v = 0;
    Battle b = scene65(&v);
    killWithMissile(b, v);
    SaveData d;
    d.battle = b.snapshot();
    const std::string text = serializeSave(d);
    SaveData p;
    std::string err;
    CHECK(parseSave(text, p, &err));
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, r));
    CHECK_EQ(r.pendingSlots(1, 1), 1);
    CHECK_EQ(F(r, v).relaunchAt, F(b, v).relaunchAt);
    std::string old = text;
    old.replace(0, std::string("TDOS-SAVE 19").size(), "TDOS-SAVE 18");
    SaveData q;
    CHECK(!parseSave(old, q, &err));
}
