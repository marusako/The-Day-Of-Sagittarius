// 段階 3: 画面の頭脳（src/core/view.h）。座標変換・選択・命令・文字列を、公開の形だけで確かめる。
#include <cmath>
#include <string>

#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
constexpr double kEps = 1e-9;

Camera makeCam(Vec2 center, double zoom, int w = 800, int h = 600) {
    Camera c;
    c.center = center;
    c.zoom = zoom;
    c.viewW = w;
    c.viewH = h;
    return c;
}

bool nearV(Vec2 a, Vec2 b, double eps = kEps) { return near(a.x, b.x, eps) && near(a.y, b.y, eps); }

Fleet mkFleet(int team, int player, int index, int ships, int speed, int missiles) {
    Fleet f{};
    f.id = 0;
    f.team = team;
    f.player = player;
    f.index = index;
    f.ships = ships;
    f.pos = Vec2{0.0, 0.0};
    f.dest = Vec2{0.0, 0.0};
    f.hasDest = false;
    f.speedLevel = speed;
    f.missiles = missiles;
    f.alive = true;
    return f;
}

// 味方の分隊 id を敵（id 1）に近づけて撃破する。撃破できたら true。
bool killSquadron(Battle& b, int id) {
    if (!moveTo(b, id, Vec2{1000.0, 700.0})) return false;
    for (int i = 0; i < 40 && F(b, id).alive; ++i) {
        b.fireMissile(1, id);
        runSeconds(b, 3.0);
    }
    return !F(b, id).alive;
}

// 撃破用の設定。味方は動けて、敵の攻撃は強く味方の防御は 0。
BattleConfig killConfig() {
    return makeConfig(1, StatusAllocation{50, 0, 50}, StatusAllocation{0, 0, 100});
}
}  // namespace

// ---- 座標変換 ----

TEST(view_worldToScreen_exact_values) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    CHECK(nearV(worldToScreen(c, Vec2{1000.0, 2000.0}), Vec2{400.0, 300.0}));  // center は画面中央
    CHECK(nearV(worldToScreen(c, Vec2{1100.0, 2200.0}), Vec2{450.0, 400.0}));
    CHECK(nearV(worldToScreen(c, Vec2{900.0, 1800.0}), Vec2{350.0, 200.0}));
    Camera d = makeCam(Vec2{0.0, 0.0}, 2.0, 640, 480);
    CHECK(nearV(worldToScreen(d, Vec2{10.0, -5.0}), Vec2{340.0, 230.0}));
}

TEST(view_default_zoom_is_half) { CHECK(near(kDefaultZoom, 0.5)); }

TEST(view_screenToWorld_exact_values) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    CHECK(nearV(screenToWorld(c, Vec2{400.0, 300.0}), Vec2{1000.0, 2000.0}));
    CHECK(nearV(screenToWorld(c, Vec2{450.0, 400.0}), Vec2{1100.0, 2200.0}));
}

TEST(view_world_screen_roundtrip) {
    const double zooms[] = {0.25, 0.5, 1.0, 3.0};
    const Vec2 pts[] = {{0.0, 0.0}, {2000.0, 4000.0}, {1234.5, 3210.25}, {-50.0, 4100.0}};
    for (double z : zooms) {
        Camera c = makeCam(Vec2{777.0, 1500.0}, z, 1024, 768);
        for (Vec2 p : pts) {
            CHECK(nearV(screenToWorld(c, worldToScreen(c, p)), p, 1e-7));
            Vec2 s = worldToScreen(c, p);
            CHECK(nearV(worldToScreen(c, screenToWorld(c, s)), s, 1e-7));
        }
    }
}

// ---- カメラ移動 ----

TEST(view_centerCamera_inside_map) {
    Camera c = makeCam(Vec2{0.0, 0.0}, 0.5);
    centerCamera(c, Vec2{500.0, 1000.0});
    CHECK(nearV(c.center, Vec2{500.0, 1000.0}));
    CHECK(near(c.zoom, 0.5));
    CHECK_EQ(c.viewW, 800);
    CHECK_EQ(c.viewH, 600);
}

TEST(view_centerCamera_clamps_to_map) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    centerCamera(c, Vec2{-10.0, 5000.0});
    CHECK(nearV(c.center, Vec2{0.0, kMapHeight}));
    centerCamera(c, Vec2{3000.0, -1.0});
    CHECK(nearV(c.center, Vec2{kMapWidth, 0.0}));
    // ちょうど端はそのまま
    centerCamera(c, Vec2{kMapWidth, kMapHeight});
    CHECK(nearV(c.center, Vec2{kMapWidth, kMapHeight}));
    centerCamera(c, Vec2{0.0, 0.0});
    CHECK(nearV(c.center, Vec2{0.0, 0.0}));
}

TEST(view_panCamera_moves_by_pixels_over_zoom) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    panCamera(c, 10.0, -20.0);
    CHECK(nearV(c.center, Vec2{1020.0, 1960.0}));
    Camera d = makeCam(Vec2{1000.0, 2000.0}, 2.0);
    panCamera(d, 10.0, 10.0);
    CHECK(nearV(d.center, Vec2{1005.0, 2005.0}));
    CHECK(near(d.zoom, 2.0));
    // 画面上で dx ピクセル動くと、世界の点も画面上で逆向きに dx 動く
    Vec2 w{1100.0, 2100.0};
    Camera e = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    Vec2 before = worldToScreen(e, w);
    panCamera(e, 30.0, 0.0);
    Vec2 after = worldToScreen(e, w);
    CHECK(near(before.x - after.x, 30.0, 1e-7));
    CHECK(near(before.y - after.y, 0.0, 1e-7));
}

TEST(view_panCamera_clamps_to_map) {
    Camera c = makeCam(Vec2{100.0, 100.0}, 0.5);
    panCamera(c, -1000.0, -1000.0);
    CHECK(nearV(c.center, Vec2{0.0, 0.0}));
    Camera d = makeCam(Vec2{1900.0, 3900.0}, 0.5);
    panCamera(d, 1000.0, 1000.0);
    CHECK(nearV(d.center, Vec2{kMapWidth, kMapHeight}));
    panCamera(d, 0.0, 0.0);
    CHECK(nearV(d.center, Vec2{kMapWidth, kMapHeight}));
}

