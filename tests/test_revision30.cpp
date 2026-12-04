// 段階 56（修正 30）の core: 1v1 の CONDITION 欄に出す敵の情報。
// 仕様は docs/plans/41-revision30.md。公開の API だけで確かめる。
#include <cmath>
#include <string>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

using FlagState = EnemyIntel::Flagship;

const Vec2 kMe{2500.0, 5000.0};     // 味方の旗艦を置く位置
const Vec2 kFar{4800.0, 300.0};     // 味方から見えない位置
const Vec2 kFar2{200.0, 300.0};     // 同上（別の場所）

Vec2 off(Vec2 p, double dx, double dy) { return Vec2{p.x + dx, p.y + dy}; }

// kMe から、北を 0 度として時計回りに deg 度の向きへ len 離れた点（画面の上 = -y が北）。
Vec2 bearing(double deg, double len = 100.0) {
    const double r = deg * std::acos(-1.0) / 180.0;
    return off(kMe, len * std::sin(r), -len * std::cos(r));
}

const char* const kNames[8] = {"北", "北東", "東", "南東", "南", "南西", "西", "北西"};

const char* stateName(FlagState s) {
    switch (s) {
        case FlagState::Unknown: return "Unknown";
        case FlagState::Visible: return "Visible";
        case FlagState::Lost: return "Lost";
        case FlagState::Destroyed: return "Destroyed";
    }
    return "?";
}

#define CHECK_STATE(info, want) \
    CHECK_EQ(std::string(stateName((info).flagship)), std::string(stateName(want)))

// 1v1: 味方旗艦 id 0 は kMe、敵旗艦 id 1 は見えない kFar。
Battle duel30() {
    Battle b(makeConfig(1, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.warpFleet(0, kMe));
    CHECK(b.warpFleet(1, kFar));
    CHECK(!b.isVisible(0, 1));
    return b;
}

void place(Battle& b, int id, Vec2 p, bool visible) {
    CHECK(b.warpFleet(id, p));
    CHECK_EQ(b.isVisible(0, id), visible);
}

Battle killed30(const Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

// 毎 tick の呼び方（tick の直後に update）で n tick 進める。
void step(Battle& b, EnemyIntelTracker& t, int n) {
    for (int i = 0; i < n; ++i) {
        b.tick();
        t.update(b, 0);
    }
}

}  // namespace

// =============================== compassDirection ===============================

TEST(rev30_compass_eight_representative_points) {
    const Vec2 o{1000.0, 1000.0};
    CHECK_EQ(compassDirection(o, off(o, 0, -100)), std::string("北"));
    CHECK_EQ(compassDirection(o, off(o, 100, -100)), std::string("北東"));
    CHECK_EQ(compassDirection(o, off(o, 100, 0)), std::string("東"));
    CHECK_EQ(compassDirection(o, off(o, 100, 100)), std::string("南東"));
    CHECK_EQ(compassDirection(o, off(o, 0, 100)), std::string("南"));
    CHECK_EQ(compassDirection(o, off(o, -100, 100)), std::string("南西"));
    CHECK_EQ(compassDirection(o, off(o, -100, 0)), std::string("西"));
    CHECK_EQ(compassDirection(o, off(o, -100, -100)), std::string("北西"));
}

TEST(rev30_compass_boundaries_every_22_5_degrees) {
    for (int i = 0; i < 8; ++i) {
        const double edge = 45.0 * i + 22.5;  // i 番目と次の方位の境目
        CHECK_EQ(compassDirection(kMe, bearing(edge - 0.5, 1000.0)), std::string(kNames[i]));
        CHECK_EQ(compassDirection(kMe, bearing(edge + 0.5, 1000.0)), std::string(kNames[(i + 1) % 8]));
    }
}

TEST(rev30_compass_same_point_is_empty) {
    CHECK_EQ(compassDirection(kMe, kMe), std::string());
    CHECK_EQ(compassDirection(Vec2{0.0, 0.0}, Vec2{0.0, 0.0}), std::string());
}

// =============================== enemyIntelAgoText ===============================

TEST(rev30_ago_text_seconds_below_60) {
    CHECK_EQ(enemyIntelAgoText(0), std::string("0 秒前"));
    CHECK_EQ(enemyIntelAgoText(12), std::string("12 秒前"));
    CHECK_EQ(enemyIntelAgoText(59), std::string("59 秒前"));
}

TEST(rev30_ago_text_minutes_from_60) {
    CHECK_EQ(enemyIntelAgoText(60), std::string("1 分前"));
    CHECK_EQ(enemyIntelAgoText(125), std::string("2 分前"));
}

// =============================== 敵旗艦の記憶 ===============================

TEST(rev30_tracker_unknown_while_never_seen) {
    Battle b = duel30();
    EnemyIntelTracker t;
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Unknown);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string());
    step(b, t, 2 * kTicksPerSec);
    CHECK(!b.isVisible(0, 1));
    const EnemyIntel i = t.intel(b, 0, 1);
    CHECK_STATE(i, FlagState::Unknown);
    CHECK_EQ(i.direction, std::string());
    CHECK_EQ(i.visibleSquads, 0);
}

