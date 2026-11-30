#include "test_main.h"

int main() {
    for (const auto& c : testing::registry()) {
        int before = testing::failures();
        c.fn();
        std::cout << (testing::failures() == before ? "[ OK ] " : "[FAIL] ") << c.name << "\n";
    }
    std::cout << testing::registry().size() << " tests, " << testing::failures() << " failures\n";
    return testing::failures() == 0 ? 0 : 1;
}