// ---- 艦隊の選択 ----
// 1 対 1 の初期配置: 味方 id 0 = (1000,3600)、敵 id 1 = (1000,400)。倍率 1.0 なら、
// center を (1000,3600) に置くと id 0 は画面 (400,300)。

TEST(view_pickFleet_radius_boundary_inclusive) {
    Battle b(fastConfig());
    Camera c = makeCam(Vec2{1000.0, 3600.0}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{416.0, 300.0}), 0);   // ちょうど 16px（以下）
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 284.0}), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{416.5, 300.0}), -1);  // 16px 超
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 316.5}), -1);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{700.0, 100.0}), -1);  // 遠い
}

TEST(view_pickFleet_custom_radius) {
    Battle b(fastConfig());
    Camera c = makeCam(Vec2{1000.0, 3600.0}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{405.0, 300.0}, 5.0), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{405.5, 300.0}, 5.0), -1);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{450.0, 300.0}, 50.0), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{451.0, 300.0}, 50.0), -1);
}

TEST(view_pickFleet_radius_is_in_pixels_not_world) {
    Battle b(fastConfig());
    Camera c = makeCam(Vec2{1000.0, 3600.0}, 0.5);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{416.0, 300.0}), 0);  // 世界では 32 離れているが画面では 16px
    CHECK_EQ(pickFleet(b, 0, c, Vec2{417.0, 300.0}), -1);
}

TEST(view_pickFleet_chooses_nearest) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 700, 1));  // id 2
    CHECK(moveTo(b, 0, Vec2{1000.0, 3600.0}));
    CHECK(moveTo(b, 2, Vec2{1010.0, 3600.0}));
    Camera c = makeCam(Vec2{1000.0, 3600.0}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{402.0, 300.0}), 0);   // 0 まで 2、2 まで 8
    CHECK_EQ(pickFleet(b, 0, c, Vec2{407.0, 300.0}), 2);   // 0 まで 7、2 まで 3
    CHECK_EQ(pickFleet(b, 0, c, Vec2{420.0, 300.0}), 2);   // 0 は圏外、2 は 10px
}

TEST(view_pickFleet_ignores_hidden_enemy_and_other_team) {
    Battle b(fastConfig());
    // 敵は遠くて見えない。敵の位置（画面 (400,300)）をクリックしても選べない。
    Camera c = makeCam(Vec2{1000.0, 400.0}, 1.0);
    CHECK(!b.isVisible(0, 1));
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
    // 敵側から敵の艦隊は選べる
    CHECK_EQ(pickFleet(b, 1, c, Vec2{400.0, 300.0}), 1);
    // 味方の位置を敵 team で選んでも選べない
    Camera m = makeCam(Vec2{1000.0, 3600.0}, 1.0);
    CHECK_EQ(pickFleet(b, 1, m, Vec2{400.0, 300.0}), -1);
}

TEST(view_pickFleet_ignores_visible_enemy_for_own_team) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    CHECK(b.isVisible(0, 1));  // 敵は見えているが、味方としては選べない
    Camera c = makeCam(Vec2{1000.0, 400.0}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
    CHECK_EQ(pickFleet(b, 1, c, Vec2{400.0, 300.0}), 1);
}

TEST(view_pickFleet_ignores_dead_fleet) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 1));  // id 2
    CHECK(killSquadron(b, 2));
    Vec2 where = F(b, 2).pos;
    Camera c = makeCam(where, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
}

// ---- ミニマップ ----

TEST(view_minimap_exact_values) {
    CHECK(nearV(worldToMinimap(Vec2{0.0, 0.0}, 100, 200), Vec2{0.0, 0.0}));
    CHECK(nearV(worldToMinimap(Vec2{kMapWidth, kMapHeight}, 100, 200), Vec2{100.0, 200.0}));
    CHECK(nearV(worldToMinimap(Vec2{1000.0, 2000.0}, 100, 200), Vec2{50.0, 100.0}));
    CHECK(nearV(worldToMinimap(Vec2{500.0, 3000.0}, 100, 200), Vec2{25.0, 150.0}));  // 上が y=0
    CHECK(nearV(minimapToWorld(Vec2{0.0, 0.0}, 100, 200), Vec2{0.0, 0.0}));
    CHECK(nearV(minimapToWorld(Vec2{100.0, 200.0}, 100, 200), Vec2{kMapWidth, kMapHeight}));
    CHECK(nearV(minimapToWorld(Vec2{25.0, 150.0}, 100, 200), Vec2{500.0, 3000.0}));
}

TEST(view_minimap_roundtrip) {
    const Vec2 pts[] = {{0.0, 0.0}, {2000.0, 4000.0}, {1234.5, 3210.25}, {1.0, 3999.0}};
    for (Vec2 p : pts) {
        CHECK(nearV(minimapToWorld(worldToMinimap(p, 120, 300), 120, 300), p, 1e-7));
    }
    const Vec2 ms[] = {{0.0, 0.0}, {60.0, 150.0}, {120.0, 300.0}, {7.5, 299.0}};
    for (Vec2 m : ms) {
        CHECK(nearV(worldToMinimap(minimapToWorld(m, 120, 300), 120, 300), m, 1e-7));
    }
}

TEST(view_minimapToWorld_clamps_outside_values) {
    CHECK(nearV(minimapToWorld(Vec2{-5.0, 300.0}, 100, 200), Vec2{0.0, kMapHeight}));
    CHECK(nearV(minimapToWorld(Vec2{150.0, -1.0}, 100, 200), Vec2{kMapWidth, 0.0}));
}

// ---- TORPID ----

TEST(view_orderTorpid_fires_at_nearest_visible_enemy) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    CHECK_EQ(b.nearestVisibleEnemy(0), 1);
    int before = F(b, 0).missiles;
    CHECK(orderTorpid(b, 0));
    CHECK_EQ(F(b, 0).missiles, before - 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 1);
    CHECK_EQ(b.missiles().back().team, 0);
}

