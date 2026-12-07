// 評価表のツール: CPU Lv1〜4 の全組み合わせを画面なしで戦わせ、勝率を Markdown の表で出す。
// 使い方: arena <1v1|3v3|5v5> [maxMinutes]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <utility>
#include <vector>

#include "core/match.h"
#include "core/setup.h"

using namespace tdos;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: arena <1v1|3v3|5v5> [maxMinutes]\n");
        return 2;
    }
    int choice = -1;
    if (!std::strcmp(argv[1], "1v1")) choice = 0;
    else if (!std::strcmp(argv[1], "3v3")) choice = 1;
    else if (!std::strcmp(argv[1], "5v5")) choice = 2;
    if (choice < 0) {
        std::fprintf(stderr, "usage: arena <1v1|3v3|5v5> [maxMinutes]\n");
        return 2;
    }
    double minutes = 25.0;
    if (argc >= 3) minutes = std::atof(argv[2]);
    if (minutes <= 0.0) minutes = 25.0;
    const int maxTicks = static_cast<int>(minutes * 60.0 * kTicksPerSec);

    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {30, 30, 40}, {20, 30, 50}, {40, 40, 20}};
    std::vector<std::pair<int, int>> pairs;
    for (int a = 0; a < kAiCount; ++a)
        for (int b = a; b < kAiCount; ++b) pairs.emplace_back(a, b);

    std::vector<PairingResult> results(pairs.size());
    std::vector<std::thread> threads;
    for (size_t i = 0; i < pairs.size(); ++i)
        threads.emplace_back([&, i] { results[i] = runPairing(choice, pairs[i].first, pairs[i].second, allocs, maxTicks); });
    for (std::thread& t : threads) t.join();

    std::printf("| A の Lv | B の Lv | 試合数 | A 勝 | B 勝 | 引き分け | 平均決着秒 |\n");
    std::printf("|---|---|---|---|---|---|---|\n");
    for (size_t i = 0; i < pairs.size(); ++i) {
        const PairingResult& r = results[i];
        const double avg = r.games > 0 ? static_cast<double>(r.totalTicks) / r.games / kTicksPerSec : 0.0;
        std::printf("| Lv%d | Lv%d | %d | %d | %d | %d | %.1f |\n", pairs[i].first + 1, pairs[i].second + 1, r.games,
                    r.winsA, r.winsB, r.draws, avg);
    }
    return 0;
}
