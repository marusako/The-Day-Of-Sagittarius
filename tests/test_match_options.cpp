// P0b（CPU の改良を比べる道具）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P0b」。
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "core/ai.h"
#include "core/match.h"
#include "core/setup.h"
#include "core/sim.h"
#include "test_main.h"

using namespace tdos;

namespace {
bool sameResult(const MatchResult& a, const MatchResult& b) {
    return a.winner == b.winner && a.ticks == b.ticks && a.flagshipsAlive[0] == b.flagshipsAlive[0] &&
           a.flagshipsAlive[1] == b.flagshipsAlive[1];
}

bool samePairing(const PairingResult& a, const PairingResult& b) {
    return a.games == b.games && a.winsA == b.winsA && a.winsB == b.winsB && a.draws == b.draws &&
           a.totalTicks == b.totalTicks;
}

Contender contender(int level, int unitLimit = 0, double standoff = 0.0) {
    Contender c;
    c.level = level;
    c.options.unitLimit = unitLimit;
    c.options.leaderStandoffRatio = standoff;
    return c;
}

// CPU 同士（Lv4 対 Lv4）を ticks 進める。毎 tick、update と tick の後に onTick を呼ぶ。
// opt0 / opt1 が nullptr なら setTeamOptions を呼ばない。
void play(int choice, int ticks, const CpuOptions* opt0, const CpuOptions* opt1,
          const std::function<void(const Battle&, AiRunner&)>& onTick) {
    SetupConfig sc;
    sc.playersChoice = choice;
    sc.allyAi = 3;
    sc.enemyAi = 3;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    if (opt0) runner.setTeamOptions(0, *opt0);
    if (opt1) runner.setTeamOptions(1, *opt1);
    for (int i = 0; i < ticks && b.winner() == -1; ++i) {
        runner.update(b);
        onTick(b, runner);
        b.tick();
    }
}

// 全艦隊の位置・生死を並べた列（2 つの試合の動きが完全に同じかを比べる）。
std::vector<double> trace(int choice, int ticks, const CpuOptions* opt0, const CpuOptions* opt1) {
    std::vector<double> v;
    play(choice, ticks, opt0, opt1, [&](const Battle& b, AiRunner&) {
        for (const Fleet& f : b.fleets()) {
            v.push_back(f.alive ? 1.0 : 0.0);
            v.push_back(f.pos.x);
            v.push_back(f.pos.y);
            v.push_back(f.hasDest ? f.dest.x : -1.0);
            v.push_back(f.hasDest ? f.dest.y : -1.0);
        }
    });
    return v;
}

double dist(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

// 条件 1: 既定の CpuOptions を渡しても渡さなくても同じ
TEST(matchopt_default_options_equal_not_setting_them) {
    CpuOptions d;
    CHECK(trace(0, 1500, nullptr, nullptr) == trace(0, 1500, &d, &d));
    CHECK(trace(1, 600, nullptr, nullptr) == trace(1, 600, &d, &d));
}

TEST(matchopt_runmatch_default_options_equal_unset) {
    for (int choice = 0; choice < 2; ++choice) {
        MatchSpec a;
        a.playersChoice = choice;
        a.maxTicks = choice ? 600 : 3000;
        MatchSpec b = a;
        b.options[0] = CpuOptions();
        b.options[1] = CpuOptions();
        CHECK(sameResult(runMatch(a), runMatch(b)));
    }
}

TEST(matchopt_unit_limit_out_of_range_is_rounded_to_1_to_20) {
    // 上限は kMaxFleets（20）。21 以上は 20 として扱う（P0c）。
    MatchSpec hi, hi2;
    hi.maxTicks = hi2.maxTicks = 3000;
    hi.options[0].unitLimit = 1000;
    hi2.options[0].unitLimit = kMaxFleets;
    CHECK(sameResult(runMatch(hi), runMatch(hi2)));
    MatchSpec lo, lo2;
    lo.maxTicks = lo2.maxTicks = 3000;
    lo.options[1].unitLimit = 1;
    lo2.options[1].unitLimit = 1;
    CHECK(sameResult(runMatch(lo), runMatch(lo2)));
    // 21 を渡しても分隊が出て、艦隊数が 20 まで増える。
    CpuOptions big, def;
    big.unitLimit = 21;
    int worst = 0;
    play(0, 4000, &big, &def, [&](const Battle& b, AiRunner&) {
        int cnt = 0;
        for (const Fleet& f : b.fleets())
            if (f.alive && f.player == 1 && f.team == 0) ++cnt;
        worst = std::max(worst, cnt);
    });
    CHECK_EQ(worst, kMaxFleets);
}

TEST(matchopt_set_team_options_out_of_range_team_is_ignored) {
    CpuOptions o;
    o.unitLimit = 3;
    o.leaderStandoffRatio = 1.5;
    SetupConfig sc;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.setTeamOptions(-1, o);
    runner.setTeamOptions(2, o);
    runner.setTeamOptions(99, o);
    CHECK(trace(0, 1500, nullptr, nullptr) == [&] {
        std::vector<double> v;
        play(0, 1500, nullptr, nullptr, [&](const Battle& bb, AiRunner& r) {
            (void)r;
            for (const Fleet& f : bb.fleets()) {
                v.push_back(f.alive ? 1.0 : 0.0);
                v.push_back(f.pos.x);
                v.push_back(f.pos.y);
                v.push_back(f.hasDest ? f.dest.x : -1.0);
                v.push_back(f.hasDest ? f.dest.y : -1.0);
            }
        });
        return v;
    }());
}

// 条件 2: unitLimit
TEST(matchopt_unit_limit_caps_fleet_count_and_reaches_it_1v1) {
    CpuOptions limited, def;
    limited.unitLimit = 5;
    int worst = 0;
    int reached = 0;
    play(0, 4000, &limited, &def, [&](const Battle& b, AiRunner&) {
        int cnt[2] = {0, 0};
        for (const Fleet& f : b.fleets())
            if (f.alive && f.player == 1) ++cnt[f.team];
        worst = std::max(worst, cnt[0]);
        reached = std::max(reached, cnt[1]);
    });
    CHECK(worst <= 5);
    CHECK_EQ(worst, 5);  // 分隊を出して、その値まで増える
    CHECK(reached > 5);  // 設定しない team は Lv の既定のまま（5 では止まらない）
}

TEST(matchopt_unit_limit_applies_per_team_independently) {
    CpuOptions a, b;
    a.unitLimit = 4;
    b.unitLimit = 7;
    int worst[2] = {0, 0};
    play(0, 4000, &a, &b, [&](const Battle& bt, AiRunner&) {
        int cnt[2] = {0, 0};
        for (const Fleet& f : bt.fleets())
            if (f.alive && f.player == 1) ++cnt[f.team];
        worst[0] = std::max(worst[0], cnt[0]);
        worst[1] = std::max(worst[1], cnt[1]);
    });
    CHECK_EQ(worst[0], 4);
    CHECK_EQ(worst[1], 7);
}

TEST(matchopt_unit_limit_zero_or_negative_means_default) {
    MatchSpec a, b, c;
    a.maxTicks = b.maxTicks = c.maxTicks = 3000;
    b.options[0].unitLimit = 0;
    c.options[0].unitLimit = -7;
    CHECK(sameResult(runMatch(a), runMatch(b)));
    CHECK(sameResult(runMatch(a), runMatch(c)));
}

TEST(matchopt_unit_limit_3v3_applies_to_every_player) {
    CpuOptions limited, def;
    limited.unitLimit = 4;
    int worstMine[4] = {0, 0, 0, 0};
    play(1, 1800, &limited, &def, [&](const Battle& b, AiRunner&) {
        int cnt[4] = {0, 0, 0, 0};
        for (const Fleet& f : b.fleets())
            if (f.alive && f.team == 0 && f.player >= 1 && f.player <= 3) ++cnt[f.player];
        for (int p = 1; p <= 3; ++p) worstMine[p] = std::max(worstMine[p], cnt[p]);
    });
    for (int p = 1; p <= 3; ++p) CHECK(worstMine[p] <= 4);
}

// 条件 3: leaderStandoffRatio
TEST_HEAVY(matchopt_leader_standoff_keeps_leader_destination_away_from_known_enemy_flagship_3v3) {
    CpuOptions o, def;
    o.leaderStandoffRatio = 1.6;
    int checked = 0;
    int violations = 0;
    play(1, 12000, &o, &def, [&](const Battle& b, AiRunner&) {
        // 判断した tick（update を呼ぶ前の tickCount が kAiIntervalTicks の倍数）の、update の直後だけ見る。
        if (b.tickCount() % kAiIntervalTicks != 0) return;
        const double range = b.tune().laserRange;
        int allyFlagshipsAlive = 0;
        const Fleet* leader = nullptr;
        for (const Fleet& f : b.fleets()) {
            if (f.team != 0 || !f.alive || f.index != 1) continue;
            if (f.player == 1) leader = &f;
            else ++allyFlagshipsAlive;
        }
        if (!leader || allyFlagshipsAlive == 0 || !leader->hasDest) return;
        // 比べる相手は、大将にいちばん近い、見えている敵旗艦 1 隻。
        const Fleet* target = nullptr;
        for (const Fleet& e : b.fleets()) {
            if (e.team != 1 || !e.alive || e.index != 1) continue;
            if (!b.isPointVisible(0, e.pos)) continue;
            if (!target || dist(leader->pos, e.pos) < dist(leader->pos, target->pos)) target = &e;
        }
        if (!target) return;
        ++checked;  // すでに近いときも、行き先は range × ratio 以上離れる（下がる）
        if (dist(leader->dest, target->pos) < range * 1.6 - 1.0) ++violations;
    });
    CHECK_EQ(violations, 0);
    CHECK(checked > 0);  // 検査が空振りしていないこと
}

TEST(matchopt_leader_standoff_has_no_effect_in_1v1) {
    MatchSpec a, b;
    a.maxTicks = b.maxTicks = 3000;
    b.options[0].leaderStandoffRatio = 1.6;
    b.options[1].leaderStandoffRatio = 2.0;
    CHECK(sameResult(runMatch(a), runMatch(b)));
    CpuOptions o;
    o.leaderStandoffRatio = 1.6;
    CHECK(trace(0, 1500, nullptr, nullptr) == trace(0, 1500, &o, &o));
}

// 条件 4: Contender 版の対称性
TEST_HEAVY(matchopt_pairing_identical_contenders_split_evenly) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    for (const Contender& c : {contender(3), contender(3, 6), contender(2, 0, 1.5)}) {
        const PairingResult r = runPairing(0, c, c, allocs, 3000);
        CHECK_EQ(r.games, 8);
        CHECK_EQ(r.winsA + r.winsB + r.draws, r.games);
        CHECK_EQ(r.winsA, r.winsB);
    }
}

TEST(matchopt_pairing_swapping_contenders_swaps_wins) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    const Contender a = contender(3, 5);
    const Contender b = contender(3);
    const PairingResult ab = runPairing(0, a, b, allocs, 3000);
    const PairingResult ba = runPairing(0, b, a, allocs, 3000);
    CHECK_EQ(ab.games, ba.games);
    CHECK_EQ(ab.winsA, ba.winsB);
    CHECK_EQ(ab.winsB, ba.winsA);
    CHECK_EQ(ab.draws, ba.draws);
    CHECK_EQ(ab.totalTicks, ba.totalTicks);
}

