// 段階 36: マップ 3 段階（1 対 1 = 5000x10000、3 対 3 = 8000x14000、5 対 5 = 12000x18000）。
// 仕様は docs/plans/23-revision12.md の段階 36。
#include <cmath>
#include <string>

#include "core/ai.h"
#include "core/save.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"
#include "core/view.h"

using namespace tdos;
using namespace simtest;

namespace {
bool nearV(Vec2 a, Vec2 b, double eps = 1e-9) { return near(a.x, b.x, eps) && near(a.y, b.y, eps); }

Camera camWith(Vec2 center, double zoom, double mw, double mh) {
    Camera c;
    c.center = center;
    c.zoom = zoom;
    c.viewW = 800;
    c.viewH = 600;
    c.mapW = mw;
    c.mapH = mh;
    return c;
}
}  // namespace

// ---- 寸法の関数 ----

TEST(tier_dimensions_for_1_3_5) {
    CHECK(near(mapWidthFor(1), 5000.0));
    CHECK(near(mapHeightFor(1), 10000.0));
    CHECK(near(mapWidthFor(3), 8000.0));
    CHECK(near(mapHeightFor(3), 14000.0));
    CHECK(near(mapWidthFor(5), 12000.0));
    CHECK(near(mapHeightFor(5), 18000.0));
}

TEST(tier_other_counts_use_the_1v1_size) {
    for (int n : {-3, 0, 2, 4, 6, 7, 99}) {
        CHECK(near(mapWidthFor(n), 5000.0));
        CHECK(near(mapHeightFor(n), 10000.0));
    }
}

TEST(tier_base_y_is_10_and_90_percent_of_height) {
    for (int n : {1, 2, 3, 4, 5}) {
        CHECK(near(enemyBaseYFor(n), mapHeightFor(n) * 0.1));
        CHECK(near(allyBaseYFor(n), mapHeightFor(n) * 0.9));
    }
    CHECK(near(enemyBaseYFor(1), 1000.0));
    CHECK(near(allyBaseYFor(1), 9000.0));
    CHECK(near(enemyBaseYFor(3), 1400.0));
    CHECK(near(allyBaseYFor(3), 12600.0));
    CHECK(near(enemyBaseYFor(5), 1800.0));
    CHECK(near(allyBaseYFor(5), 16200.0));
}

// ---- Battle の寸法 ----

TEST(tier_battle_reports_dimensions_per_players) {
    for (int n : {1, 2, 3, 4, 5}) {
        Battle b(fastConfig(n));
        CHECK(near(b.mapW(), mapWidthFor(n)));
        CHECK(near(b.mapH(), mapHeightFor(n)));
        CHECK(near(b.enemyBaseY(), enemyBaseYFor(n)));
        CHECK(near(b.allyBaseY(), allyBaseYFor(n)));
    }
    Battle d{BattleConfig{}};
    CHECK(near(d.mapW(), 5000.0));
    CHECK(near(d.mapH(), 10000.0));
}

TEST(tier_layout_3v3_is_centered_in_8000_wide_map) {
    Battle b(fastConfig(3));
    const double expectX[3] = {4000.0, 2000.0, 6000.0};
    for (int i = 0; i < 6; ++i) {
        const Fleet& f = F(b, i);
        CHECK(near(f.pos.x, expectX[i % 3]));
        CHECK(near(f.pos.y, f.team == 0 ? 12600.0 : 1400.0));
    }
}

TEST(tier_layout_5v5_is_centered_in_12000_wide_map) {
    Battle b(fastConfig(5));
    const double expectX[5] = {6000.0, 4000.0, 8000.0, 2000.0, 10000.0};
    for (int i = 0; i < 10; ++i) {
        const Fleet& f = F(b, i);
        CHECK(near(f.pos.x, expectX[i % 5]));
        CHECK(near(f.pos.y, f.team == 0 ? 16200.0 : 1800.0));
    }
}

