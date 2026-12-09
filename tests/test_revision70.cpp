// 段階 144 B: 画面の 180 度回転（Camera::flipped など）。公開の形だけで確かめる。
#include <cmath>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "test_main.h"

using namespace tdos;

namespace {
constexpr double kEps = 1e-9;
constexpr double kPi = 3.14159265358979323846;

bool nearD(double a, double b, double eps = kEps) { return std::fabs(a - b) <= eps; }
bool nearV(Vec2 a, Vec2 b, double eps = kEps) { return nearD(a.x, b.x, eps) && nearD(a.y, b.y, eps); }

// クランプされないよう、画面よりずっと広い盤面の中央付近に置く。
Camera makeCam(bool flipped, double zoom = 0.5, int w = 800, int h = 600) {
    Camera c{Vec2{50000.0, 50000.0}, zoom, w, h};
    c.mapW = 100000.0;
    c.mapH = 100000.0;
    c.flipped = flipped;
    return c;
}
}  // namespace

// 条件 1
TEST(rev70_flipped_defaults_false_and_old_init_works) {
    Camera c{Vec2{100.0, 200.0}, 0.5, 800, 600};
    CHECK(!c.flipped);
    Camera d;
    d.center = Vec2{1.0, 2.0};
    d.zoom = 1.0;
    d.viewW = 10;
    d.viewH = 10;
    CHECK(!d.flipped);
}

TEST(rev70_unflipped_worldToScreen_unchanged) {
    Camera c = makeCam(false, 0.5);
    CHECK(nearV(worldToScreen(c, Vec2{50000.0, 50000.0}), Vec2{400.0, 300.0}));
    CHECK(nearV(worldToScreen(c, Vec2{50100.0, 50200.0}), Vec2{450.0, 400.0}));
}

// 条件 2
TEST(rev70_flipped_center_maps_to_screen_center) {
    Camera c = makeCam(true, 0.5);
    CHECK(nearV(worldToScreen(c, c.center), Vec2{400.0, 300.0}));
}

TEST(rev70_flipped_exact_values) {
    Camera c = makeCam(true, 0.5);
    // ((cx - x) * zoom + W/2, (cy - y) * zoom + H/2)
    CHECK(nearV(worldToScreen(c, Vec2{50100.0, 50200.0}), Vec2{350.0, 200.0}));
    CHECK(nearV(worldToScreen(c, Vec2{49900.0, 49800.0}), Vec2{450.0, 400.0}));
}

TEST(rev70_flipped_right_is_left_and_down_is_up) {
    Camera c = makeCam(true, 0.5);
    Vec2 s = worldToScreen(c, Vec2{50100.0, 50100.0});
    CHECK(s.x < 400.0);
    CHECK(s.y < 300.0);
    Vec2 t = worldToScreen(c, Vec2{49900.0, 49900.0});
    CHECK(t.x > 400.0);
    CHECK(t.y > 300.0);
}

TEST(rev70_roundtrip_both_orientations) {
    for (bool fl : {false, true}) {
        Camera c = makeCam(fl, 0.7, 640, 480);
        const Vec2 ws[] = {{50000.0, 50000.0}, {50123.456, 49876.5}, {49500.0, 50400.0}, {50300.0, 49700.0}};
        for (Vec2 w : ws) CHECK(nearV(screenToWorld(c, worldToScreen(c, w)), w));
        const Vec2 ss[] = {{0.0, 0.0}, {640.0, 480.0}, {123.0, 45.0}};
        for (Vec2 s : ss) CHECK(nearV(worldToScreen(c, screenToWorld(c, s)), s));
    }
}

// 条件 3
TEST(rev70_panCamera_moves_content_by_dxdy_both_orientations) {
    for (bool fl : {false, true}) {
        Camera c = makeCam(fl, 0.5);
        const Vec2 pts[] = {{50000.0, 50000.0}, {50100.0, 49900.0}, {49800.0, 50150.0}};
        for (Vec2 w : pts) {
            Camera d = c;
            Vec2 before = worldToScreen(d, w);
            panCamera(d, 30.0, -20.0);
            Vec2 after = worldToScreen(d, w);
            // 実行前に画面の (x, y) にあった点は、実行後に (x - dx, y - dy) に来る
            CHECK(nearV(after, Vec2{before.x - 30.0, before.y + 20.0}, 1e-6));
        }
        Camera e = c;
        Vec2 sp{200.0, 150.0};
        Vec2 w = screenToWorld(e, sp);
        panCamera(e, -45.0, 70.0);
        CHECK(nearV(worldToScreen(e, w), Vec2{sp.x + 45.0, sp.y - 70.0}, 1e-6));
    }
}

TEST(rev70_zoomCamera_keeps_anchor_both_orientations) {
    for (bool fl : {false, true}) {
        for (int steps : {1, 2, -1}) {
            Camera c = makeCam(fl, kDefaultZoom);
            Vec2 anchor{200.0, 450.0};
            Vec2 w = screenToWorld(c, anchor);
            double z0 = c.zoom;
            zoomCamera(c, steps, anchor);
            CHECK(c.zoom != z0);
            CHECK(nearV(worldToScreen(c, w), anchor, 1e-6));
            CHECK(nearV(screenToWorld(c, anchor), w, 1e-6));
        }
    }
}

// 条件 4
TEST(rev70_minimap_flipped_is_point_symmetric) {
    const Vec2 map{5000.0, 10000.0};
    const Vec2 ws[] = {{0.0, 0.0}, {1250.0, 2500.0}, {4000.0, 9000.0}, {2500.0, 5000.0}};
    for (Vec2 w : ws) {
        Vec2 a = worldToMinimap(w, 100, 200, map, false);
        Vec2 b = worldToMinimap(w, 100, 200, map, true);
        CHECK(nearV(b, Vec2{100.0 - a.x, 200.0 - a.y}));
        CHECK(nearV(minimapToWorld(b, 100, 200, map, true), w, 1e-6));
        CHECK(nearV(minimapToWorld(a, 100, 200, map, false), w, 1e-6));
    }
    CHECK(nearV(worldToMinimap(Vec2{0.0, 0.0}, 100, 200, map, true), Vec2{100.0, 200.0}));
}

TEST(rev70_minimap_default_args_unchanged) {
    Vec2 w{1250.0, 2500.0};
    CHECK(nearV(worldToMinimap(w, 100, 200), worldToMinimap(w, 100, 200, Vec2{5000.0, 10000.0}, false)));
    CHECK(nearV(worldToMinimap(w, 100, 200), Vec2{25.0, 50.0}));
    CHECK(nearV(minimapToWorld(Vec2{25.0, 50.0}, 100, 200), w, 1e-6));
    Vec2 m = worldToMinimap(w, 80, 160, Vec2{3000.0, 6000.0});
    CHECK(nearV(m, worldToMinimap(w, 80, 160, Vec2{3000.0, 6000.0}, false)));
}

// 条件 5
TEST(rev70_screenHeading) {
    for (double h : {0.0, 1.0, -2.5, 3.0}) {
        CHECK(nearD(screenHeading(makeCam(false), h), h));
        CHECK(nearD(screenHeading(makeCam(true), h), h + kPi));
    }
}
