#include "core/rules.h"
#include "test_main.h"

using namespace tdos;

namespace {
StatusAllocation A(int s, int d, int a) { return StatusAllocation{s, d, a}; }
}  // namespace

TEST(constants) {
    CHECK_EQ(kFleetShips, 15000);
    CHECK_EQ(kSquadronUnit, 500);
    CHECK_EQ(kMaxFleets, 20);
    CHECK_EQ(kMinSpeed, 0);
    CHECK_EQ(kMaxSpeed, 4);  // 段階 108: 旗艦は 0〜4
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
    CHECK_EQ(clampSpeed(6), 4);
    CHECK_EQ(clampSpeed(1000), 4);
}

TEST(maxSquadrons_values) {
    CHECK_EQ(maxSquadrons(15000), 19);
    CHECK_EQ(maxSquadrons(9500), 19);  // 19 * 500 ちょうど
    CHECK_EQ(maxSquadrons(9499), 18);
    CHECK_EQ(maxSquadrons(1000), 2);
    CHECK_EQ(maxSquadrons(500), 1);
    CHECK_EQ(maxSquadrons(499), 0);
    CHECK_EQ(maxSquadrons(0), 0);
    CHECK_EQ(maxSquadrons(1000000), kMaxFleets - 1);
}