TEST(tier_layout_1v1_and_2v2_use_5000x10000) {
    Battle b(fastConfig(1));
    CHECK(near(F(b, 0).pos.x, 2500.0));
    CHECK(near(F(b, 0).pos.y, 9000.0));
    CHECK(near(F(b, 1).pos.y, 1000.0));
    Battle c(fastConfig(2));
    CHECK(near(F(c, 0).pos.x, 2500.0));
    CHECK(near(F(c, 0).pos.y, 9000.0));
    CHECK(near(F(c, 2).pos.y, 1000.0));
}

// ---- clamp ----

TEST(tier_warp_and_destination_clamp_to_each_size) {
    struct Case { int n; double w, h; };
    for (Case c : {Case{1, 5000.0, 10000.0}, Case{3, 8000.0, 14000.0}, Case{5, 12000.0, 18000.0}}) {
        Battle b(fastConfig(c.n));
        CHECK(b.warpFleet(0, Vec2{c.w + 5000.0, c.h + 5000.0}));
        CHECK(near(F(b, 0).pos.x, c.w));
        CHECK(near(F(b, 0).pos.y, c.h));
        CHECK(b.warpFleet(0, Vec2{-10.0, -10.0}));
        CHECK(near(F(b, 0).pos.x, 0.0));
        CHECK(near(F(b, 0).pos.y, 0.0));
        CHECK(b.setDestination(0, Vec2{c.w + 1.0e6, c.h + 1.0e6}));
        CHECK(near(F(b, 0).dest.x, c.w));
        CHECK(near(F(b, 0).dest.y, c.h));
    }
}

TEST(tier_points_inside_the_bigger_map_are_not_clamped) {
    Battle b(fastConfig(5));
    CHECK(b.warpFleet(0, Vec2{11000.0, 17000.0}));
    CHECK(near(F(b, 0).pos.x, 11000.0));
    CHECK(near(F(b, 0).pos.y, 17000.0));
    Battle c(fastConfig(1));
    CHECK(c.warpFleet(0, Vec2{4900.0, 9900.0}));
    CHECK(near(F(c, 0).pos.x, 4900.0));
    CHECK(near(F(c, 0).pos.y, 9900.0));
    CHECK(c.warpFleet(0, Vec2{5100.0, 10100.0}));
    CHECK(near(F(c, 0).pos.x, 5000.0));
    CHECK(near(F(c, 0).pos.y, 10000.0));
}

TEST(tier_fleet_stays_inside_3v3_map_while_moving) {
    Battle b(fastConfig(3));
    b.setDestination(0, Vec2{20000.0, 30000.0});
    for (int i = 0; i < 20 * kTicksPerSec; ++i) {
        b.tick();
        CHECK(F(b, 0).pos.x >= 0.0 && F(b, 0).pos.x <= 8000.0);
        CHECK(F(b, 0).pos.y >= 0.0 && F(b, 0).pos.y <= 14000.0);
    }
}

// ---- 弾の場外判定 ----

TEST(tier_shell_flying_past_1v1_old_height_is_kept) {
    // 旧マップ（高さ 8000）の外でも、新マップ（高さ 10000）の内なら弾は消えない
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 9000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 8940.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK(b.warpFleet(1, Vec2{2500.0, 5000.0}));  // 撃ったあと目標は離れる
    CHECK(b.warpFleet(0, Vec2{2500.0, 9000.0}));
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK_EQ(b.shells().size(), 1u);
}

TEST(tier_shell_leaves_5v5_map_at_its_right_edge) {
    BattleConfig c = makeConfig(5, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{11940.0, 9000.0}));
    CHECK(b.warpFleet(5, Vec2{12000.0, 9000.0}));
    CHECK(b.fireCannon(0, 5));
    CHECK(b.warpFleet(5, Vec2{6000.0, 9000.0}));  // 撃ったあと目標は遠くへ
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK_EQ(b.shells().size(), 1u);  // まだ x が 12000 以下（マップ内）
    for (int i = 0; i < 4; ++i) b.tick();
    CHECK(b.shells().empty());  // 12000 を超えて消える
}

// ---- 初期配置と CPU ----

