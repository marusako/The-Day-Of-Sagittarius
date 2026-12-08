// P0（対戦ハーネス）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P0 の詳細」。
#include <algorithm>
#include <set>
#include <vector>

#include "core/ai.h"
#include "core/match.h"
#include "core/setup.h"
#include "core/sim.h"
#include "test_main.h"

using namespace tdos;

namespace {
int flagId(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == player && f.index == 1) return f.id;
    return -1;
}

// CPU 同士（Lv が ai0 / ai1）の最初の seconds 秒を進め、team 0 の player の旗艦が命令（行き先）を受けたかを返す。
bool flagshipGotOrder(int choice, int player, bool lead, const std::set<int>& human, int seconds) {
    SetupConfig sc;
    sc.playersChoice = choice;
    sc.allyAi = 3;
    sc.enemyAi = 3;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.setAllyLeadCpu(lead);
    const int id = flagId(b, 0, player);
    bool got = false;
    for (int i = 0; i < seconds * kTicksPerSec; ++i) {
        runner.update(b, human);
        if (b.fleets()[static_cast<size_t>(id)].hasDest) got = true;
        b.tick();
    }
    return got;
}

bool same(const MatchResult& a, const MatchResult& b) {
    return a.winner == b.winner && a.ticks == b.ticks && a.flagshipsAlive[0] == b.flagshipsAlive[0] &&
           a.flagshipsAlive[1] == b.flagshipsAlive[1];
}
}  // namespace

TEST(match_ally_lead_cpu_off_keeps_player1_flagship_idle) {
    CHECK(!flagshipGotOrder(0, 1, false, {}, 20));
}

TEST(match_ally_lead_cpu_on_orders_player1_flagship) {
    CHECK(flagshipGotOrder(0, 1, true, {}, 20));
}

TEST(match_ally_lead_cpu_on_but_human_controlled_gives_no_order) {
    CHECK(!flagshipGotOrder(0, 1, true, {1}, 20));
}

TEST(match_ally_lead_cpu_on_3v3_player2_still_ordered_when_player1_is_human) {
    CHECK(flagshipGotOrder(1, 2, true, {1}, 20));
    CHECK(flagshipGotOrder(1, 1, true, {}, 20));
    CHECK(!flagshipGotOrder(1, 1, true, {1}, 20));
}

TEST(match_same_spec_gives_same_result) {
    MatchSpec s;
    s.level[0] = 3;
    s.level[1] = 2;
    s.allocation[0] = {20, 30, 50};
    CHECK(same(runMatch(s), runMatch(s)));
    MatchSpec t;
    t.playersChoice = 1;
    t.maxTicks = 600;
    CHECK(same(runMatch(t), runMatch(t)));
}

TEST(match_truncated_match_is_a_draw_at_max_ticks) {
    MatchSpec s;
    s.maxTicks = 300;
    const MatchResult r = runMatch(s);
    CHECK_EQ(r.winner, -1);
    CHECK_EQ(r.ticks, 300);
    CHECK_EQ(r.flagshipsAlive[0], 1);
    CHECK_EQ(r.flagshipsAlive[1], 1);
    MatchSpec t;
    t.playersChoice = 1;
    t.maxTicks = 300;
    const MatchResult r3 = runMatch(t);
    CHECK_EQ(r3.winner, -1);
    CHECK_EQ(r3.ticks, 300);
    CHECK_EQ(r3.flagshipsAlive[0], 3);
    CHECK_EQ(r3.flagshipsAlive[1], 3);
}

TEST_HEAVY(match_decided_match_has_consistent_result) {
    int decided = 0;
    for (int a = 0; a < 4; ++a) {
        for (int b = 0; b < 4; ++b) {
            MatchSpec s;
            s.level[0] = a;
            s.level[1] = b;
            const MatchResult r = runMatch(s);
            CHECK(r.ticks <= s.maxTicks);
            CHECK(r.winner >= -1 && r.winner <= 1);
            if (r.winner == -1) {
                CHECK_EQ(r.ticks, s.maxTicks);
            } else {
                ++decided;
                CHECK_EQ(r.flagshipsAlive[1 - r.winner], 0);
                // 相打ち（両方の旗艦が同じ tick に沈む。ML1）は、決まりどおり team 0 の勝ち。
                CHECK(r.flagshipsAlive[r.winner] >= 1 || (r.winner == 0 && r.flagshipsAlive[0] == 0));
                // 決着の 1 tick 手前で打ち切ると引き分けになる。
                MatchSpec cut = s;
                cut.maxTicks = r.ticks - 1;
                const MatchResult c = runMatch(cut);
                CHECK_EQ(c.winner, -1);
                CHECK_EQ(c.ticks, cut.maxTicks);
            }
        }
    }
    (void)decided;  // 何勝になるかは決め打ちしない
}

