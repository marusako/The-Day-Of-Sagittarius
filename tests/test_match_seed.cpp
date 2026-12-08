// P0c（物差しを道の当たり外れに強くする）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P0c」。
#include <vector>

#include "core/ai.h"
#include "core/match.h"
#include "core/rules.h"
#include "core/setup.h"
#include "core/sim.h"
#include "test_main.h"

using namespace tdos;

namespace {
constexpr int kShortTicks = 6 * 60 * kTicksPerSec;  // 数分ぶん

bool sameResult(const MatchResult& a, const MatchResult& b) {
    return a.winner == b.winner && a.ticks == b.ticks && a.flagshipsAlive[0] == b.flagshipsAlive[0] &&
           a.flagshipsAlive[1] == b.flagshipsAlive[1];
}

bool sameWinnerAndTicks(const MatchResult& a, const MatchResult& b) { return a.winner == b.winner && a.ticks == b.ticks; }

MatchSpec spec(int level, int unitLimit, const StatusAllocation& alloc, unsigned seed) {
    MatchSpec s;
    s.playersChoice = 0;
    s.level[0] = s.level[1] = level;
    s.allocation[0] = s.allocation[1] = alloc;
    s.options[0].unitLimit = s.options[1].unitLimit = unitLimit;
    s.maxTicks = kShortTicks;
    s.routeSeed = seed;
    return s;
}

Contender contender(int level) {
    Contender c;
    c.level = level;
    return c;
}

const std::vector<StatusAllocation> kAllocs = {{34, 33, 33}, {20, 30, 50}, {50, 25, 25}, {10, 60, 30}};
}  // namespace

// 条件 1: 遠回りの値が Lv に依らない（上限を合わせれば、Lv1 同士と Lv2 同士で同じ試合になる）
TEST_HEAVY(matchseed_route_does_not_depend_on_level) {
    for (const StatusAllocation& al : kAllocs) {
        for (unsigned seed = 0; seed < 3; ++seed) {
            const MatchResult a = runMatch(spec(0, 6, al, seed));
            const MatchResult b = runMatch(spec(1, 6, al, seed));
            const MatchResult c = runMatch(spec(2, 6, al, seed));
            CHECK(sameWinnerAndTicks(a, b));
            CHECK(sameWinnerAndTicks(a, c));
        }
    }
}

// 条件 2: 種が効いている
TEST(matchseed_changing_seed_changes_some_result) {
    int differing = 0;
    for (const StatusAllocation& al : kAllocs) {
        const MatchResult base = runMatch(spec(3, 6, al, 0));
        for (unsigned seed = 1; seed < 6; ++seed)
            if (!sameWinnerAndTicks(base, runMatch(spec(3, 6, al, seed)))) ++differing;
    }
    CHECK(differing > 0);
}

// 条件 3: 種 0 は決定的で、AiRunner に 0 を渡すのは渡さないのと同じ
TEST_HEAVY(matchseed_seed_zero_is_deterministic) {
    for (const StatusAllocation& al : kAllocs) {
        const MatchSpec s = spec(3, 0, al, 0);
        const MatchResult r1 = runMatch(s);
        CHECK(sameResult(r1, runMatch(s)));
    }
    MatchSpec dflt;
    dflt.maxTicks = kShortTicks;
    MatchSpec zero = dflt;
    zero.routeSeed = 0;
    CHECK(sameResult(runMatch(dflt), runMatch(zero)));
}

TEST(matchseed_runner_set_route_seed_zero_equals_unset) {
    auto run = [](bool set) {
        SetupConfig sc;
        sc.playersChoice = 0;
        sc.allyAi = 3;
        sc.enemyAi = 3;
        Battle b(toBattleConfig(sc));
        AiRunner runner(sc);
        runner.setAllyLeadCpu(true);
        if (set) runner.setRouteSeed(0);
        std::vector<double> v;
        for (int i = 0; i < 1500 && b.winner() == -1; ++i) {
            runner.update(b);
            b.tick();
            for (const Fleet& f : b.fleets()) {
                v.push_back(f.pos.x);
                v.push_back(f.pos.y);
            }
        }
        return v;
    };
    CHECK(run(false) == run(true));
}

// 条件 4: runPairing の試合数と対称性
TEST_HEAVY(matchseed_pairing_game_count_scales_with_seeds) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    const int base = static_cast<int>(allocs.size() * allocs.size()) * 2;
    CHECK_EQ(runPairing(0, contender(3), contender(3), allocs, 1500).games, base);
    CHECK_EQ(runPairing(0, contender(3), contender(3), allocs, 1500, 1).games, base);
    CHECK_EQ(runPairing(0, contender(3), contender(3), allocs, 1500, 3).games, base * 3);
    CHECK_EQ(runPairing(0, 3, 2, allocs, 1500, 2).games, base * 2);
    // seeds が 1 未満なら 1
    CHECK_EQ(runPairing(0, contender(3), contender(3), allocs, 1500, 0).games, base);
    CHECK_EQ(runPairing(0, contender(3), contender(3), allocs, 1500, -4).games, base);
    CHECK_EQ(runPairing(0, 3, 2, allocs, 1500, 0).games, base);
}

TEST_HEAVY(matchseed_pairing_identical_contenders_split_evenly_with_seeds) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    for (int level = 0; level < 4; level += 3) {
        const PairingResult r = runPairing(0, contender(level), contender(level), allocs, kShortTicks, 3);
        CHECK_EQ(r.games, 24);
        CHECK_EQ(r.winsA + r.winsB + r.draws, r.games);
        CHECK_EQ(r.winsA, r.winsB);
    }
}

TEST_HEAVY(matchseed_pairing_seed_one_equals_default) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    const PairingResult a = runPairing(0, contender(3), contender(1), allocs, kShortTicks);
    const PairingResult b = runPairing(0, contender(3), contender(1), allocs, kShortTicks, 1);
    CHECK_EQ(a.games, b.games);
    CHECK_EQ(a.winsA, b.winsA);
    CHECK_EQ(a.winsB, b.winsB);
    CHECK_EQ(a.draws, b.draws);
    CHECK_EQ(a.totalTicks, b.totalTicks);
}

// 条件 5: unitLimit 21 以上は 20（unitLimit の丸めは test_match_options.cpp でも確かめている）
TEST_HEAVY(matchseed_unit_limit_above_max_behaves_as_20_in_runmatch) {
    MatchSpec a = spec(3, 21, kAllocs[0], 0);
    MatchSpec b = spec(3, kMaxFleets, kAllocs[0], 0);
    MatchSpec c = spec(3, 500, kAllocs[0], 0);
    CHECK(sameResult(runMatch(a), runMatch(b)));
    CHECK(sameResult(runMatch(c), runMatch(b)));
}