TEST(rev30_tracker_visible_with_current_direction) {
    Battle b = duel30();
    EnemyIntelTracker t;
    place(b, 1, off(kMe, 150, -150), true);
    t.update(b, 0);
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Visible);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string("北東"));
    // 見えたまま動けば、方向はいまの位置
    place(b, 1, off(kMe, -200, 0), true);
    t.update(b, 0);
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Visible);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string("西"));
}

TEST(rev30_tracker_lost_counts_seconds_and_keeps_last_position) {
    Battle b = duel30();
    EnemyIntelTracker t;
    place(b, 1, off(kMe, 200, 0), true);
    t.update(b, 0);
    place(b, 1, kFar2, false);  // 見えない所（北西）へ
    t.update(b, 0);
    EnemyIntel i = t.intel(b, 0, 1);
    CHECK_STATE(i, FlagState::Lost);
    CHECK_EQ(i.secondsSinceSeen, 0);
    CHECK_EQ(i.direction, std::string("東"));

    step(b, t, 12 * kTicksPerSec);
    i = t.intel(b, 0, 1);
    CHECK_STATE(i, FlagState::Lost);
    CHECK_EQ(i.secondsSinceSeen, 12);
    CHECK_EQ(i.direction, std::string("東"));

    step(b, t, 113 * kTicksPerSec);
    i = t.intel(b, 0, 1);
    CHECK_STATE(i, FlagState::Lost);
    CHECK_EQ(i.secondsSinceSeen, 125);
}

// 方向は「いまの自分の旗艦」から「最後に見た敵の位置」。
TEST(rev30_tracker_lost_direction_follows_own_flagship) {
    Battle b = duel30();
    EnemyIntelTracker t;
    const Vec2 seen = off(kMe, 200, 0);
    place(b, 1, seen, true);
    t.update(b, 0);
    place(b, 1, kFar, false);
    t.update(b, 0);
    CHECK(b.warpFleet(0, off(seen, 0, 1000)));
    t.update(b, 0);
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Lost);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string("北"));
}

TEST(rev30_tracker_seen_again_restarts_the_count) {
    Battle b = duel30();
    EnemyIntelTracker t;
    place(b, 1, off(kMe, 200, 0), true);
    t.update(b, 0);
    place(b, 1, kFar, false);
    step(b, t, 5 * kTicksPerSec);
    place(b, 1, off(kMe, 0, 200), true);
    step(b, t, 1);
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Visible);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string("南"));
    place(b, 1, kFar, false);
    step(b, t, 3 * kTicksPerSec);
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Lost);
    CHECK_EQ(t.intel(b, 0, 1).secondsSinceSeen, 3);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string("南"));
}

TEST(rev30_tracker_destroyed_while_visible) {
    Battle b = duel30();
    EnemyIntelTracker t;
    place(b, 1, off(kMe, 200, 0), true);
    t.update(b, 0);
    Battle k = killed30(b, 1);
    t.update(k, 0);
    CHECK_STATE(t.intel(k, 0, 1), FlagState::Destroyed);
    CHECK_EQ(t.intel(k, 0, 1).direction, std::string());
}

TEST(rev30_tracker_destroyed_after_lost) {
    Battle b = duel30();
    EnemyIntelTracker t;
    place(b, 1, off(kMe, 200, 0), true);
    t.update(b, 0);
    place(b, 1, kFar, false);
    t.update(b, 0);
    Battle k = killed30(b, 1);
    t.update(k, 0);
    CHECK_STATE(t.intel(k, 0, 1), FlagState::Destroyed);
    CHECK_EQ(t.intel(k, 0, 1).direction, std::string());
}