TEST(tier_cpu_scouts_head_to_the_enemy_base_of_3v3_map) {
    Battle b(fastConfig(3));
    runAi(b, 0, 1);
    int checked = 0;
    for (const Fleet& f : b.fleets()) {
        if (f.team != 0 || f.player != 1 || f.index < 2) continue;
        CHECK(f.hasDest);
        CHECK(near(f.dest.y, enemyBaseYFor(3)));
        CHECK(f.dest.x > 0.0 && f.dest.x < 8000.0);
        ++checked;
    }
    CHECK(checked >= 1);
}

// ---- スナップショットとセーブ ----

TEST(tier_snapshot_roundtrip_keeps_dimensions) {
    for (int n : {1, 3, 5}) {
        Battle a(fastConfig(n));
        BattleSnapshot s = a.snapshot();
        Battle r(BattleConfig{});
        CHECK(Battle::fromSnapshot(s, r));
        CHECK(near(r.mapW(), mapWidthFor(n)));
        CHECK(near(r.mapH(), mapHeightFor(n)));
        CHECK(near(r.enemyBaseY(), enemyBaseYFor(n)));
        CHECK(near(r.allyBaseY(), allyBaseYFor(n)));
    }
}

TEST(tier_save_text_roundtrip_keeps_dimensions_and_version) {
    Battle a(fastConfig(3));
    a.setDestination(0, Vec2{4000.0, 12000.0});
    runSeconds(a, 2.0);
    SaveData d;
    d.battle = a.snapshot();
    std::string t = serializeSave(d);
    CHECK(t.rfind("TDOS-SAVE 6\n", 0) == 0);  // 形式は変えない
    SaveData p;
    std::string err;
    CHECK(parseSave(t, p, &err));
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, r));
    CHECK(near(r.mapW(), 8000.0));
    CHECK(near(r.mapH(), 14000.0));
    CHECK_EQ(r.fleets().size(), a.fleets().size());
}

// ---- Camera ----

TEST(tier_camera_defaults_to_1v1_size) {
    Camera c;
    CHECK(near(c.mapW, 5000.0));
    CHECK(near(c.mapH, 10000.0));
    Camera d{Vec2{100.0, 200.0}, 0.5, 800, 600};  // 既存の集成体初期化
    CHECK(near(d.mapW, 5000.0));
    CHECK(near(d.mapH, 10000.0));
}

TEST(tier_centerCamera_clamps_with_camera_map_size) {
    Camera c = camWith(Vec2{6000.0, 9000.0}, 0.5, 12000.0, 18000.0);  // 半幅 800、半高 600
    centerCamera(c, Vec2{99999.0, 99999.0});
    CHECK(nearV(c.center, Vec2{11200.0, 17400.0}));
    centerCamera(c, Vec2{-5.0, -5.0});
    CHECK(nearV(c.center, Vec2{800.0, 600.0}));
    centerCamera(c, Vec2{9000.0, 15000.0});  // 旧 5000x10000 の外でも新しいマップの内
    CHECK(nearV(c.center, Vec2{9000.0, 15000.0}));
    Camera d = camWith(Vec2{4000.0, 7000.0}, 0.5, 8000.0, 14000.0);
    centerCamera(d, Vec2{99999.0, 99999.0});
    CHECK(nearV(d.center, Vec2{7200.0, 13400.0}));
}

TEST(tier_panCamera_clamps_with_camera_map_size) {
    Camera c = camWith(Vec2{6000.0, 9000.0}, 0.5, 12000.0, 18000.0);
    panCamera(c, 1.0e6, 1.0e6);
    CHECK(nearV(c.center, Vec2{11200.0, 17400.0}));
    panCamera(c, -1.0e7, -1.0e7);
    CHECK(nearV(c.center, Vec2{800.0, 600.0}));
}

