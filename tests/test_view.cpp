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

// ---- 段階 9: 画面比率 4:3（Viewport） ----

namespace {
bool isZeroVp(const Viewport& v) { return v.x == 0 && v.y == 0 && v.w == 0 && v.h == 0; }

// 不変条件: 4:3、4/3 の倍数、クライアントに収まる、左右・上下の余りが均等（奇数は左/上が小さい）。
void checkFitInvariants(int cw, int ch) {
    Viewport v = fitViewport(cw, ch);
    CHECK_EQ(v.w * 3, v.h * 4);
    CHECK_EQ(v.w % 4, 0);
    CHECK_EQ(v.h % 3, 0);
    CHECK(v.x >= 0 && v.y >= 0);
    CHECK(v.x + v.w <= cw);
    CHECK(v.y + v.h <= ch);
    CHECK_EQ(v.x, (cw - v.w) / 2);
    CHECK_EQ(v.y, (ch - v.h) / 2);
    // 最大: 1 段階（w+4, h+3）大きくするとはみ出す
    CHECK(v.x * 2 + v.w == cw || v.x * 2 + v.w == cw - 1);
    CHECK(v.w + 4 > cw || v.h + 3 > ch);
}
}  // namespace

TEST(viewport_exact_4_3_fills_client) {
    Viewport v = fitViewport(1024, 768);
    CHECK_EQ(v.x, 0);
    CHECK_EQ(v.y, 0);
    CHECK_EQ(v.w, 1024);
    CHECK_EQ(v.h, 768);
}

TEST(viewport_wide_client_pillarboxed_centered) {
    Viewport v = fitViewport(1600, 768);
    CHECK_EQ(v.w, 1024);
    CHECK_EQ(v.h, 768);
    CHECK_EQ(v.x, 288);
    CHECK_EQ(v.y, 0);
}

TEST(viewport_tall_client_letterboxed_centered) {
    Viewport v = fitViewport(1024, 1000);
    CHECK_EQ(v.w, 1024);
    CHECK_EQ(v.h, 768);
    CHECK_EQ(v.x, 0);
    CHECK_EQ(v.y, 116);
}

TEST(viewport_odd_margin_rounds_toward_top_left) {
    // 幅 1025: 余り 1 → 左は 0
    Viewport a = fitViewport(1025, 768);
    CHECK_EQ(a.w, 1024);
    CHECK_EQ(a.x, 0);
    // 高さ 769: 余り 1 → 上は 0
    Viewport b = fitViewport(1024, 769);
    CHECK_EQ(b.h, 768);
    CHECK_EQ(b.y, 0);
    // 余り 3（奇数）→ 左 1
    Viewport c = fitViewport(1027, 768);
    CHECK_EQ(c.x, 1);
}

TEST(viewport_truncates_to_multiples) {
    // 1000x700: k = min(250, 233) = 233 → 932x699、x=34、y=0
    Viewport v = fitViewport(1000, 700);
    CHECK_EQ(v.w, 932);
    CHECK_EQ(v.h, 699);
    CHECK_EQ(v.x, 34);
    CHECK_EQ(v.y, 0);
}

TEST(viewport_nonpositive_client_is_all_zero) {
    CHECK(isZeroVp(fitViewport(0, 0)));
    CHECK(isZeroVp(fitViewport(0, 600)));
    CHECK(isZeroVp(fitViewport(800, 0)));
    CHECK(isZeroVp(fitViewport(-5, 600)));
    CHECK(isZeroVp(fitViewport(800, -1)));
    CHECK(isZeroVp(fitViewport(-10, -10)));
}

TEST(viewport_tiny_client_has_empty_size) {
    // 4x3 未満では 4:3 の長方形が作れず、幅・高さは 0。
    Viewport v = fitViewport(1, 1);
    CHECK_EQ(v.w, 0);
    CHECK_EQ(v.h, 0);
    CHECK(!viewportContains(v, 0.0, 0.0));
    Viewport u = fitViewport(3, 100);
    CHECK_EQ(u.w, 0);
    CHECK_EQ(u.h, 0);
    Viewport m = fitViewport(4, 3);
    CHECK_EQ(m.w, 4);
    CHECK_EQ(m.h, 3);
    CHECK_EQ(m.x, 0);
    CHECK_EQ(m.y, 0);
}