TEST(view_orderTorpid_works_for_enemy_side_too) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    int before = F(b, 1).missiles;
    CHECK(orderTorpid(b, 1));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 0);
}

TEST(view_orderTorpid_fails_without_visible_target) {
    Battle b(fastConfig());
    int before = F(b, 0).missiles;
    CHECK(!orderTorpid(b, 0));
    CHECK_EQ(F(b, 0).missiles, before);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(view_orderTorpid_fails_when_out_of_missiles) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    for (int i = 0; i < 100 && F(b, 0).missiles > 0; ++i) CHECK(orderTorpid(b, 0));
    CHECK_EQ(F(b, 0).missiles, 0);
    int shots = aliveMissiles(b);
    CHECK(!orderTorpid(b, 0));
    CHECK_EQ(aliveMissiles(b), shots);
}

TEST(view_orderTorpid_fails_for_invalid_id) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    CHECK(!orderTorpid(b, -1));
    CHECK(!orderTorpid(b, 99));
    CHECK_EQ(aliveMissiles(b), 0);
}

// ---- 艦隊の巡回 ----

TEST(view_nextFleetId_cycles_in_id_order) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 700, 2));  // 味方 id 0, 2, 3（敵は id 1）
    CHECK_EQ(nextFleetId(b, 0, 0), 2);
    CHECK_EQ(nextFleetId(b, 0, 2), 3);
    CHECK_EQ(nextFleetId(b, 0, 3), 0);  // 末尾の次は先頭
    CHECK_EQ(nextFleetId(b, 1, 1), 1);  // 1 つだけなら自分自身
}

TEST(view_nextFleetId_invalid_current_gives_first) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 700, 2));
    CHECK_EQ(nextFleetId(b, 0, -1), 0);
    CHECK_EQ(nextFleetId(b, 0, 99), 0);
    CHECK_EQ(nextFleetId(b, 1, -1), 1);
}

TEST(view_nextFleetId_skips_dead_and_dead_current) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 2));  // 味方 id 0, 2, 3
    CHECK(killSquadron(b, 2));
    CHECK_EQ(nextFleetId(b, 0, 0), 3);  // 死んだ 2 は飛ばす
    CHECK_EQ(nextFleetId(b, 0, 3), 0);
    CHECK_EQ(nextFleetId(b, 0, 2), 0);  // current が死亡なら最初の 1 つ
}

TEST(view_nextFleetId_no_fleet_gives_minus_one) {
    Battle b(fastConfig());
    CHECK_EQ(nextFleetId(b, 2, 0), -1);  // 存在しない team
    CHECK_EQ(nextFleetId(b, 2, -1), -1);
}

// ---- 文字列 ----

TEST(view_elapsedText) {
    CHECK_EQ(elapsedText(0), std::string("00:00"));
    CHECK_EQ(elapsedText(5), std::string("00:05"));
    CHECK_EQ(elapsedText(59), std::string("00:59"));
    CHECK_EQ(elapsedText(60), std::string("01:00"));
    CHECK_EQ(elapsedText(65), std::string("01:05"));
    CHECK_EQ(elapsedText(599), std::string("09:59"));
    CHECK_EQ(elapsedText(600), std::string("10:00"));
    CHECK_EQ(elapsedText(3600), std::string("60:00"));
}

TEST(view_fleetName_team0) {
    CHECK_EQ(fleetName(mkFleet(0, 1, 1, 15000, 4, 30)), std::string("味方第1艦隊"));
    CHECK_EQ(fleetName(mkFleet(0, 1, 2, 700, 4, 1)), std::string("味方第1艦隊・分隊1"));
    CHECK_EQ(fleetName(mkFleet(0, 1, 3, 700, 4, 1)), std::string("味方第1艦隊・分隊2"));
    CHECK_EQ(fleetName(mkFleet(0, 2, 1, 15000, 4, 30)), std::string("味方第2艦隊"));
    CHECK_EQ(fleetName(mkFleet(0, 2, 4, 700, 4, 1)), std::string("味方第2艦隊・分隊3"));
}

TEST(view_fleetName_team1_starts_with_enemy) {
    std::string flag = fleetName(mkFleet(1, 1, 1, 15000, 4, 30));
    std::string sq = fleetName(mkFleet(1, 1, 2, 700, 4, 1));
    CHECK(flag.rfind("敵", 0) == 0);
    CHECK(sq.rfind("敵", 0) == 0);
    CHECK(flag.find("味方") == std::string::npos);
    CHECK(sq.find("味方") == std::string::npos);
    CHECK(flag != sq);  // 旗艦と分隊は区別できる
    CHECK(flag != fleetName(mkFleet(1, 2, 1, 15000, 4, 30)));  // 艦隊番号も区別できる
}

TEST(view_statusLine_exact) {
    CHECK_EQ(statusLine(mkFleet(0, 1, 1, 15000, 4, 30)),
             std::string("1-1 味方第1艦隊 / 残り 15000 隻 / 速度 4 / ミサイル 誘導 / 残弾 30"));
    CHECK_EQ(statusLine(mkFleet(0, 2, 3, 700, 0, 1)),
             std::string("2-3 味方第2艦隊・分隊2 / 残り 700 隻 / 速度 0 / ミサイル 誘導 / 残弾 1"));
}

TEST(view_statusLine_enemy_uses_label_name_and_numbers) {
    Fleet e = mkFleet(1, 1, 2, 123, 2, 7);
    std::string expected = std::string("1-2 ") + fleetName(e) +
                           " / 残り 123 隻 / 速度 2 / ミサイル 誘導 / 残弾 7";
    CHECK_EQ(statusLine(e), expected);
}

TEST(view_conditionRow_exact_no_flagship_mark) {
    CHECK_EQ(conditionRow(mkFleet(0, 1, 2, 700, 4, 1)), std::string("1-2 700 隻"));
    CHECK_EQ(conditionRow(mkFleet(0, 1, 1, 15000, 4, 30)), std::string("1-1 15000 隻"));  // (旗艦) は付けない
    CHECK_EQ(conditionRow(mkFleet(0, 2, 3, 5, 4, 1)), std::string("2-3 5 隻"));
}

