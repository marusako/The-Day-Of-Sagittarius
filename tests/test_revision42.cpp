// 段階 98: 重なるレーザーの線。段階 108 で「ずらす」をやめ、敵味方の線が重なったら黄色にする（その判定）。
#include <cmath>
#include <vector>

#include "core/view.h"
#include "test_main.h"

using namespace tdos;

namespace {
bool close42(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y) < 1e-6; }
}  // namespace

TEST(rev42_separate_lines_are_not_marked) {
    const std::vector<Segment> in = {{{0, 0}, {100, 0}}, {{0, 50}, {100, 50}}, {{0, 0}, {0, 100}}, {{200, 0}, {300, 0}}};
    const std::vector<char> out = overlappingOpposingBeams(in, {0, 1, 0, 1}, 4.0);
    CHECK_EQ(out.size(), in.size());
    for (char c : out) CHECK_EQ(int(c), 0);
}

// 撃ち合い（同じ線の逆向き）は、両方が重なり。
TEST(rev42_mutual_fire_overlaps) {
    const std::vector<char> out = overlappingOpposingBeams({{{0, 0}, {100, 0}}, {{100, 0}, {0, 0}}}, {0, 1}, 4.0);
    CHECK_EQ(int(out[0]), 1);
    CHECK_EQ(int(out[1]), 1);
}

// 同じ team の線どうしは重なっていても印を付けない。ほぼ同じ向き（一部が重なる）の敵の線は対象。
TEST(rev42_only_opposing_teams_count) {
    const std::vector<char> same = overlappingOpposingBeams({{{0, 0}, {100, 0}}, {{20, 0}, {80, 0}}}, {0, 0}, 4.0);
    CHECK_EQ(int(same[0]), 0);
    CHECK_EQ(int(same[1]), 0);
    const std::vector<char> out = overlappingOpposingBeams({{{0, 0}, {100, 0}}, {{50, 1}, {150, 1}}, {{0, 30}, {100, 30}}}, {0, 1, 0}, 4.0);
    CHECK_EQ(int(out[0]), 1);
    CHECK_EQ(int(out[1]), 1);
    CHECK_EQ(int(out[2]), 0);
    CHECK(overlappingOpposingBeams({{{5, 5}, {5, 5}}}, {0}, 4.0).size() == 1u);  // 長さ 0 でも落ちない
}

// 端だけが触れる（重なりが gap 以下）ものは重なりとしない。
TEST(rev42_touching_ends_are_not_overlap) {
    const std::vector<char> out = overlappingOpposingBeams({{{0, 0}, {100, 0}}, {{100, 0}, {200, 0}}}, {0, 1}, 4.0);
    CHECK_EQ(int(out[0]), 0);
    CHECK_EQ(int(out[1]), 0);
}
