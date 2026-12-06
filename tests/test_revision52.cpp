// 段階 110（修正 52）: マップの大きさは 4 の倍数のマス数。MAP にもミニマップと同じ 4 等分の太い線を引く（位置の計算）。
// 仕様は docs/plans/63-revision52.md。
#include <cmath>

#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

TEST(rev52_every_map_size_is_a_multiple_of_4_cells) {
    for (int n : {1, 3, 5, 0, 2, 4, 99}) {
        const double w = mapWidthFor(n) / kGridStep;
        const double h = mapHeightFor(n) / kGridStep;
        CHECK(near(w, std::round(w)) && static_cast<int>(std::round(w)) % 4 == 0);
        CHECK(near(h, std::round(h)) && static_cast<int>(std::round(h)) % 4 == 0);
    }
}

TEST(rev52_map_sizes_in_cells) {
    CHECK(near(mapWidthFor(1) / kGridStep, 20.0));
    CHECK(near(mapHeightFor(1) / kGridStep, 36.0));
    CHECK(near(mapWidthFor(3) / kGridStep, 28.0));
    CHECK(near(mapHeightFor(3) / kGridStep, 52.0));
    CHECK(near(mapWidthFor(5) / kGridStep, 44.0));
    CHECK(near(mapHeightFor(5) / kGridStep, 64.0));
}

TEST(rev52_quarter_lines_sit_on_cell_lines) {
    for (int n : {1, 3, 5}) {
        const QuarterLines q = quarterLines(Vec2{mapWidthFor(n), mapHeightFor(n)});
        for (int i = 0; i < 3; ++i) {
            CHECK(near(q.x[i], mapWidthFor(n) * (i + 1) / 4.0));
            CHECK(near(q.y[i], mapHeightFor(n) * (i + 1) / 4.0));
            CHECK(near(std::fmod(q.x[i], kGridStep), 0.0));  // 1 マスの線の上に重なる
            CHECK(near(std::fmod(q.y[i], kGridStep), 0.0));
        }
    }
}

TEST(rev52_zoom_x1_keeps_about_100px_per_cell) {
    CHECK(near(kDefaultZoom * kGridStep, 50.4, 0.1));  // マップの幅が変わっても ×1 の大きさは変わらない（段階 111 で 1 マス約 50px）
}

TEST(rev52_base_positions_follow_the_height) {
    for (int n : {1, 3, 5}) {
        CHECK(near(enemyBaseYFor(n), mapHeightFor(n) * 0.1));
        CHECK(near(allyBaseYFor(n), mapHeightFor(n) * 0.9));
    }
}