// ---- 段階 8: 視点移動・主艦隊/分艦隊の切替・旗艦への固定・分隊失敗の理由 ----

namespace {
// 敵（id 1）が味方の旗艦（id 0）を撃破する。1 対 1 の killConfig 用。撃破できたら true。
bool killAllyFlagship(Battle& b) {
    if (!moveTo(b, 0, Vec2{1000.0, 600.0})) return false;
    for (int i = 0; i < 40 && F(b, 0).alive; ++i) {
        b.fireMissile(1, 0);
        runSeconds(b, 3.0);
    }
    return !F(b, 0).alive;
}

// 敵側が 2 人 (2v2)、味方 id 0,1 / 敵 id 2,3 の設定。
BattleConfig twoPlayerConfig() { return makeConfig(2, StatusAllocation{50, 0, 50}, StatusAllocation{0, 0, 100}); }
}  // namespace

TEST(view_panDirection_single_keys) {
    CHECK(nearV(panDirection(true, false, false, false), Vec2{0.0, -1.0}));
    CHECK(nearV(panDirection(false, true, false, false), Vec2{0.0, 1.0}));
    CHECK(nearV(panDirection(false, false, true, false), Vec2{-1.0, 0.0}));
    CHECK(nearV(panDirection(false, false, false, true), Vec2{1.0, 0.0}));
}

TEST(view_panDirection_nothing_pressed_is_zero) {
    CHECK(nearV(panDirection(false, false, false, false), Vec2{0.0, 0.0}));
}

TEST(view_panDirection_opposite_keys_cancel_per_axis) {
    CHECK(nearV(panDirection(true, true, false, false), Vec2{0.0, 0.0}));
    CHECK(nearV(panDirection(false, false, true, true), Vec2{0.0, 0.0}));
    CHECK(nearV(panDirection(true, true, true, true), Vec2{0.0, 0.0}));
    // 片方の軸だけ打ち消し、もう片方は残る
    CHECK(nearV(panDirection(true, true, false, true), Vec2{1.0, 0.0}));
    CHECK(nearV(panDirection(true, true, true, false), Vec2{-1.0, 0.0}));
    CHECK(nearV(panDirection(true, false, true, true), Vec2{0.0, -1.0}));
    CHECK(nearV(panDirection(false, true, true, true), Vec2{0.0, 1.0}));
}

TEST(view_panDirection_diagonals_are_unit_length) {
    const double h = std::sqrt(0.5);
    CHECK(nearV(panDirection(true, false, true, false), Vec2{-h, -h}));
    CHECK(nearV(panDirection(true, false, false, true), Vec2{h, -h}));
    CHECK(nearV(panDirection(false, true, true, false), Vec2{-h, h}));
    CHECK(nearV(panDirection(false, true, false, true), Vec2{h, h}));
    Vec2 d = panDirection(true, false, false, true);
    CHECK(near(std::hypot(d.x, d.y), 1.0, 1e-9));
}

TEST(view_toggleMain_from_flagship_goes_to_last_squadron_if_alive) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 3));  // 味方 id 0 (旗艦), 2, 3, 4（敵は id 1）
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 3), 3);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 4), 4);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 2), 2);
}

TEST(view_toggleMain_from_flagship_falls_back_to_lowest_index_squadron) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 3));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, -1), 2);   // 未設定
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 99), 2);   // 存在しない id
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 0), 2);    // last が旗艦自身
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 1), 2);    // last が敵の艦隊
}

TEST(view_toggleMain_from_flagship_skips_dead_last_squadron) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 3));  // 2, 3, 4
    CHECK(killSquadron(b, 3));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 3), 2);  // 3 は死亡 → 最小 index の生きている分隊
    CHECK(killSquadron(b, 2));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 3), 4);  // 2, 3 とも死亡 → 4
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 2), 4);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 4), 4);
}

TEST(view_toggleMain_from_flagship_without_squadrons_stays) {
    Battle b(killConfig());
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, -1), 0);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 0), 0);
    CHECK(b.splitSquadron(0, 700, 1));  // id 2
    CHECK(killSquadron(b, 2));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 2), 0);  // 分隊は全滅
}

TEST(view_toggleMain_from_squadron_returns_to_flagship) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 2));  // 2, 3
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 2, 2), 0);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 3, 3), 0);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 3, -1), 0);
    // currentId が無効・他 team の艦隊でも、旗艦が生きていれば旗艦
    CHECK_EQ(toggleMainSquadron(b, 0, 1, -1, -1), 0);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 99, -1), 0);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 1, -1), 0);
}

TEST(view_toggleMain_dead_current_squadron_returns_to_flagship) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 2));
    CHECK(killSquadron(b, 2));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 2, 3), 0);
}

TEST(view_toggleMain_dead_flagship_keeps_current) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 2));  // 2, 3
    CHECK(killAllyFlagship(b));
    CHECK(!F(b, 0).alive);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 3, 2), 3);   // 旗艦が死んでいれば currentId のまま
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 2, 3), 2);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, -1, -1), -1);
}

TEST(view_toggleMain_works_for_enemy_team) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(1, 700, 2));  // 敵の分隊 id 2, 3
    CHECK_EQ(toggleMainSquadron(b, 1, 1, 1, -1), 2);
    CHECK_EQ(toggleMainSquadron(b, 1, 1, 1, 3), 3);
    CHECK_EQ(toggleMainSquadron(b, 1, 1, 3, 3), 1);
}