TEST(tier_zoomCamera_clamps_with_camera_map_size) {
    // zoom 0.1 の半幅 4000・半高 3000。8000x14000 では x は中央 4000 に固定、y は [3000, 11000]。
    Camera c = camWith(Vec2{4000.0, 12000.0}, 0.5, 8000.0, 14000.0);
    for (int i = 0; i < 9; ++i) zoomCamera(c, -1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.1);
    CHECK(near(c.center.x, 4000.0, 1e-6));
    CHECK(c.center.y >= 3000.0 - 1e-6 && c.center.y <= 11000.0 + 1e-6);
    // 12000x18000 の右下端でのズームイン後も、画面がマップ内に収まる
    Camera d = camWith(Vec2{11200.0, 17400.0}, 0.5, 12000.0, 18000.0);
    zoomCamera(d, 2, Vec2{800.0, 600.0});
    CHECK_EQ(d.zoom, 0.7);
    CHECK(near(d.center.x, 12000.0 - 400.0 / 0.7, 1e-6));
    CHECK(near(d.center.y, 18000.0 - 300.0 / 0.7, 1e-6));
}

TEST(tier_screenToWorld_is_not_affected_by_map_size) {
    Camera c = camWith(Vec2{6000.0, 9000.0}, 0.5, 12000.0, 18000.0);
    CHECK(nearV(screenToWorld(c, Vec2{400.0, 300.0}), Vec2{6000.0, 9000.0}));
    CHECK(nearV(screenToWorld(c, Vec2{450.0, 400.0}), Vec2{6100.0, 9200.0}));
}

// ---- ミニマップ ----

TEST(tier_minimap_default_map_size_is_5000x10000) {
    CHECK(nearV(worldToMinimap(Vec2{5000.0, 10000.0}, 100, 200), Vec2{100.0, 200.0}));
    CHECK(nearV(worldToMinimap(Vec2{2500.0, 5000.0}, 100, 200), Vec2{50.0, 100.0}));
    CHECK(nearV(minimapToWorld(Vec2{100.0, 200.0}, 100, 200), Vec2{5000.0, 10000.0}));
}

TEST(tier_minimap_with_map_size_argument) {
    const Vec2 big{12000.0, 18000.0};
    CHECK(nearV(worldToMinimap(Vec2{12000.0, 18000.0}, 100, 150, big), Vec2{100.0, 150.0}));
    CHECK(nearV(worldToMinimap(Vec2{6000.0, 9000.0}, 100, 150, big), Vec2{50.0, 75.0}));
    CHECK(nearV(worldToMinimap(Vec2{3000.0, 13500.0}, 100, 150, big), Vec2{25.0, 112.5}));
    CHECK(nearV(minimapToWorld(Vec2{25.0, 112.5}, 100, 150, big), Vec2{3000.0, 13500.0}));
    const Vec2 mid{8000.0, 14000.0};
    CHECK(nearV(worldToMinimap(Vec2{8000.0, 14000.0}, 80, 140, mid), Vec2{80.0, 140.0}));
}

TEST(tier_minimap_roundtrip_with_map_size) {
    const Vec2 sizes[] = {{5000.0, 10000.0}, {8000.0, 14000.0}, {12000.0, 18000.0}};
    for (Vec2 sz : sizes) {
        const Vec2 pts[] = {{0.0, 0.0}, {sz.x, sz.y}, {1234.5, 3210.25}, {sz.x - 1.0, sz.y / 3.0}};
        for (Vec2 p : pts) CHECK(nearV(minimapToWorld(worldToMinimap(p, 120, 300, sz), 120, 300, sz), p, 1e-7));
        const Vec2 ms[] = {{0.0, 0.0}, {60.0, 150.0}, {120.0, 300.0}, {7.5, 299.0}};
        for (Vec2 m : ms) CHECK(nearV(worldToMinimap(minimapToWorld(m, 120, 300, sz), 120, 300, sz), m, 1e-7));
    }
}

TEST(tier_minimapToWorld_clamps_to_given_map_size) {
    const Vec2 sz{12000.0, 18000.0};
    CHECK(nearV(minimapToWorld(Vec2{-5.0, 400.0}, 100, 200, sz), Vec2{0.0, 18000.0}));
    CHECK(nearV(minimapToWorld(Vec2{150.0, -1.0}, 100, 200, sz), Vec2{12000.0, 0.0}));
}
