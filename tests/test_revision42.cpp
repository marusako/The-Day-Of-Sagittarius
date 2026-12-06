// 段階 98: 重なるレーザーの線をずらす。仕様は docs/plans/53-revision42.md。
#include <cmath>
#include <vector>

#include "core/view.h"
#include "test_main.h"

using namespace tdos;

namespace {
bool close42(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y) < 1e-6; }
}  // namespace

TEST(rev42_separate_lines_are_not_moved) {
    const std::vector<Segment> in = {{{0, 0}, {100, 0}}, {{0, 50}, {100, 50}}, {{0, 0}, {0, 100}}, {{200, 0}, {300, 0}}};
    const std::vector<Segment> out = spreadBeams(in, 4.0);
    CHECK_EQ(out.size(), in.size());
    for (size_t i = 0; i < in.size(); ++i) CHECK(close42(out[i].a, in[i].a) && close42(out[i].b, in[i].b));
}

// 撃ち合い（同じ線の逆向き）は、離して 2 本に見える。
TEST(rev42_mutual_fire_is_drawn_side_by_side) {
    const std::vector<Segment> out = spreadBeams({{{0, 0}, {100, 0}}, {{100, 0}, {0, 0}}}, 4.0);
    CHECK(close42(out[0].a, {0, 0}) && close42(out[0].b, {100, 0}));
    CHECK(std::fabs(std::fabs(out[1].a.y) - 4.0) < 1e-6);
    CHECK(std::fabs(out[1].a.y - out[1].b.y) < 1e-6);
    CHECK(std::fabs(out[1].a.x - 100.0) < 1e-6);
}

// 3 本目は反対側へ。ほぼ同じ向き（一部が重なる）も対象。
TEST(rev42_third_overlapping_line_goes_to_the_other_side) {
    const std::vector<Segment> out = spreadBeams({{{0, 0}, {100, 0}}, {{50, 1}, {150, 1}}, {{20, 0}, {80, 0}}}, 4.0);
    CHECK(std::fabs(out[1].a.y - 5.0) < 1e-6);
    CHECK(std::fabs(out[2].a.y + 4.0) < 1e-6);
    CHECK(spreadBeams({{{5, 5}, {5, 5}}}, 4.0).size() == 1u);  // 長さ 0 でも落ちない
}