TEST(view_toggleMain_only_considers_the_given_player) {
    Battle b(twoPlayerConfig());  // 味方 id 0 (player 1), 1 (player 2)、敵 id 2, 3
    CHECK(b.splitSquadron(1, 700, 2));  // player 2 の分隊 id 4, 5
    CHECK(b.splitSquadron(0, 700, 1));  // player 1 の分隊 id 6
    CHECK_EQ(F(b, 4).player, 2);
    CHECK_EQ(F(b, 6).player, 1);
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 1, 5), 5);
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 1, 6), 4);   // 6 は player 1 の分隊 → 使わず最小 index
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 1, 0), 4);   // 0 は player 1 の旗艦
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 5), 6);   // player 1 には player 2 の分隊 5 は使えない
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 0, -1), 1);  // current が他 player の旗艦 → player 2 の旗艦へ
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 4, -1), 1);
}

TEST(view_followFlagship_centers_camera_on_alive_flagship) {
    Battle b(killConfig());
    CHECK(moveTo(b, 0, Vec2{1200.0, 3000.0}));
    Camera c = makeCam(Vec2{300.0, 300.0}, 0.75, 640, 480);
    followFlagship(c, b, 0, 1);
    CHECK(nearV(c.center, Vec2{1200.0, 3000.0}));
    CHECK(near(c.zoom, 0.75));
    CHECK_EQ(c.viewW, 640);
    CHECK_EQ(c.viewH, 480);
    // 旗艦の位置が画面中央に来る
    Vec2 s = worldToScreen(c, F(b, 0).pos);
    CHECK(nearV(s, Vec2{320.0, 240.0}, 1e-6));
}

TEST(view_followFlagship_ignores_squadrons_and_follows_movement) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{500.0, 2000.0}));
    Camera c = makeCam(Vec2{999.0, 999.0}, 0.5);
    followFlagship(c, b, 0, 1);
    CHECK(nearV(c.center, F(b, 0).pos));
    CHECK(moveTo(b, 0, Vec2{800.0, 3000.0}));
    followFlagship(c, b, 0, 1);
    CHECK(nearV(c.center, Vec2{800.0, 3000.0}));
}

TEST(view_followFlagship_uses_given_team_and_player) {
    Battle b(twoPlayerConfig());
    Camera c = makeCam(Vec2{10.0, 10.0}, 0.5);
    followFlagship(c, b, 0, 2);
    CHECK(nearV(c.center, F(b, 1).pos));
    followFlagship(c, b, 1, 1);
    CHECK(nearV(c.center, F(b, 2).pos));
}

TEST(view_followFlagship_does_nothing_when_flagship_is_dead) {
    Battle b(killConfig());
    CHECK(killAllyFlagship(b));
    Camera c = makeCam(Vec2{123.0, 456.0}, 0.6, 700, 500);
    followFlagship(c, b, 0, 1);
    CHECK(nearV(c.center, Vec2{123.0, 456.0}));
    CHECK(near(c.zoom, 0.6));
    CHECK_EQ(c.viewW, 700);
    CHECK_EQ(c.viewH, 500);
}

namespace {
// splitFailureReason が空 ⇔ splitSquadron が成功、を (id, 隻数, 個数) の総当たりで確かめる。
void checkReasonMatchesSplit(const Battle& b) {
    const int ids[] = {-1, 0, 1, 2, 3, 99};
    const int ships[] = {-700, 0, 1, 699, 700, 701, 1400, 7000, 14000, 14300, 14700, 15000, 15400};
    const int counts[] = {-1, 0, 1, 2, 3, 19, 20, 21};
    int mismatches = 0;
    for (int id : ids)
        for (int se : ships)
            for (int cnt : counts) {
                Battle copy = b;
                std::string reason = splitFailureReason(b, id, se, cnt);
                bool ok = copy.splitSquadron(id, se, cnt);
                if (ok != reason.empty() && mismatches++ < 3) {
                    std::ostringstream os;
                    os << "id=" << id << " shipsEach=" << se << " count=" << cnt << " ok=" << ok
                       << " reason=[" << reason << "]";
                    ::testing::reportFailure(__FILE__, __LINE__, os.str());
                }
            }
}
}  // namespace

TEST(view_splitFailureReason_empty_on_success) {
    Battle b(fastConfig());
    CHECK(splitFailureReason(b, 0, 700, 1).empty());
    CHECK(splitFailureReason(b, 0, 14000, 1).empty());
    CHECK(splitFailureReason(b, 0, 700, 19).empty());
    CHECK(splitFailureReason(b, 0, 7000, 2).empty());
    CHECK(splitFailureReason(b, 1, 700, 1).empty());  // 敵側の艦隊でも条件は同じ
}

TEST(view_splitFailureReason_non_empty_for_each_failure_condition) {
    Battle b(fastConfig());
    CHECK(!splitFailureReason(b, 0, 701, 1).empty());     // 700 の倍数でない
    CHECK(!splitFailureReason(b, 0, 0, 1).empty());       // 隻数 0
    CHECK(!splitFailureReason(b, 0, -700, 1).empty());    // 隻数が負
    CHECK(!splitFailureReason(b, 0, 700, 0).empty());     // count 0
    CHECK(!splitFailureReason(b, 0, 700, -1).empty());
    CHECK(!splitFailureReason(b, 0, 15000, 1).empty());   // 全隻使い切り（1 隻も残らない）
    CHECK(!splitFailureReason(b, 0, 15400, 1).empty());   // 親より多い
    CHECK(!splitFailureReason(b, 0, 7700, 2).empty());    // 合計が親を超える
    CHECK(!splitFailureReason(b, 0, 700, 20).empty());    // 艦隊数上限（1 + 20 > 20）
    CHECK(!splitFailureReason(b, -1, 700, 1).empty());    // 存在しない id
    CHECK(!splitFailureReason(b, 99, 700, 1).empty());
}

TEST(view_splitFailureReason_fleet_cap_reached) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 700, 19));
    CHECK(!splitFailureReason(b, 0, 700, 1).empty());
    CHECK(!splitFailureReason(b, 2, 700, 1).empty());  // 分隊からでも同じ上限
    CHECK(!b.splitSquadron(0, 700, 1));
}

TEST(view_splitFailureReason_dead_fleet) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 1400, 1));  // id 2
    CHECK(splitFailureReason(b, 2, 700, 1).empty());
    CHECK(killSquadron(b, 2));
    CHECK(!splitFailureReason(b, 2, 700, 1).empty());
    CHECK(!b.splitSquadron(2, 700, 1));
}

