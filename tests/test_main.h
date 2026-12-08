// 最小のテストランナー（外部ライブラリなし）。
// TEST(name) { CHECK(cond); CHECK_EQ(a, b); } で登録し（時間のかかるものは TEST_HEAVY）、main は test_main.cpp に 1 つだけ置く。
#pragma once
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace testing {

struct Case {
    const char* name;
    void (*fn)();
    bool heavy;  // true なら、TDOS_HEAVY_TESTS=1 のときだけ走る
};

inline std::vector<Case>& registry() {
    static std::vector<Case> r;
    return r;
}

inline int& failures() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, void (*fn)(), bool heavy = false) { registry().push_back({name, fn, heavy}); }
};

inline void reportFailure(const char* file, int line, const std::string& msg) {
    ++failures();
    std::cerr << file << ":" << line << ": FAILED: " << msg << "\n";
}

}  // namespace testing

#define TEST(name)                                                   \
    static void test_##name();                                       \
    static ::testing::Registrar registrar_##name(#name, &test_##name); \
    static void test_##name()

// 対戦を丸ごと回すような、時間のかかるテスト用。ふだんは飛ばす。
#define TEST_HEAVY(name)                                                   \
    static void test_##name();                                             \
    static ::testing::Registrar registrar_##name(#name, &test_##name, true); \
    static void test_##name()

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) ::testing::reportFailure(__FILE__, __LINE__, #cond);    \
    } while (0)

#define CHECK_EQ(a, b)                                                       \
    do {                                                                     \
        auto va_ = (a);                                                      \
        auto vb_ = (b);                                                      \
        if (!(va_ == vb_)) {                                                 \
            std::ostringstream os_;                                          \
            os_ << #a << " == " << #b << " (" << va_ << " vs " << vb_ << ")"; \
            ::testing::reportFailure(__FILE__, __LINE__, os_.str());         \
        }                                                                    \
    } while (0)