TEST(rev30_tracker_reset_forgets) {
    Battle b = duel30();
    EnemyIntelTracker t;
    place(b, 1, off(kMe, 200, 0), true);
    t.update(b, 0);
    place(b, 1, kFar, false);
    t.update(b, 0);
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Lost);
    t.reset();
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Unknown);
    CHECK_EQ(t.intel(b, 0, 1).direction, std::string());
    t.update(b, 0);  // 見えていないまま update しても思い出さない
    CHECK_STATE(t.intel(b, 0, 1), FlagState::Unknown);
}

// =============================== 敵旗艦が複数のとき ===============================

// 3v3: 味方旗艦 id 0..2（player 1..3）、敵旗艦 id 3..5。player 2 の旗艦だけを kMe に置く。
TEST(rev30_tracker_picks_visible_flagship_nearest_to_own) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.warpFleet(0, Vec2{500.0, 13000.0}));
    CHECK(b.warpFleet(1, kMe));
    CHECK(b.warpFleet(2, Vec2{7500.0, 13000.0}));
    place(b, 3, off(kMe, 0, -250), true);   // 北（遠い）
    place(b, 4, off(kMe, 120, 0), true);    // 東（近い）
    place(b, 5, Vec2{7500.0, 300.0}, false);
    EnemyIntelTracker t;
    t.update(b, 0);
    CHECK_STATE(t.intel(b, 0, 2), FlagState::Visible);
    CHECK_EQ(t.intel(b, 0, 2).direction, std::string("東"));

    // 近い方を見失っても、見えている遠い方を優先する
    place(b, 4, Vec2{7500.0, 600.0}, false);
    t.update(b, 0);
    CHECK_STATE(t.intel(b, 0, 2), FlagState::Visible);
    CHECK_EQ(t.intel(b, 0, 2).direction, std::string("北"));
}

// =============================== visibleSquads ===============================

TEST(rev30_visible_squads_counts_only_visible_living_enemy_squads) {
    Battle b = duel30();
    CHECK(b.splitSquadron(1, 4));  // 敵分隊 id 2..5
    CHECK(b.splitSquadron(0, 2));  // 味方分隊 id 6, 7
    CHECK(b.warpFleet(6, off(kMe, 30, 30)));
    CHECK(b.warpFleet(7, off(kMe, -30, 30)));
    place(b, 1, off(kMe, 0, -200), true);  // 敵旗艦は見えていても数えない
    place(b, 2, off(kMe, 150, 0), true);
    place(b, 3, off(kMe, -150, 0), true);
    place(b, 4, off(kMe, 0, 150), true);
    place(b, 5, kFar2, false);
    EnemyIntelTracker t;
    t.update(b, 0);
    CHECK_EQ(t.intel(b, 0, 1).visibleSquads, 3);

    Battle k = killed30(b, 4);
    t.update(k, 0);
    CHECK_EQ(t.intel(k, 0, 1).visibleSquads, 2);

    CHECK(k.warpFleet(2, kFar));
    CHECK(k.warpFleet(3, kFar2));
    t.update(k, 0);
    CHECK_EQ(t.intel(k, 0, 1).visibleSquads, 0);  // 見えなくなった分隊は覚えていても数えない
}

// =============================== hasAllyFlagships ===============================

TEST(rev30_has_ally_flagships_false_in_duel_even_with_squads) {
    Battle b = duel30();
    CHECK(!hasAllyFlagships(b, 0));
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK(!hasAllyFlagships(b, 0));
    CHECK(!hasAllyFlagships(b, 2));
}

TEST(rev30_has_ally_flagships_true_in_3v3) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(hasAllyFlagships(b, 0));
    CHECK(hasAllyFlagships(b, 1));
    CHECK(b.splitSquadron(0, 1));  // id 6
    CHECK(hasAllyFlagships(b, 6));
}

// conditionIds と同じ判定（段階 57）: 味方のほかの旗艦が全滅しても true。
TEST(rev30_has_ally_flagships_true_when_other_allies_are_dead) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    Battle one = killed30(b, 1);
    CHECK(hasAllyFlagships(one, 0));
    Battle none = killed30(one, 2);
    CHECK(hasAllyFlagships(none, 0));
}
