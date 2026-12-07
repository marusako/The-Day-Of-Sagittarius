// 段階 107・108: 拡大の段階。段階 107 で今の ×1.75 を新しい ×1 にし、段階 108 で ×0.5・×1・×1.5・×2.0 の 4 段にした。
// 仕様は docs/plans/60-revision49.md と docs/plans/61-revision50.md。
#include <string>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev49_default_zoom_is_0_875_times_the_old_x1) {
    const double oldX1 = 2.0 * kMapViewWidth / 3600.0;  // 段階 106 までの ×1.0（当時の 1v1 の幅 3600 を基準）
    CHECK(near(kDefaultZoom, 0.875 * oldX1, 1e-12));  // 段階 111: 段階 108 までの ×0.5 が新しい ×1
    CHECK(near(kDefaultZoom * 200.0, 50.4, 0.1));  // 1 マス（200）が約 50px
}

TEST(rev49_zoom_range_is_x0_5_to_x2_5_in_steps_of_0_5) {
    CHECK(near(kZoomStep, kDefaultZoom / 2.0, 1e-12));
    CHECK(near(kZoomMin, 0.5 * kDefaultZoom, 1e-12));
    CHECK(near(kZoomMax, 2.5 * kDefaultZoom, 1e-12));
}

TEST(rev49_zoom_labels) {
    CHECK_EQ(zoomLabel(0.5 * kDefaultZoom), std::string("\xC3\x97" "0.5"));
    CHECK_EQ(zoomLabel(kDefaultZoom), std::string("\xC3\x97" "1.0"));
    CHECK_EQ(zoomLabel(1.5 * kDefaultZoom), std::string("\xC3\x97" "1.5"));
    CHECK_EQ(zoomLabel(2.0 * kDefaultZoom), std::string("\xC3\x97" "2.0"));
    CHECK_EQ(zoomLabel(2.5 * kDefaultZoom), std::string("\xC3\x97" "2.5"));
}

TEST(rev49_zoom_walks_five_levels_and_stops_at_the_ends) {
    const char* want[] = {"0.5", "1.0", "1.5", "2.0", "2.5"};
    Camera c;
    c.center = Vec2{1800.0, 3600.0};
    c.zoom = kZoomMin;
    c.viewW = 518;
    c.viewH = 580;
    for (int i = 0; i < 5; ++i) {
        CHECK(near(c.zoom, kZoomStep * (i + 1), 1e-12));
        CHECK_EQ(zoomLabel(c.zoom), std::string("\xC3\x97") + want[i]);
        zoomCamera(c, 1, Vec2{259.0, 290.0});
    }
    CHECK(near(c.zoom, kZoomMax, 1e-12));  // 6 段目は無い
    zoomCamera(c, -20, Vec2{259.0, 290.0});
    CHECK(near(c.zoom, kZoomMin, 1e-12));
}

// 等差（同じ差ずつ）で増える。
TEST(rev49_zoom_levels_are_evenly_spaced) {
    for (int i = 1; i < 5; ++i) CHECK(near((i + 1) * kZoomStep - i * kZoomStep, kZoomStep, 1e-12));
}