TEST(view_splitFailureReason_has_no_side_effects) {
    Battle b(fastConfig());
    size_t n = b.fleets().size();
    int ships = F(b, 0).ships;
    int missiles = F(b, 0).missiles;
    (void)splitFailureReason(b, 0, 700, 1);
    (void)splitFailureReason(b, 0, 701, 1);
    CHECK_EQ(b.fleets().size(), n);
    CHECK_EQ(F(b, 0).ships, ships);
    CHECK_EQ(F(b, 0).missiles, missiles);
}

TEST(view_splitFailureReason_matches_splitSquadron_initial_state) {
    Battle b(fastConfig());
    checkReasonMatchesSplit(b);
}

TEST(view_splitFailureReason_matches_splitSquadron_with_squadrons_and_dead) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 2));  // 2, 3
    CHECK(b.splitSquadron(1, 700, 1));  // 敵の分隊 4
    CHECK(killSquadron(b, 3));
    checkReasonMatchesSplit(b);
}

TEST(view_splitFailureReason_matches_splitSquadron_near_cap) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 700, 18));  // 生存 19 艦隊
    checkReasonMatchesSplit(b);
    CHECK(b.splitSquadron(0, 700, 1));   // 生存 20 艦隊（上限）
    checkReasonMatchesSplit(b);
}

// ---- 段階 13: 固定 800x600（4:3） ----

TEST(game_screen_is_800x600) {
    CHECK_EQ(kGameScreenWidth, 800);
    CHECK_EQ(kGameScreenHeight, 600);
}

TEST(game_screen_is_4_3) {
    CHECK_EQ(kGameScreenWidth * 3, kGameScreenHeight * 4);
}

// ---- 段階 14: ズーム ----

TEST(zoom_constants) {
    CHECK(near(kZoomMin, 0.1));
    CHECK(near(kZoomMax, 1.0));
    CHECK(near(kZoomStep, 0.1));
}

TEST(zoom_steps_change_zoom_by_step) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.6);
    zoomCamera(c, -2, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.4);
    zoomCamera(c, 3, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.7);
}

TEST(zoom_result_is_exact_multiple_of_tenth) {
    // 0.1 刻みを繰り返しても 0.30000000000000004 のような値にならない。
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.1);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.2);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.3);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.4);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.5);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.6);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.7);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.8);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.9);
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 1.0);
    for (int i = 0; i < 9; ++i) zoomCamera(c, -1, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 0.1);
}

TEST(zoom_rounds_non_multiple_start_to_tenth) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.34);
    zoomCamera(c, 1, Vec2{400.0, 300.0});  // 0.44 -> 0.4
    CHECK_EQ(c.zoom, 0.4);
    Camera d = makeCam(Vec2{1000.0, 2000.0}, 0.76);
    zoomCamera(d, -1, Vec2{400.0, 300.0});  // 0.66 -> 0.7
    CHECK_EQ(d.zoom, 0.7);
}

TEST(zoom_clamps_to_max_and_min) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    zoomCamera(c, 100, Vec2{400.0, 300.0});
    CHECK_EQ(c.zoom, 1.0);
    Camera d = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    zoomCamera(d, -100, Vec2{400.0, 300.0});
    CHECK_EQ(d.zoom, 0.1);
    Camera e = makeCam(Vec2{1000.0, 2000.0}, 0.9);
    zoomCamera(e, 5, Vec2{100.0, 100.0});
    CHECK_EQ(e.zoom, 1.0);
}

TEST(zoom_steps_zero_changes_nothing) {
    Camera c = makeCam(Vec2{1234.0, 2345.0}, 0.37);
    zoomCamera(c, 0, Vec2{100.0, 500.0});
    CHECK(near(c.zoom, 0.37, 1e-12));
    CHECK(nearV(c.center, Vec2{1234.0, 2345.0}, 1e-12));
}

TEST(zoom_already_at_limit_changes_neither_zoom_nor_center) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 1.0);
    zoomCamera(c, 1, Vec2{100.0, 50.0});
    CHECK_EQ(c.zoom, 1.0);
    CHECK(nearV(c.center, Vec2{1000.0, 2000.0}, 1e-9));
    zoomCamera(c, 50, Vec2{700.0, 500.0});
    CHECK_EQ(c.zoom, 1.0);
    CHECK(nearV(c.center, Vec2{1000.0, 2000.0}, 1e-9));
    Camera d = makeCam(Vec2{1000.0, 2000.0}, 0.1);
    zoomCamera(d, -1, Vec2{100.0, 50.0});
    CHECK_EQ(d.zoom, 0.1);
    CHECK(nearV(d.center, Vec2{1000.0, 2000.0}, 1e-9));
    zoomCamera(d, -50, Vec2{700.0, 500.0});
    CHECK_EQ(d.zoom, 0.1);
    CHECK(nearV(d.center, Vec2{1000.0, 2000.0}, 1e-9));
}

TEST(zoom_anchor_world_point_stays_under_cursor) {
    const Vec2 anchors[] = {{400.0, 300.0}, {100.0, 80.0}, {700.0, 520.0}, {0.0, 0.0}, {799.0, 599.0}};
    const int steps[] = {1, -1, 3, -3, 2};
    for (Vec2 a : anchors) {
        for (int s : steps) {
            Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
            Vec2 before = screenToWorld(c, a);
            double newZoom = std::lround((0.5 + s * kZoomStep) * 10.0) / 10.0;
            // ズーム後に anchor を動かさないために必要な center
            Vec2 need{before.x - (a.x - 400.0) / newZoom, before.y - (a.y - 300.0) / newZoom};
            bool inside = need.x >= 0.0 && need.x <= kMapWidth && need.y >= 0.0 && need.y <= kMapHeight;
            zoomCamera(c, s, a);
            if (inside) {
                Vec2 after = screenToWorld(c, a);
                CHECK(near(before.x, after.x, 1e-6));
                CHECK(near(before.y, after.y, 1e-6));
            } else {
                // マップ外になる組は、center をマップ内に収めるほうが優先
                CHECK(c.center.x >= 0.0 && c.center.x <= kMapWidth);
                CHECK(c.center.y >= 0.0 && c.center.y <= kMapHeight);
            }
        }
    }
}