TEST(match_out_of_range_inputs_are_rounded) {
    MatchSpec lo, lo2, hi, hi2;
    lo.level[0] = -5;
    lo2.level[0] = 0;
    hi.level[1] = 99;
    hi2.level[1] = 3;
    CHECK(same(runMatch(lo), runMatch(lo2)));
    CHECK(same(runMatch(hi), runMatch(hi2)));
    MatchSpec bad, good;
    bad.allocation[0] = {0, 0, 0};
    bad.allocation[1] = {50, 50, 50};
    good.allocation[0] = {34, 33, 33};
    good.allocation[1] = {34, 33, 33};
    CHECK(same(runMatch(bad), runMatch(good)));
}

TEST(match_level_decides_fleet_count_cap_for_each_team) {
    // runMatch の中は見えないので、同じ条件（SetupConfig の Lv + setAllyLeadCpu）で自前に回して、
    // 「各 team に入れた Lv の CPU が動く」ことを AiRunner の公開の振る舞いで確かめる。
    for (int swap = 0; swap < 2; ++swap) {
        SetupConfig sc;
        sc.allyAi = swap ? 3 : 0;
        sc.enemyAi = swap ? 0 : 3;
        const int lowTeam = swap ? 1 : 0;
        Battle b(toBattleConfig(sc));
        AiRunner runner(sc);
        runner.setAllyLeadCpu(true);
        int maxLow = 0, maxHigh = 0;
        for (int i = 0; i < 120 * kTicksPerSec && b.winner() == -1; ++i) {
            runner.update(b);
            b.tick();
            int cnt[2] = {0, 0};
            for (const Fleet& f : b.fleets())
                if (f.alive && f.player == 1) ++cnt[f.team];
            maxLow = std::max(maxLow, cnt[lowTeam]);
            maxHigh = std::max(maxHigh, cnt[1 - lowTeam]);
        }
        CHECK(maxLow <= cpuUnitLimit(1));
        CHECK(maxHigh > cpuUnitLimit(1));
    }
}

TEST(match_pairing_counts_games_and_sums_to_games) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    const PairingResult r = runPairing(0, 3, 1, allocs, 3000);
    CHECK_EQ(r.games, 8);
    CHECK_EQ(r.winsA + r.winsB + r.draws, r.games);
    CHECK(r.totalTicks > 0);
    CHECK(r.totalTicks <= 8LL * 3000);
    const PairingResult one = runPairing(0, 3, 1, {{34, 33, 33}}, 3000);
    CHECK_EQ(one.games, 2);
    CHECK_EQ(one.winsA + one.winsB + one.draws, 2);
}

TEST_HEAVY(match_pairing_swapping_levels_swaps_wins) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    const PairingResult ab = runPairing(0, 3, 0, allocs, 45000);
    const PairingResult ba = runPairing(0, 0, 3, allocs, 45000);
    CHECK_EQ(ab.games, ba.games);
    CHECK_EQ(ab.winsA, ba.winsB);
    CHECK_EQ(ab.winsB, ba.winsA);
    CHECK_EQ(ab.draws, ba.draws);
    CHECK_EQ(ab.totalTicks, ba.totalTicks);
}

TEST_HEAVY(match_pairing_same_level_is_symmetric) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    const PairingResult r = runPairing(0, 3, 3, allocs, 45000);
    CHECK_EQ(r.games, 8);
    CHECK_EQ(r.winsA, r.winsB);
}

TEST(match_pairing_all_truncated_are_draws) {
    const PairingResult r = runPairing(0, 3, 3, {{34, 33, 33}, {30, 30, 40}}, 200);
    CHECK_EQ(r.games, 8);
    CHECK_EQ(r.draws, 8);
    CHECK_EQ(r.totalTicks, 8LL * 200);
}

// 段階 131 の時間制限（10 分）を取り込んだあと: runMatch の winner は 0 / 1 / -1（引き分け）だけで、
// Battle の引き分け（kDrawWinner = 2）は -1 として返す。試合は制限時間を超えない。
TEST_HEAVY(match_time_limit_draw_is_reported_as_minus_one) {
    for (unsigned seed = 0; seed < 8; ++seed) {
        MatchSpec s;
        s.playersChoice = 1;
        s.maxTicks = 20 * 60 * kTicksPerSec;
        s.routeSeed = seed;
        const MatchResult r = runMatch(s);
        CHECK(r.winner == -1 || r.winner == 0 || r.winner == 1);
        CHECK(r.ticks <= kTimeLimitSeconds * kTicksPerSec + 1);
    }
}
