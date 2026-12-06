// 段階 107: 拡大の段階（今の ×1.75 を新しい ×1 に、×0.25〜×1.5、0.25 刻み）。仕様は docs/plans/60-revision49.md。
#include <string>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev49_default_zoom_is_1_75_times_the_old_x1) {
    const double oldX1 = 2.0 * kMapViewWidth / mapWidthFor(1);  // 段階 106 までの ×1.0
    CHECK(near(kDefaultZoom, 1.75 * oldX1, 1e-12));
    CHECK(near(kDefaultZoom * 200.0, 100.7, 0.1));  // 1 マス（200）が約 100px
}

TEST(rev49_zoom_range_is_min_to_x1_5_in_steps_of_0_25) {
    CHECK(near(kZoomStep, kDefaultZoom / 4.0, 1e-12));
    CHECK(near(kZoomMin, kMapViewWidth / mapWidthFor(1), 1e-12));  // 最小は 1v1 の横幅ちょうど
    CHECK(near(kZoomMax, 1.5 * kDefaultZoom, 1e-12));
    CHECK(near(kZoomMin * mapWidthFor(1), kMapViewWidth, 1e-9));  // 最小で 1v1 の横幅が MAP の幅にちょうど入る
}

TEST(rev49_zoom_labels) {
    CHECK_EQ(zoomLabel(kDefaultZoom), std::string("\xC3\x97" "1.0"));
    CHECK_EQ(zoomLabel(kZoomMin), std::string("\xC3\x97" "0.29"));
    CHECK_EQ(zoomLabel(kZoomMax), std::string("\xC3\x97" "1.5"));
    CHECK_EQ(zoomLabel(5 * kZoomStep), std::string("\xC3\x97" "1.25"));
}

TEST(rev49_zoom_steps_stop_at_the_ends) {
    Camera c;
    c.center = Vec2{1800.0, 3600.0};
    c.zoom = kDefaultZoom;
    c.viewW = 518;
    c.viewH = 580;
    zoomCamera(c, 1, Vec2{259.0, 290.0});
    CHECK(near(c.zoom, 5 * kZoomStep, 1e-12));  // ×1.25
    zoomCamera(c, 10, Vec2{259.0, 290.0});
    CHECK(near(c.zoom, kZoomMax, 1e-12));
    zoomCamera(c, -20, Vec2{259.0, 290.0});
    CHECK(near(c.zoom, kZoomMin, 1e-12));
}
