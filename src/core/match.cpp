#include "core/match.h"

#include <algorithm>

#include "core/ai.h"
#include "core/settings.h"
#include "core/setup.h"
#include "core/tuning.h"

namespace tdos {

namespace {
int clampLevel(int level) { return std::max(0, std::min(kAiCount - 1, level)); }
StatusAllocation validAllocation(const StatusAllocation& a) {
    return isValidAllocation(a) ? a : StatusAllocation{34, 33, 33};
}
}  // namespace

MatchResult runMatch(const MatchSpec& spec) {
    SetupConfig sc;
    sc.playersChoice = spec.playersChoice;
    sc.allyAi = clampLevel(spec.level[0]);
    sc.enemyAi = clampLevel(spec.level[1]);

    BattleConfig cfg = toBattleConfig(sc);
    cfg.allocation[0] = validAllocation(spec.allocation[0]);
    cfg.allocation[1] = validAllocation(spec.allocation[1]);
    cfg.tune = gameDefaultTuning();

    Battle b(cfg);
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    runner.setRouteSeed(spec.routeSeed);
    runner.setTeamOptions(0, spec.options[0]);
    runner.setTeamOptions(1, spec.options[1]);
    runner.setPolicy(0, spec.policy[0]);
    runner.setPolicy(1, spec.policy[1]);
    while (b.winner() < 0 && b.tickCount() < spec.maxTicks) {
        runner.update(b);
        b.tick();
    }

    MatchResult r;
    const int w = b.winner();
    r.winner = (w == 0 || w == 1) ? w : -1;  // 続行中（打ち切り）と時間切れの引き分け（kDrawWinner）は -1
    r.ticks = b.tickCount();
    for (const Fleet& f : b.fleets())
        if (f.alive && f.index == 1 && (f.team == 0 || f.team == 1)) {
            ++r.flagshipsAlive[f.team];
            r.flagshipShips[f.team] += f.ships;
        }
    return r;
}

PairingResult runPairing(int playersChoice, int levelA, int levelB, const std::vector<StatusAllocation>& allocations,
                         int maxTicks, int seeds) {
    Contender a, b;
    a.level = levelA;
    b.level = levelB;
    return runPairing(playersChoice, a, b, allocations, maxTicks, seeds);
}

PairingResult runPairing(int playersChoice, const Contender& a, const Contender& b,
                         const std::vector<StatusAllocation>& allocations, int maxTicks, int seeds) {
    PairingResult out;
    seeds = std::max(1, seeds);
    for (int seed = 0; seed < seeds; ++seed) {
        for (int aTeam = 0; aTeam < 2; ++aTeam) {
            for (const StatusAllocation& allocA : allocations) {
                for (const StatusAllocation& allocB : allocations) {
                    MatchSpec s;
                    s.playersChoice = playersChoice;
                    s.level[aTeam] = a.level;
                    s.level[1 - aTeam] = b.level;
                    s.options[aTeam] = a.options;
                    s.options[1 - aTeam] = b.options;
                    s.policy[aTeam] = a.policy;
                    s.policy[1 - aTeam] = b.policy;
                    s.allocation[aTeam] = allocA;
                    s.allocation[1 - aTeam] = allocB;
                    s.maxTicks = maxTicks;
                    s.routeSeed = static_cast<unsigned>(seed);
                    const MatchResult r = runMatch(s);
                    ++out.games;
                    out.totalTicks += r.ticks;
                    if (r.winner < 0)
                        ++out.draws;
                    else if (r.winner == aTeam)
                        ++out.winsA;
                    else
                        ++out.winsB;
                }
            }
        }
    }
    return out;
}

}  // namespace tdos