TEST(matchopt_pairing_swapping_levels_with_options_swaps_wins) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}};
    const Contender a = contender(3, 0, 1.4);
    const Contender b = contender(1, 8);
    const PairingResult ab = runPairing(0, a, b, allocs, 3000);
    const PairingResult ba = runPairing(0, b, a, allocs, 3000);
    CHECK_EQ(ab.winsA, ba.winsB);
    CHECK_EQ(ab.winsB, ba.winsA);
    CHECK_EQ(ab.draws, ba.draws);
}

// 条件 5: 旧 runPairing は Contender 版に既定の設定を渡したときと同じ
TEST_HEAVY(matchopt_legacy_pairing_equals_contender_pairing_with_default_options) {
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {20, 30, 50}};
    for (int a = 0; a < 4; a += 3) {
        for (int b = 0; b < 4; b += 2) {
            const PairingResult legacy = runPairing(0, a, b, allocs, 3000);
            const PairingResult neu = runPairing(0, contender(a), contender(b), allocs, 3000);
            CHECK(samePairing(legacy, neu));
        }
    }
}

TEST(matchopt_contender_pairing_all_truncated_3v3_are_draws) {
    const PairingResult r = runPairing(1, contender(3, 6, 1.6), contender(3), {{34, 33, 33}}, 200);
    CHECK_EQ(r.games, 2);
    CHECK_EQ(r.draws, 2);
    CHECK_EQ(r.totalTicks, 2LL * 200);
}

TEST(matchopt_runmatch_passes_options_to_the_team) {
    // runMatch の options[team] が、その team にだけ効く。team を入れ替えても結果が鏡写しになる。
    MatchSpec a, b;
    a.maxTicks = b.maxTicks = 3000;
    a.options[0].unitLimit = 4;
    b.options[1].unitLimit = 4;
    const MatchResult ra = runMatch(a);
    const MatchResult rb = runMatch(b);
    CHECK_EQ(ra.ticks, rb.ticks);
    if (ra.winner == -1) CHECK_EQ(rb.winner, -1);
    CHECK_EQ(ra.flagshipsAlive[0], rb.flagshipsAlive[1]);
    CHECK_EQ(ra.flagshipsAlive[1], rb.flagshipsAlive[0]);
}
