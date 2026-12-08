// 出撃配分の総当たり。同じ CPU（Lv4）どうしで配分だけを変え、配分ごとの平均勝率を出す。
// バランスを変えたあとに走らせて、CPU Lv5 の配分（setup.h の kLv5Allocation）を見直すための道具。
// 使い方: alloc [1v1|3v3|5v5=3v3] [道の種の数=4]
// ビルド: g++ -std=c++17 -O2 -Isrc src/core/*.cpp tools/alloc.cpp -pthread -o alloc
// 配分は均等（34/33/33）と、20 刻みの全 21 通り。勝率の分母には引き分けも入る。
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include "core/match.h"
#include "core/tuning.h"

using namespace tdos;

int main(int argc, char** argv) {
    const std::string form = argc > 1 ? argv[1] : "3v3";
    const int choice = form == "1v1" ? 0 : form == "3v3" ? 1 : form == "5v5" ? 2 : -1;
    const int seeds = argc > 2 ? std::atoi(argv[2]) : 4;
    if (choice < 0 || seeds < 1) {
        std::fprintf(stderr, "使い方: alloc [1v1|3v3|5v5] [道の種の数]\n");
        return 2;
    }

    std::vector<StatusAllocation> allocs = {{34, 33, 33}};
    for (int s = 0; s <= 100; s += 20)
        for (int d = 0; s + d <= 100; d += 20) allocs.push_back({s, d, 100 - s - d});
    const int n = static_cast<int>(allocs.size());

    // 順番のある組をすべて戦わせるので、陣地の入れ替えも含まれる。
    struct Game {
        int a, b, seed;
    };
    std::vector<Game> games;
    for (int a = 0; a < n; ++a)
        for (int b = 0; b < n; ++b)
            if (a != b)
                for (int s = 0; s < seeds; ++s) games.push_back({a, b, s});

    std::vector<int> winner(games.size());
    std::atomic<size_t> next{0};
    auto work = [&]() {
        for (size_t i = next.fetch_add(1); i < games.size(); i = next.fetch_add(1)) {
            MatchSpec m;
            m.playersChoice = choice;
            m.level[0] = m.level[1] = 3;  // Lv4
            m.allocation[0] = allocs[games[i].a];
            m.allocation[1] = allocs[games[i].b];
            m.maxTicks = 10 * 60 * kTicksPerSec;
            m.routeSeed = static_cast<unsigned>(games[i].seed);
            winner[i] = runMatch(m).winner;
        }
    };
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < std::max(1u, std::thread::hardware_concurrency()); ++t) threads.emplace_back(work);
    for (auto& t : threads) t.join();

    std::vector<int> wins(n, 0), played(n, 0);
    for (size_t i = 0; i < games.size(); ++i) {
        ++played[games[i].a];
        ++played[games[i].b];
        if (winner[i] == 0) ++wins[games[i].a];
        if (winner[i] == 1) ++wins[games[i].b];
    }
    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(),
                     [&](int x, int y) { return wins[x] * played[y] > wins[y] * played[x]; });
    std::printf("%s: 速/防/攻と平均勝率（%d 配分の総当たり、1 配分あたり %d 試合）\n", form.c_str(), n, played[0]);
    for (int i : order)
        std::printf("%3d/%3d/%3d  %5.1f%%\n", allocs[i].speed, allocs[i].defense, allocs[i].attack,
                    100.0 * wins[i] / played[i]);
}
