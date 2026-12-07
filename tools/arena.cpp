// 評価表のツール: CPU Lv1〜4 の全組み合わせを画面なしで戦わせ、勝率を Markdown の表で出す。
// 使い方: arena <1v1|3v3|5v5> [maxMinutes]
//         arena duel <1v1|3v3|5v5> <Lv 1〜4> <A の設定> <B の設定> [maxMinutes]
//   設定は unitLimit=10,leaderStandoff=1.6 のような「名前=値」のカンマ区切り。- なら既定。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/match.h"
#include "core/setup.h"

using namespace tdos;

namespace {
int parseChoice(const char* s) {
    if (!std::strcmp(s, "1v1")) return 0;
    if (!std::strcmp(s, "3v3")) return 1;
    if (!std::strcmp(s, "5v5")) return 2;
    return -1;
}

// 「名前=値,名前=値」を CpuOptions に読む。"-" は既定。知らない名前や読めない値は false。
bool parseOptions(const std::string& text, CpuOptions& out) {
    out = CpuOptions();
    if (text == "-") return true;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find(',', pos);
        if (end == std::string::npos) end = text.size();
        const std::string item = text.substr(pos, end - pos);
        pos = end + 1;
        const size_t eq = item.find('=');
        if (eq == std::string::npos || eq == 0 || eq + 1 >= item.size()) return false;
        const std::string name = item.substr(0, eq), value = item.substr(eq + 1);
        char* tail = nullptr;
        const double v = std::strtod(value.c_str(), &tail);
        if (*tail != '\0') return false;
        if (name == "unitLimit") out.unitLimit = static_cast<int>(v);
        else if (name == "leaderStandoff") out.leaderStandoffRatio = v;
        else return false;
    }
    return true;
}

int duel(int argc, char** argv) {
    const char* usage = "usage: arena duel <1v1|3v3|5v5> <Lv 1-4> <A options> <B options> [maxMinutes]\n";
    if (argc < 6) {
        std::fprintf(stderr, "%s", usage);
        return 2;
    }
    const int choice = parseChoice(argv[2]);
    const int lv = std::atoi(argv[3]);
    Contender a, b;
    if (choice < 0 || lv < 1 || lv > kAiCount || !parseOptions(argv[4], a.options) || !parseOptions(argv[5], b.options)) {
        std::fprintf(stderr, "%s", usage);
        return 2;
    }
    a.level = b.level = lv - 1;
    double minutes = 25.0;
    if (argc >= 7) minutes = std::atof(argv[6]);
    if (minutes <= 0.0) minutes = 25.0;
    const int maxTicks = static_cast<int>(minutes * 60.0 * kTicksPerSec);
    const std::vector<StatusAllocation> allocs = {{34, 33, 33}, {30, 30, 40}, {20, 30, 50}, {40, 40, 20}};
    const PairingResult r = runPairing(choice, a, b, allocs, maxTicks);
    const double avg = r.games > 0 ? static_cast<double>(r.totalTicks) / r.games / kTicksPerSec : 0.0;
    std::printf("| A の設定 | B の設定 | 試合数 | A 勝 | B 勝 | 引き分け | 平均決着秒 |\n");
    std::printf("|---|---|---|---|---|---|---|\n");
    std::printf("| %s | %s | %d | %d | %d | %d | %.1f |\n", argv[4], argv[5], r.games, r.winsA, r.winsB, r.draws, avg);
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && !std::strcmp(argv[1], "duel")) return duel(argc, argv);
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
