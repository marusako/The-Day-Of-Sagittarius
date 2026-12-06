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
    CHECK(near(kTorpidRange, 900.0));
    CHECK(near(kTorpidMaxTravel, 910.0));
    CHECK(near(kTorpidMaxTravel, kTorpidRange + 10.0));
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

// ---- 対象の種類の制限 ----

TEST(rev15_fireCannon_succeeds_at_flagship_even_with_squadrons_around) {
    Battle b = squadScene();
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(F(b, 0).beamCarry, 0);  // つないだだけ（ダメージは次の tick から）
}

// ---- inOwnFleetCircle（段階 50 から半径は自軍旗艦の視界半径）----

// ---- 迎撃（moveTorpids の先頭）----

// ---- view: 複数ロックの選び方 ----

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

TEST(rev15_view_orderCannonFor_passes_locks_to_each_fleet) {
    Battle b = flagScene();
    orderCannonFor(b, Ids{0, 1}, Ids{4});
    CHECK_EQ(F(b, 0).beamTarget, 4);
    CHECK_EQ(F(b, 1).beamTarget, 4);  // 味方 id 1 (4000,3500) からも 4 (4000,3600) が射程内
}

// ---- AI ----

namespace {
// CPU の判断を 1 回（tick 0 の 1v1。動くのは敵だけ）。
void cpuStep(Battle& b) { AiRunner(SetupConfig{}).update(b); }
}  // namespace