TEST(zoom_anchor_stays_when_zoom_is_clamped_partway) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.8);
    Vec2 a{650.0, 120.0};
    Vec2 before = screenToWorld(c, a);
    zoomCamera(c, 10, a);  // 1.0 で頭打ち
    CHECK_EQ(c.zoom, 1.0);
    Vec2 after = screenToWorld(c, a);
    CHECK(near(before.x, after.x, 1e-6));
    CHECK(near(before.y, after.y, 1e-6));
}

TEST(zoom_anchor_at_screen_center_keeps_center) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    zoomCamera(c, 2, Vec2{400.0, 300.0});
    CHECK(nearV(c.center, Vec2{1000.0, 2000.0}, 1e-6));
    zoomCamera(c, -4, Vec2{400.0, 300.0});
    CHECK(nearV(c.center, Vec2{1000.0, 2000.0}, 1e-6));
}

TEST(zoom_anchor_off_center_moves_center_toward_anchor_when_zooming_in) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    zoomCamera(c, 1, Vec2{700.0, 100.0});  // 右上
    CHECK(c.center.x > 1000.0);
    CHECK(c.center.y < 2000.0);
}

TEST(zoom_center_is_clamped_to_map) {
    // 左上の端でカーソルが左上にあるまま縮小 → center がマップの外へ出ない。
    Camera c = makeCam(Vec2{0.0, 0.0}, 0.5);
    zoomCamera(c, -3, Vec2{0.0, 0.0});
    CHECK(c.center.x >= 0.0 && c.center.x <= kMapWidth);
    CHECK(c.center.y >= 0.0 && c.center.y <= kMapHeight);
    Camera d = makeCam(Vec2{kMapWidth, kMapHeight}, 0.5);
    zoomCamera(d, -3, Vec2{799.0, 599.0});
    CHECK(d.center.x >= 0.0 && d.center.x <= kMapWidth);
    CHECK(d.center.y >= 0.0 && d.center.y <= kMapHeight);
    Camera e = makeCam(Vec2{0.0, 0.0}, 0.5);
    zoomCamera(e, 2, Vec2{0.0, 0.0});  // 拡大で補正が負になる → 0 に止まる
    CHECK(near(e.center.x, 0.0, 1e-9));
    CHECK(near(e.center.y, 0.0, 1e-9));
    Camera f = makeCam(Vec2{kMapWidth, kMapHeight}, 0.5);
    zoomCamera(f, 2, Vec2{799.0, 599.0});  // 右下で正の方へ出る → 端に止まる
    CHECK(near(f.center.x, kMapWidth, 1e-9));
    CHECK(near(f.center.y, kMapHeight, 1e-9));
}

TEST(zoom_keeps_view_size) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5, 640, 480);
    zoomCamera(c, 2, Vec2{10.0, 10.0});
    CHECK_EQ(c.viewW, 640);
    CHECK_EQ(c.viewH, 480);
}

// ---- 段階 14: 敵のクリック選択 ----

namespace {
// 味方（team 0）の艦隊 0 を敵 1 の近くへ動かした 1 対 1。敵の艦隊 1 は (1000,400)、味方は (1000,700)。
Battle visibleDuel() {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    return b;
}

Camera camOn(Vec2 world) { return makeCam(world, 0.5); }
}  // namespace

TEST(pickEnemy_picks_visible_enemy_at_cursor) {
    Battle b = visibleDuel();
    CHECK(b.isVisible(0, 1));
    Camera cam = camOn(Vec2{1000.0, 550.0});
    Vec2 p = worldToScreen(cam, F(b, 1).pos);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, p), 1);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{p.x + 10.0, p.y - 5.0}), 1);
}

TEST(pickEnemy_radius_default_16_and_custom) {
    Battle b = visibleDuel();
    Camera cam = camOn(Vec2{1000.0, 550.0});
    Vec2 p = worldToScreen(cam, F(b, 1).pos);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{p.x + 15.0, p.y}), 1);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{p.x + 20.0, p.y}), -1);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{p.x + 20.0, p.y}, 25.0), 1);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{p.x + 10.0, p.y}, 5.0), -1);
}

TEST(pickEnemy_excludes_own_team) {
    Battle b = visibleDuel();
    Camera cam = camOn(Vec2{1000.0, 550.0});
    Vec2 mine = worldToScreen(cam, F(b, 0).pos);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, mine), -1);  // 味方の上をクリックしても対象外
    // 敵側から見れば、team 0 の艦隊が敵になる
    CHECK_EQ(pickEnemyFleet(b, 1, cam, mine), 0);
    Vec2 foe = worldToScreen(cam, F(b, 1).pos);
    CHECK_EQ(pickEnemyFleet(b, 1, cam, foe), -1);
}

TEST(pickEnemy_excludes_invisible_enemy) {
    Battle b(fastConfig());  // 距離 3200、見えない
    CHECK(!b.isVisible(0, 1));
    Camera cam = camOn(Vec2{1000.0, 400.0});
    Vec2 p = worldToScreen(cam, F(b, 1).pos);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, p), -1);
}

TEST(pickEnemy_enemy_cheat_makes_player_visible_to_team1) {
    BattleConfig c = fastConfig();
    c.enemyCheat = true;
    Battle b(c);
    Camera cam = camOn(Vec2{1000.0, 3600.0});
    Vec2 p = worldToScreen(cam, F(b, 0).pos);
    CHECK_EQ(pickEnemyFleet(b, 1, cam, p), 0);  // チートで常に見える
    CHECK_EQ(pickEnemyFleet(b, 0, camOn(Vec2{1000.0, 400.0}), worldToScreen(camOn(Vec2{1000.0, 400.0}), F(b, 1).pos)),
             -1);  // team 0 の視界は変わらない
}

