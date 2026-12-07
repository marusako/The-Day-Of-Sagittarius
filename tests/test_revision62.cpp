// 段階 131: 時間制限（10 分）。時間切れは、チームの 1 人目の艦隊（★1-1）の隻数が多いほうの勝ち。同数なら引き分け（winner = kDrawWinner）。
#include "core/save.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
constexpr int kLimitTicks = kTimeLimitSeconds * kTicksPerSec;

// 1v1。両旗艦は遠く離れて動かない。
Battle idle62() {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{500.0, 6500.0}));
    CHECK(b.warpFleet(1, Vec2{3500.0, 700.0}));
    return b;
}

void runTicks(Battle& b, int n) {
    for (int i = 0; i < n && b.winner() == -1; ++i) b.tick();
}
}  // namespace

TEST(rev62_time_limit_is_ten_minutes) {
    CHECK_EQ(kTimeLimitSeconds, 600);
    Battle b = idle62();
    CHECK_EQ(b.remainingSeconds(), 600);
    runTicks(b, 30 * 90);
    CHECK_EQ(b.remainingSeconds(), 510);
}

TEST(rev62_game_continues_until_the_limit) {
    Battle b = idle62();
    runTicks(b, kLimitTicks - 1);
    CHECK_EQ(b.winner(), -1);
}

TEST(rev62_more_ships_wins_at_the_limit) {
    Battle a = withShips(withShips(idle62(), 0, 9000), 1, 5000);
    runTicks(a, kLimitTicks);
    CHECK_EQ(a.winner(), 0);
    Battle c = withShips(withShips(idle62(), 0, 5000), 1, 9000);
    runTicks(c, kLimitTicks);
    CHECK_EQ(c.winner(), 1);
}

TEST(rev62_equal_ships_is_a_draw) {
    Battle b = withShips(withShips(idle62(), 0, 7000), 1, 7000);
    runTicks(b, kLimitTicks);
    CHECK_EQ(b.winner(), kDrawWinner);
    CHECK_EQ(b.remainingSeconds(), 0);
}

TEST(rev62_after_the_end_nothing_advances) {
    Battle b = withShips(withShips(idle62(), 0, 7000), 1, 7000);
    runTicks(b, kLimitTicks);
    const int t = b.tickCount();
    b.tick();
    CHECK_EQ(b.tickCount(), t);
}

TEST(rev62_draw_survives_the_save_round_trip) {
    Battle b = withShips(withShips(idle62(), 0, 7000), 1, 7000);
    runTicks(b, kLimitTicks);
    SaveData d;
    d.battle = b.snapshot();
    SaveData p;
    std::string err;
    CHECK(parseSave(serializeSave(d), p, &err));
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, r));
    CHECK_EQ(r.winner(), kDrawWinner);
}