TEST(viewport_invariants_over_many_sizes) {
    const int sizes[][2] = {{640, 480},  {800, 600},   {1280, 960},  {1920, 1080}, {1366, 768},
                            {2560, 1440}, {1001, 999}, {17, 13},     {4, 100},     {100, 3},
                            {7, 7},       {1000, 700}, {5, 3},       {123, 457},   {3840, 2160}};
    for (const auto& s : sizes) checkFitInvariants(s[0], s[1]);
}

TEST(viewport_huge_client) {
    Viewport v = fitViewport(100000, 75000);
    CHECK_EQ(v.w, 100000);
    CHECK_EQ(v.h, 75000);
    checkFitInvariants(100000, 3000);
    checkFitInvariants(12345, 100000);
    Viewport w = fitViewport(100000, 3000);
    CHECK_EQ(w.w, 4000);
    CHECK_EQ(w.h, 3000);
    CHECK_EQ(w.x, 48000);
}

TEST(viewport_heightFor43_widthFor43) {
    CHECK_EQ(heightFor43(1024), 768);
    CHECK_EQ(heightFor43(800), 600);
    CHECK_EQ(heightFor43(1001), 750);  // 1001*3/4 = 750.75 → 750
    CHECK_EQ(heightFor43(1), 0);
    CHECK_EQ(heightFor43(0), 0);
    CHECK_EQ(heightFor43(-100), 0);
    CHECK_EQ(widthFor43(768), 1024);
    CHECK_EQ(widthFor43(600), 800);
    CHECK_EQ(widthFor43(1000), 1333);  // 1333.33 → 1333
    CHECK_EQ(widthFor43(1), 1);
    CHECK_EQ(widthFor43(0), 0);
    CHECK_EQ(widthFor43(-100), 0);
}

TEST(viewport_contains_half_open) {
    Viewport v{10, 20, 100, 75};
    CHECK(viewportContains(v, 10.0, 20.0));
    CHECK(viewportContains(v, 109.999, 94.999));
    CHECK(viewportContains(v, 50.5, 50.5));
    CHECK(!viewportContains(v, 110.0, 50.0));
    CHECK(!viewportContains(v, 50.0, 95.0));
    CHECK(!viewportContains(v, 9.999, 50.0));
    CHECK(!viewportContains(v, 50.0, 19.999));
    CHECK(!viewportContains(v, -1.0, -1.0));
}

TEST(viewport_contains_empty_is_always_false) {
    Viewport a{0, 0, 0, 0};
    Viewport b{5, 5, 0, 10};
    Viewport c{5, 5, 10, 0};
    CHECK(!viewportContains(a, 0.0, 0.0));
    CHECK(!viewportContains(b, 5.0, 6.0));
    CHECK(!viewportContains(c, 6.0, 5.0));
}

TEST(viewport_clientToViewport_subtracts_origin) {
    Viewport v{288, 0, 1024, 768};
    Vec2 p = clientToViewport(v, 300.5, 10.25);
    CHECK(nearV(p, Vec2{12.5, 10.25}));
    Vec2 q = clientToViewport(v, 100.0, 50.0);  // 黒帯上は負になりうる（変換だけ行う）
    CHECK(nearV(q, Vec2{-188.0, 50.0}));
    Viewport w{0, 116, 1024, 768};
    CHECK(nearV(clientToViewport(w, 5.0, 116.0), Vec2{5.0, 0.0}));
}

TEST(viewport_fit_then_contains_corners) {
    Viewport v = fitViewport(1600, 900);
    CHECK(viewportContains(v, v.x, v.y));
    CHECK(viewportContains(v, v.x + v.w - 0.5, v.y + v.h - 0.5));
    CHECK(!viewportContains(v, v.x + v.w, v.y));
    CHECK(!viewportContains(v, v.x - 1, v.y));
}