TEST(pickEnemy_excludes_dead_enemy) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 700, 2));  // 味方 id 2, 3
    CHECK(killSquadron(b, 3));
    Camera cam = camOn(F(b, 3).pos);
    // 敵（team 1）から見て、撃破された味方 id 3 は対象外
    CHECK_EQ(pickEnemyFleet(b, 1, cam, worldToScreen(cam, F(b, 3).pos)), -1);
}

TEST(pickEnemy_picks_nearest_of_several) {
    // 敵（team 1）から見て、味方 id 0 と分隊 id 2 が 40 離れて並ぶ。
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 600.0}));
    CHECK(b.splitSquadron(0, 700, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{1040.0, 600.0}));
    CHECK(b.isVisible(1, 0));
    CHECK(b.isVisible(1, 2));
    Camera cam = camOn(Vec2{1020.0, 600.0});
    Vec2 p0 = worldToScreen(cam, F(b, 0).pos);
    Vec2 p2 = worldToScreen(cam, F(b, 2).pos);
    CHECK_EQ(pickEnemyFleet(b, 1, cam, p0), 0);
    CHECK_EQ(pickEnemyFleet(b, 1, cam, p2), 2);
    // 2 つの半径が重なる中間でも、近いほう
    CHECK_EQ(pickEnemyFleet(b, 1, cam, Vec2{p0.x + 8.0, p0.y}, 30.0), 0);
    CHECK_EQ(pickEnemyFleet(b, 1, cam, Vec2{p2.x - 8.0, p2.y}, 30.0), 2);
}

TEST(pickEnemy_returns_minus1_when_nothing_near) {
    Battle b = visibleDuel();
    Camera cam = camOn(Vec2{1000.0, 550.0});
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{5.0, 5.0}), -1);
    CHECK_EQ(pickEnemyFleet(b, 0, cam, Vec2{790.0, 590.0}), -1);
}

TEST(pickEnemy_does_not_change_battle) {
    Battle b = visibleDuel();
    Camera cam = camOn(Vec2{1000.0, 550.0});
    int tick = b.tickCount();
    (void)pickEnemyFleet(b, 0, cam, worldToScreen(cam, F(b, 1).pos));
    CHECK_EQ(b.tickCount(), tick);
    CHECK_EQ(aliveMissiles(b), 0);
}

// ---- 段階 14: 攻撃対象を指定した TORPID ----

namespace {
// 敵（team 1, id 1 は (1000,400)）が撃つ設定。味方 id 0 は (1000,700) で距離 300、
// 分隊 id 2 は (1000,650) で距離 250（最寄り）。どちらも見えていて射程内。
Battle twoTargets() {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{1000.0, 700.0}));
    CHECK(b.splitSquadron(0, 700, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{1000.0, 650.0}));
    CHECK(b.isVisible(1, 0));
    CHECK(b.isVisible(1, 2));
    CHECK_EQ(b.nearestVisibleEnemy(1), 2);
    return b;
}
}  // namespace

TEST(orderTorpidAt_valid_target_is_used_even_if_not_nearest) {
    Battle b = twoTargets();
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, 0));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 0);
    CHECK_EQ(b.missiles().back().team, 1);
}

TEST(orderTorpidAt_valid_target_nearest_too) {
    Battle b = twoTargets();
    CHECK(orderTorpidAt(b, 1, 2));
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK_EQ(aliveMissiles(b), 1);
}

TEST(orderTorpidAt_minus1_falls_back_to_nearest) {
    Battle b = twoTargets();
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, -1));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(orderTorpidAt_invalid_ids_fall_back_to_nearest) {
    Battle b = twoTargets();
    CHECK(orderTorpidAt(b, 1, 99));  // 範囲外
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK(orderTorpidAt(b, 1, -7));
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK(orderTorpidAt(b, 1, 1));  // 自分自身（味方）は撃てない
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK_EQ(aliveMissiles(b), 3);
}

TEST(orderTorpidAt_invisible_target_falls_back_to_nearest) {
    Battle b = twoTargets();
    CHECK(moveTo(b, 0, Vec2{1000.0, 1200.0}));  // 敵 1 から 800。見えない
    CHECK(!b.isVisible(1, 0));
    CHECK(b.isVisible(1, 2));
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, 0));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(orderTorpidAt_out_of_range_target_falls_back_to_nearest) {
    Battle b = twoTargets();
    CHECK(moveTo(b, 0, Vec2{1000.0, 950.0}));  // 距離 550（射程 500 の外）
    CHECK(!b.fireMissile(1, 0));
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, 0));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(orderTorpidAt_out_of_ammo_returns_false) {
    Battle b = twoTargets();
    for (int i = 0; i < 100 && F(b, 1).missiles > 0; ++i) CHECK(orderTorpidAt(b, 1, 0));
    CHECK_EQ(F(b, 1).missiles, 0);
    int shots = aliveMissiles(b);
    CHECK(!orderTorpidAt(b, 1, 0));
    CHECK(!orderTorpidAt(b, 1, -1));
    CHECK_EQ(aliveMissiles(b), shots);
}

TEST(orderTorpidAt_no_visible_enemy_returns_false) {
    Battle b(fastConfig());
    int before = F(b, 0).missiles;
    CHECK(!orderTorpidAt(b, 0, 1));
    CHECK(!orderTorpidAt(b, 0, -1));
    CHECK_EQ(F(b, 0).missiles, before);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(orderTorpidAt_invalid_shooter_returns_false) {
    Battle b = twoTargets();
    CHECK(!orderTorpidAt(b, -1, 0));
    CHECK(!orderTorpidAt(b, 99, 0));
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(orderTorpidAt_same_as_orderTorpid_for_single_target) {
    Battle a = visibleDuel();
    Battle c = visibleDuel();
    CHECK(orderTorpidAt(a, 0, 1));
    CHECK(orderTorpid(c, 0));
    CHECK_EQ(F(a, 0).missiles, F(c, 0).missiles);
    CHECK_EQ(a.missiles().back().targetFleetId, c.missiles().back().targetFleetId);
}
