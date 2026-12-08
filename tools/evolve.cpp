// 方策（MLP）の進化戦略（ES）による探索。
// 使い方: evolve <1v1|3v3|5v5> <世代数> <集団の大きさ> <出力ファイル> [中間層の大きさ=16] [sigma=0.1] [maxMinutes=10]
//         evolve eval <1v1|3v3|5v5> <方策ファイル> [seeds=16] [maxMinutes=10]   （Lv4 との勝率を測る）
// 適応度: 方策側 = 勝ち 1・負け 0・引き分け 0.5（旗艦の生き残りの差で ±0.25 まで動かす）。相手は CPU Lv4。
// EVOLVE_RESIDUAL=1 なら、行き先をずらす方策（出力 2）を学ぶ。適応度は勝敗に旗艦の艦数の差を足す。
// EVOLVE_ALLOC="0,0,100" で配分を両チーム固定にできる。
// 同じ世代の候補は同じ試合（陣地・出撃配分・道の種）で比べる。重みの初期値は 0（= 今の CPU と同じ動き）。
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/match.h"
#include "core/policy.h"

using namespace tdos;

namespace {
bool kResidual = false;
std::vector<StatusAllocation> kAllocs = {{34, 33, 33}, {20, 30, 50}, {50, 25, 25}, {10, 60, 30}};

int parseChoice(const char* s) {
    if (!std::strcmp(s, "1v1")) return 0;
    if (!std::strcmp(s, "3v3")) return 1;
    if (!std::strcmp(s, "5v5")) return 2;
    return -1;
}

struct Game {
    int side;  // 方策側の team
    int alloc;
    unsigned seed;
};

// 1 試合の得点（方策側の視点。0〜1）。win は勝敗だけ（1・0.5・0）。
double playGame(const Policy& p, int choice, const Game& g, int maxTicks, bool* win, bool* draw) {
    MatchSpec s;
    s.playersChoice = choice;
    s.level[0] = s.level[1] = 3;
    s.allocation[0] = s.allocation[1] = kAllocs[static_cast<size_t>(g.alloc)];
    s.maxTicks = maxTicks;
    s.routeSeed = g.seed;
    s.policy[g.side] = &p;
    const MatchResult r = runMatch(s);
    const int mine = r.flagshipsAlive[g.side], theirs = r.flagshipsAlive[1 - g.side];
    *win = r.winner == g.side;
    *draw = r.winner < 0;
    if (kResidual) {
        const double outcome = r.winner == g.side ? 1.0 : (r.winner < 0 ? 0.5 : 0.0);
        const double a = r.flagshipShips[g.side], o = r.flagshipShips[1 - g.side];
        return outcome + 0.5 * (a - o) / (a + o + 1.0);
    }
    if (r.winner == g.side) return 1.0;
    if (r.winner == 1 - g.side) return 0.0;
    const int maxFlags = choice == 0 ? 1 : (choice == 1 ? 3 : 5);
    return 0.5 + 0.25 * static_cast<double>(mine - theirs) / maxFlags;
}

std::vector<Game> gamesFor(unsigned seed) {
    std::vector<Game> v;
    for (int side = 0; side < 2; ++side)
        for (int a = 0; a < static_cast<int>(kAllocs.size()); ++a) v.push_back({side, a, seed});
    return v;
}

// 候補すべてを、同じ games で戦わせて平均得点を返す（スレッド並列）。
std::vector<double> evaluate(const std::vector<Policy>& cands, int choice, const std::vector<Game>& games, int maxTicks) {
    std::vector<double> sum(cands.size(), 0.0);
    const size_t total = cands.size() * games.size();
    std::vector<double> score(total, 0.0);
    std::atomic<size_t> next{0};
    auto work = [&]() {
        for (;;) {
            const size_t i = next.fetch_add(1);
            if (i >= total) return;
            bool w, d;
            score[i] = playGame(cands[i / games.size()], choice, games[i % games.size()], maxTicks, &w, &d);
        }
    };
    const unsigned n = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> th;
    for (unsigned t = 0; t < n; ++t) th.emplace_back(work);
    for (auto& t : th) t.join();
    for (size_t i = 0; i < total; ++i) sum[i / games.size()] += score[i];
    for (double& s : sum) s /= static_cast<double>(games.size());
    return sum;
}

int evalMode(int argc, char** argv) {
    if (argc < 4) return 2;
    const int choice = parseChoice(argv[2]);
    Policy p;
    if (choice < 0 || !loadPolicy(argv[3], p)) {
        std::fprintf(stderr, "読めません\n");
        return 2;
    }
    const int seeds = argc > 4 ? std::atoi(argv[4]) : 16;
    const int maxTicks = static_cast<int>((argc > 5 ? std::atof(argv[5]) : 10.0) * 60 * kTicksPerSec);
    std::vector<Game> games;
    for (int s = 0; s < seeds; ++s) {
        const std::vector<Game> g = gamesFor(static_cast<unsigned>(s));
        games.insert(games.end(), g.begin(), g.end());
    }
    std::vector<int> res(games.size() * 3, 0);  // win, draw
    std::atomic<size_t> next{0};
    auto work = [&]() {
        for (;;) {
            const size_t i = next.fetch_add(1);
            if (i >= games.size()) return;
            bool w, d;
            playGame(p, choice, games[i], maxTicks, &w, &d);
            res[i * 3] = w;
            res[i * 3 + 1] = d;
        }
    };
    const unsigned n = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> th;
    for (unsigned t = 0; t < n; ++t) th.emplace_back(work);
    for (auto& t : th) t.join();
    int wins = 0, draws = 0;
    for (size_t i = 0; i < games.size(); ++i) {
        wins += res[i * 3];
        draws += res[i * 3 + 1];
    }
    const int g = static_cast<int>(games.size());
    std::printf("方策 vs Lv4: %d 試合 勝ち %d 引き分け %d 負け %d（勝率 %.1f%%、引き分けを半分と数えて %.1f%%）\n", g, wins, draws,
                g - wins - draws, 100.0 * wins / g, 100.0 * (wins + 0.5 * draws) / g);
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    // 環境変数 EVOLVE_ALLOC="速,防,攻" なら、両チームともその配分に固定する（配分に頼らない強さを測る）
    if (const char* e = std::getenv("EVOLVE_ALLOC")) {
        int a, b, c;
        if (std::sscanf(e, "%d,%d,%d", &a, &b, &c) == 3) kAllocs = {StatusAllocation{a, b, c}};
    }
    if (argc >= 2 && !std::strcmp(argv[1], "eval")) return evalMode(argc, argv);
    if (argc < 5) {
        std::fprintf(stderr, "usage: evolve <1v1|3v3|5v5> <generations> <population> <out> [hidden=16] [sigma=0.1] [maxMinutes=10]\n"
                             "       evolve eval <1v1|3v3|5v5> <policy file> [seeds=16] [maxMinutes=10]\n");
        return 2;
    }
    const int choice = parseChoice(argv[1]);
    const int gens = std::atoi(argv[2]);
    int pop = std::atoi(argv[3]);
    pop = std::max(2, pop + pop % 2);  // 対称サンプリングのため偶数
    const std::string out = argv[4];
    const int hidden = argc > 5 ? std::atoi(argv[5]) : 16;
    const double sigma = argc > 6 ? std::atof(argv[6]) : 0.1;
    const int maxTicks = static_cast<int>((argc > 7 ? std::atof(argv[7]) : 10.0) * 60 * kTicksPerSec);
    if (choice < 0 || gens < 1) return 2;

    kResidual = std::getenv("EVOLVE_RESIDUAL") != nullptr;
    const std::vector<int> hid = hidden > 0 ? std::vector<int>{hidden} : std::vector<int>{};
    const auto build = [&](const std::vector<double>& w) { return kResidual ? makeResidualPolicy(hid, w) : makePolicy(hid, w); };
    const size_t dim = static_cast<size_t>(kResidual ? residualWeightCount(hid) : policyWeightCount(hid));
    std::vector<double> mu(dim, 0.0);
    // 環境変数 EVOLVE_BIAS0=値 なら、出力のバイアスのうちモード 0 にその値を足して始める（揺らしてもモードが変わりにくくする）
    if (const char* e = kResidual ? nullptr : std::getenv("EVOLVE_BIAS0")) mu[dim - kPolicyModes] = std::atof(e);
    std::mt19937_64 rng(12345);
    std::normal_distribution<double> gauss(0.0, 1.0);
    const double lr = 0.3;
    std::printf("重み %zu 個、集団 %d、sigma %.3f\n", dim, pop, sigma);

    for (int gen = 0; gen < gens; ++gen) {
        const std::vector<Game> games = gamesFor(static_cast<unsigned>(gen));
        std::vector<std::vector<double>> eps(static_cast<size_t>(pop), std::vector<double>(dim));
        std::vector<Policy> cands;
        cands.push_back(build(mu));  // 先頭は平均そのもの
        for (int i = 0; i < pop / 2; ++i) {
            for (size_t k = 0; k < dim; ++k) {
                const double e = gauss(rng);
                eps[static_cast<size_t>(2 * i)][k] = e;
                eps[static_cast<size_t>(2 * i + 1)][k] = -e;
            }
        }
        for (int i = 0; i < pop; ++i) {
            std::vector<double> w = mu;
            for (size_t k = 0; k < dim; ++k) w[k] += sigma * eps[static_cast<size_t>(i)][k];
            cands.push_back(build(w));
        }
        const std::vector<double> fit = evaluate(cands, choice, games, maxTicks);
        // 順位を [-0.5, 0.5] に直して、更新の向きを作る
        std::vector<int> order(static_cast<size_t>(pop));
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return fit[static_cast<size_t>(a) + 1] < fit[static_cast<size_t>(b) + 1]; });
        std::vector<double> util(static_cast<size_t>(pop));
        for (int r = 0; r < pop; ++r) util[static_cast<size_t>(order[static_cast<size_t>(r)])] = static_cast<double>(r) / (pop - 1) - 0.5;
        for (size_t k = 0; k < dim; ++k) {
            double g = 0.0;
            for (int i = 0; i < pop; ++i) g += util[static_cast<size_t>(i)] * eps[static_cast<size_t>(i)][k];
            mu[k] += lr / (pop * sigma) * sigma * g;
        }
        double mean = 0.0, best = 0.0;
        for (int i = 0; i < pop; ++i) {
            mean += fit[static_cast<size_t>(i) + 1] / pop;
            best = std::max(best, fit[static_cast<size_t>(i) + 1]);
        }
        std::printf("世代 %d: 平均の方策 %.3f、集団の平均 %.3f、最良 %.3f\n", gen + 1, fit[0], mean, best);
        std::fflush(stdout);
        if (!savePolicy(out, build(mu))) {
            std::fprintf(stderr, "保存に失敗しました\n");
            return 1;
        }
    }
    return 0;
}
