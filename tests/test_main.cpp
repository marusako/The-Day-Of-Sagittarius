#include <cstdlib>

#include "test_main.h"

// 引数なし: 全テストを実行する。番号（0 始まり）を 1 つ渡すと、そのテストだけを実行する（落ちたテストの切り分け用）。
// --names: 全テストの名前を 1 行ずつ出す。
int main(int argc, char** argv) {
    const auto& reg = testing::registry();
    if (argc >= 2 && std::string(argv[1]) == "--names") {
        for (const auto& c : reg) std::cout << c.name << "\n";
        return 0;
    }
    if (argc >= 2) {
        const size_t i = static_cast<size_t>(std::atoi(argv[1]));
        if (i >= reg.size()) return 2;
        reg[i].fn();
        return testing::failures() == 0 ? 0 : 1;
    }
    for (const auto& c : reg) {
        int before = testing::failures();
        c.fn();
        std::cout << (testing::failures() == before ? "[ OK ] " : "[FAIL] ") << c.name << "\n";
    }
    std::cout << reg.size() << " tests, " << testing::failures() << " failures\n";
    return testing::failures() == 0 ? 0 : 1;
}
