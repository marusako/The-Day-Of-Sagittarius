#include "core/rules.h"
#include "test_main.h"

using namespace tdos;

namespace {
StatusAllocation A(int s, int d, int a) { return StatusAllocation{s, d, a}; }
bool sums100(const StatusAllocation& a) { return a.speed + a.defense + a.attack == 100; }
}  // namespace

TEST(constants) {
    CHECK_EQ(kFleetShips, 15000);
    CHECK_EQ(kSquadronUnit, 700);
    CHECK_EQ(kMaxFleets, 20);
    CHECK_EQ(kMinSpeed, 0);
    CHECK_EQ(kMaxSpeed, 4);
    CHECK_EQ(kStatusTotal, 100);
}

TEST(isValidAllocation_valid) {
    CHECK(isValidAllocation(A(34, 33, 33)));
    CHECK(isValidAllocation(A(100, 0, 0)));
    CHECK(isValidAllocation(A(0, 100, 0)));
    CHECK(isValidAllocation(A(0, 0, 100)));
}

TEST(isValidAllocation_boundaries) {
    CHECK(!isValidAllocation(A(33, 33, 33)));   // 99
    CHECK(!isValidAllocation(A(34, 34, 33)));   // 101
    CHECK(!isValidAllocation(A(0, 0, 0)));
    CHECK(!isValidAllocation(A(-1, 51, 50)));   // 合計 100 でも負値
    CHECK(!isValidAllocation(A(50, 60, -10)));
    CHECK(!isValidAllocation(A(-100, 100, 100)));
}

TEST(normalize_proportional) {
    // 残り 2 値 (60:40) を 80 で按分 -> 48 / 32
    // speed を 20 に
    StatusAllocation r = normalizeAllocation(A(20, 60, 40), 0);
    CHECK_EQ(r.speed, 20);
    CHECK_EQ(r.defense, 48);
    CHECK_EQ(r.attack, 32);
    // defense を動かす: 残りは speed / attack
    r = normalizeAllocation(A(60, 20, 40), 1);
    CHECK_EQ(r.defense, 20);
    CHECK_EQ(r.speed, 48);
    CHECK_EQ(r.attack, 32);
    // attack を動かす: 残りは speed / defense
    r = normalizeAllocation(A(60, 40, 20), 2);
    CHECK_EQ(r.attack, 20);
    CHECK_EQ(r.speed, 48);
    CHECK_EQ(r.defense, 32);
    CHECK(isValidAllocation(r));
}

TEST(normalize_both_rest_zero_halves) {
    StatusAllocation r = normalizeAllocation(A(0, 0, 0), 0);  // speed=0, 残り両方 0
    CHECK_EQ(r.speed, 0);
    CHECK_EQ(r.defense, 50);
    CHECK_EQ(r.attack, 50);
    r = normalizeAllocation(A(40, 0, 0), 0);
    CHECK_EQ(r.speed, 40);
    CHECK_EQ(r.defense, 30);
    CHECK_EQ(r.attack, 30);
}

TEST(normalize_odd_remainder_goes_to_earlier_item) {
    // 残り 59 -> 先の項目 30, 後の項目 29
    StatusAllocation r = normalizeAllocation(A(41, 0, 0), 0);
    CHECK_EQ(r.speed, 41);
    CHECK_EQ(r.defense, 30);
    CHECK_EQ(r.attack, 29);
    // defense を動かす: 先の項目は speed
    r = normalizeAllocation(A(0, 41, 0), 1);
    CHECK_EQ(r.defense, 41);
    CHECK_EQ(r.speed, 30);
    CHECK_EQ(r.attack, 29);
    // attack を動かす: 先の項目は speed
    r = normalizeAllocation(A(0, 0, 41), 2);
    CHECK_EQ(r.attack, 41);
    CHECK_EQ(r.speed, 30);
    CHECK_EQ(r.defense, 29);
}

TEST(normalize_clamp) {
    StatusAllocation r = normalizeAllocation(A(150, 20, 30), 0);
    CHECK_EQ(r.speed, 100);
    CHECK_EQ(r.defense, 0);
    CHECK_EQ(r.attack, 0);
    r = normalizeAllocation(A(-5, 20, 20), 0);
    CHECK_EQ(r.speed, 0);
    CHECK_EQ(r.defense, 50);
    CHECK_EQ(r.attack, 50);
    r = normalizeAllocation(A(20, 20, 101), 2);
    CHECK_EQ(r.attack, 100);
    CHECK_EQ(r.speed, 0);
    CHECK_EQ(r.defense, 0);
}

TEST(normalize_always_valid_and_keeps_changed) {
    for (int changed = 0; changed < 3; ++changed) {
        for (int v = -10; v <= 110; ++v) {
            for (int p = 0; p <= 100; p += 7) {
                StatusAllocation in = A(0, 0, 0);
                int* f[3] = {&in.speed, &in.defense, &in.attack};
                *f[changed] = v;
                *f[(changed + 1) % 3] = p;
                *f[(changed + 2) % 3] = (p * 3) % 101;
                StatusAllocation r = normalizeAllocation(in, changed);
                CHECK(isValidAllocation(r));
                CHECK(sums100(r));
                int expect = v < 0 ? 0 : (v > 100 ? 100 : v);
                int got = changed == 0 ? r.speed : (changed == 1 ? r.defense : r.attack);
                CHECK_EQ(got, expect);
            }
        }
    }
}

TEST(fleetLabel_format) {
    CHECK_EQ(fleetLabel(1, 1), std::string("1-1"));
    CHECK_EQ(fleetLabel(1, 2), std::string("1-2"));
    CHECK_EQ(fleetLabel(2, 3), std::string("2-3"));
    CHECK_EQ(fleetLabel(1, 20), std::string("1-20"));
}

TEST(isFlagship_only_index_1) {
    CHECK(isFlagship(1));
    CHECK(!isFlagship(0));
    CHECK(!isFlagship(2));
    CHECK(!isFlagship(20));
}

TEST(clampSpeed_range) {
    CHECK_EQ(clampSpeed(-1), 0);
    CHECK_EQ(clampSpeed(0), 0);
    CHECK_EQ(clampSpeed(2), 2);
    CHECK_EQ(clampSpeed(4), 4);
    CHECK_EQ(clampSpeed(5), 4);
    CHECK_EQ(clampSpeed(1000), 4);
}

TEST(maxSquadrons_values) {
    CHECK_EQ(maxSquadrons(15000), 19);
    CHECK_EQ(maxSquadrons(13300), 19);  // 19 * 700 ちょうど
    CHECK_EQ(maxSquadrons(13299), 18);
    CHECK_EQ(maxSquadrons(1400), 2);
    CHECK_EQ(maxSquadrons(700), 1);
    CHECK_EQ(maxSquadrons(699), 0);
    CHECK_EQ(maxSquadrons(0), 0);
    CHECK_EQ(maxSquadrons(1000000), kMaxFleets - 1);
}
