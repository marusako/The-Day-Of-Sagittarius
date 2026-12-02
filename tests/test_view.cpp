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
    if (!moveTo(b, id, Vec2{2500.0, 1300.0})) return false;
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
    const Vec2 pts[] = {{0.0, 0.0}, {mapWidthFor(1), mapHeightFor(1)}, {1234.5, 3210.25}, {-50.0, 4100.0}};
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
    // zoom 0.5・800x600 では、center は x が [800,1200]、y が [600,3400] に収まる範囲。
    Camera c = makeCam(Vec2{0.0, 0.0}, 0.5);
    centerCamera(c, Vec2{1100.0, 1000.0});
    CHECK(nearV(c.center, Vec2{1100.0, 1000.0}));
    CHECK(near(c.zoom, 0.5));
    CHECK_EQ(c.viewW, 800);
    CHECK_EQ(c.viewH, 600);
}

TEST(view_centerCamera_clamps_to_map) {
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0}, 0.5);
    // 画面がマップ内に収まる範囲（zoom 0.5: x [800, W-800]、y [600, H-600]）へクランプ
    const double xh = mapWidthFor(1) - 800.0, yh = mapHeightFor(1) - 600.0;
    centerCamera(c, Vec2{-10.0, mapHeightFor(1) + 1000.0});
    CHECK(nearV(c.center, Vec2{800.0, yh}));
    centerCamera(c, Vec2{mapWidthFor(1) + 1000.0, -1.0});
    CHECK(nearV(c.center, Vec2{xh, 600.0}));
    centerCamera(c, Vec2{mapWidthFor(1), mapHeightFor(1)});
    CHECK(nearV(c.center, Vec2{xh, yh}));
    centerCamera(c, Vec2{0.0, 0.0});
    CHECK(nearV(c.center, Vec2{800.0, 600.0}));
    // ちょうど境界はそのまま
    centerCamera(c, Vec2{800.0, 600.0});
    CHECK(nearV(c.center, Vec2{800.0, 600.0}));
    centerCamera(c, Vec2{xh, yh});
    CHECK(nearV(c.center, Vec2{xh, yh}));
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
    CHECK(nearV(c.center, Vec2{800.0, 600.0}));  // zoom 0.5 の下限
    Camera d = makeCam(Vec2{mapWidthFor(1) - 900.0, mapHeightFor(1) - 700.0}, 0.5);
    panCamera(d, 5000.0, 5000.0);
    CHECK(nearV(d.center, Vec2{mapWidthFor(1) - 800.0, mapHeightFor(1) - 600.0}));  // 上限
    panCamera(d, 0.0, 0.0);
    CHECK(nearV(d.center, Vec2{mapWidthFor(1) - 800.0, mapHeightFor(1) - 600.0}));
}

// ---- 艦隊の選択 ----
// 1 対 1 の初期配置: 味方 id 0 = (mapWidthFor(1)/2, allyBaseYFor(1))、敵 id 1 = (mapWidthFor(1)/2, enemyBaseYFor(1))。倍率 1.0 なら、
// center を味方の位置に置くと id 0 は画面 (400,300)。

TEST(view_pickFleet_radius_boundary_inclusive) {
    Battle b(fastConfig());
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{416.0, 300.0}), 0);   // ちょうど 16px（以下）
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 284.0}), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{416.5, 300.0}), -1);  // 16px 超
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 316.5}), -1);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{700.0, 100.0}), -1);  // 遠い
}

TEST(view_pickFleet_custom_radius) {
    Battle b(fastConfig());
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{405.0, 300.0}, 5.0), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{405.5, 300.0}, 5.0), -1);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{450.0, 300.0}, 50.0), 0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{451.0, 300.0}, 50.0), -1);
}

TEST(view_pickFleet_radius_is_in_pixels_not_world) {
    Battle b(fastConfig());
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 0.5);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{416.0, 300.0}), 0);  // 世界では 32 離れているが画面では 16px
    CHECK_EQ(pickFleet(b, 0, c, Vec2{417.0, 300.0}), -1);
}

TEST(view_pickFleet_chooses_nearest) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(moveTo(b, 0, Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}));
    CHECK(moveTo(b, 2, Vec2{mapWidthFor(1) / 2.0 + 30.0, allyBaseYFor(1)}));
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{402.0, 300.0}), 0);   // 0 まで 2、2 まで 28（圏外）
    CHECK_EQ(pickFleet(b, 0, c, Vec2{415.5, 300.0}), 2);   // 0 まで 15.5、2 まで 14.5（両方圏内）
    CHECK_EQ(pickFleet(b, 0, c, Vec2{428.0, 300.0}), 2);   // 0 は圏外、2 は 2px
}

TEST(view_pickFleet_ignores_hidden_enemy_and_other_team) {
    Battle b(fastConfig());
    // 敵は遠くて見えない。敵の位置（画面 (400,300)）をクリックしても選べない。
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1)}, 1.0);
    CHECK(!b.isVisible(0, 1));
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
    // 敵側から敵の艦隊は選べる
    CHECK_EQ(pickFleet(b, 1, c, Vec2{400.0, 300.0}), 1);
    // 味方の位置を敵 team で選んでも選べない
    Camera m = makeCam(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)}, 1.0);
    CHECK_EQ(pickFleet(b, 1, m, Vec2{400.0, 300.0}), -1);
}

TEST(view_pickFleet_ignores_visible_enemy_for_own_team) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + 300.0}));
    CHECK(b.isVisible(0, 1));  // 敵は見えているが、味方としては選べない
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1)}, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
    CHECK_EQ(pickFleet(b, 1, c, Vec2{400.0, 300.0}), 1);
}

TEST(view_pickFleet_ignores_dead_fleet) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(killSquadron(b, 2));
    Vec2 where = F(b, 2).pos;
    Camera c = makeCam(where, 1.0);
    CHECK_EQ(pickFleet(b, 0, c, Vec2{400.0, 300.0}), -1);
}

// ---- ミニマップ ----

TEST(view_minimap_exact_values) {
    CHECK(nearV(worldToMinimap(Vec2{0.0, 0.0}, 100, 200), Vec2{0.0, 0.0}));
    CHECK(nearV(worldToMinimap(Vec2{mapWidthFor(1), mapHeightFor(1)}, 100, 200), Vec2{100.0, 200.0}));
    CHECK(nearV(worldToMinimap(Vec2{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0}, 100, 200), Vec2{50.0, 100.0}));
    CHECK(nearV(worldToMinimap(Vec2{mapWidthFor(1) / 4.0, mapHeightFor(1) * 0.75}, 100, 200), Vec2{25.0, 150.0}));  // 上が y=0
    CHECK(nearV(minimapToWorld(Vec2{0.0, 0.0}, 100, 200), Vec2{0.0, 0.0}));
    CHECK(nearV(minimapToWorld(Vec2{100.0, 200.0}, 100, 200), Vec2{mapWidthFor(1), mapHeightFor(1)}));
    CHECK(nearV(minimapToWorld(Vec2{25.0, 150.0}, 100, 200), Vec2{mapWidthFor(1) / 4.0, mapHeightFor(1) * 0.75}));
}

TEST(view_minimap_roundtrip) {
    const Vec2 pts[] = {{0.0, 0.0}, {mapWidthFor(1), mapHeightFor(1)}, {1234.5, 3210.25}, {1.0, 3999.0}};
    for (Vec2 p : pts) {
        CHECK(nearV(minimapToWorld(worldToMinimap(p, 120, 300), 120, 300), p, 1e-7));
    }
    const Vec2 ms[] = {{0.0, 0.0}, {60.0, 150.0}, {120.0, 300.0}, {7.5, 299.0}};
    for (Vec2 m : ms) {
        CHECK(nearV(worldToMinimap(minimapToWorld(m, 120, 300), 120, 300), m, 1e-7));
    }
}

TEST(view_minimapToWorld_clamps_outside_values) {
    CHECK(nearV(minimapToWorld(Vec2{-5.0, 300.0}, 100, 200), Vec2{0.0, mapHeightFor(1)}));
    CHECK(nearV(minimapToWorld(Vec2{150.0, -1.0}, 100, 200), Vec2{mapWidthFor(1), 0.0}));
}

// ---- TORPID ----

namespace {
// 段階 41: ミサイルは分隊だけを撃てる。味方旗艦を (2500,1300) へ置き、敵旗艦（id 1）の横に敵分隊 id 2
// （15000 隻・旗艦の円の外）を出す。敵が撃つ場合のために、味方分隊 id 3 も味方旗艦の円の外へ出す。
Battle squadDuel() {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{2500.0, 1300.0}));
    CHECK_EQ(squadInPlaceOf(b, 1, 150.0), 2);
    b = withShips(b, 2, 15000);
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 3
    CHECK(b.warpFleet(3, Vec2{F(b, 0).pos.x + 150.0, F(b, 0).pos.y}));
    b = withShips(b, 3, 15000);
    return b;
}
}  // namespace

TEST(view_orderTorpid_fires_at_nearest_visible_enemy) {
    Battle b = squadDuel();
    CHECK_EQ(b.nearestVisibleEnemy(0), 2);  // 最寄りは敵分隊（旗艦は 150 先）
    int before = F(b, 0).missiles;
    CHECK(orderTorpid(b, 0));
    CHECK_EQ(F(b, 0).missiles, before - 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK_EQ(b.missiles().back().team, 0);
}

TEST(view_orderTorpid_works_for_enemy_side_too) {
    Battle b = squadDuel();
    int before = F(b, 1).missiles;
    CHECK(orderTorpid(b, 1));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 3);
}

TEST(view_orderTorpid_fails_without_visible_target) {
    Battle b(fastConfig());
    int before = F(b, 0).missiles;
    CHECK(!orderTorpid(b, 0));
    CHECK_EQ(F(b, 0).missiles, before);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(view_orderTorpid_fails_when_out_of_missiles) {
    Battle b = squadDuel();
    for (int i = 0; i < 100 && F(b, 0).missiles > 0; ++i) CHECK(orderTorpid(b, 0));
    CHECK_EQ(F(b, 0).missiles, 0);
    int shots = aliveMissiles(b);
    CHECK(!orderTorpid(b, 0));
    CHECK_EQ(aliveMissiles(b), shots);
}

TEST(view_orderTorpid_fails_for_invalid_id) {
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{2500.0, 1300.0}));
    CHECK(!orderTorpid(b, -1));
    CHECK(!orderTorpid(b, 99));
    CHECK_EQ(aliveMissiles(b), 0);
}

// ---- 艦隊の巡回 ----

TEST(view_nextFleetId_cycles_in_id_order) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 2));  // 味方 id 0, 2, 3（敵は id 1）
    CHECK_EQ(nextFleetId(b, 0, 0), 2);
    CHECK_EQ(nextFleetId(b, 0, 2), 3);
    CHECK_EQ(nextFleetId(b, 0, 3), 0);  // 末尾の次は先頭
    CHECK_EQ(nextFleetId(b, 1, 1), 1);  // 1 つだけなら自分自身
}

TEST(view_nextFleetId_invalid_current_gives_first) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 2));
    CHECK_EQ(nextFleetId(b, 0, -1), 0);
    CHECK_EQ(nextFleetId(b, 0, 99), 0);
    CHECK_EQ(nextFleetId(b, 1, -1), 1);
}

TEST(view_nextFleetId_skips_dead_and_dead_current) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 2));  // 味方 id 0, 2, 3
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
    CHECK_EQ(fleetName(mkFleet(0, 1, 1, 15000, 4, 30)), std::string("味方主艦隊"));
    CHECK_EQ(fleetName(mkFleet(0, 1, 2, 700, 4, 1)), std::string("味方主艦隊・分隊1"));
    CHECK_EQ(fleetName(mkFleet(0, 1, 3, 700, 4, 1)), std::string("味方主艦隊・分隊2"));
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
             std::string("1-1 味方主艦隊 / 残り 15000 隻 / 速度 4 / ミサイル 誘導 / 残弾 30"));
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
    if (!moveTo(b, 0, Vec2{2500.0, 1200.0})) return false;
    for (int i = 0; i < 40 && F(b, 0).alive; ++i) {
        b.fireCannon(1, 0);  // 段階 41: 旗艦を撃てるのはレーザーだけ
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
    CHECK(b.splitSquadron(0, 3));  // 味方 id 0 (旗艦), 2, 3, 4（敵は id 1）
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 3), 3);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 4), 4);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 2), 2);
}

TEST(view_toggleMain_from_flagship_falls_back_to_lowest_index_squadron) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 3));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, -1), 2);   // 未設定
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 99), 2);   // 存在しない id
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 0), 2);    // last が旗艦自身
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 1), 2);    // last が敵の艦隊
}

TEST(view_toggleMain_from_flagship_skips_dead_last_squadron) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 3));  // 2, 3, 4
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
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(killSquadron(b, 2));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 2), 0);  // 分隊は全滅
}

TEST(view_toggleMain_from_squadron_returns_to_flagship) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 2));  // 2, 3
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
    CHECK(b.splitSquadron(0, 2));
    CHECK(killSquadron(b, 2));
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 2, 3), 0);
}

TEST(view_toggleMain_dead_flagship_keeps_current) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 2));  // 2, 3
    CHECK(killAllyFlagship(b));
    CHECK(!F(b, 0).alive);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 3, 2), 3);   // 旗艦が死んでいれば currentId のまま
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 2, 3), 2);
    CHECK_EQ(toggleMainSquadron(b, 0, 1, -1, -1), -1);
}

TEST(view_toggleMain_works_for_enemy_team) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(1, 2));  // 敵の分隊 id 2, 3
    CHECK_EQ(toggleMainSquadron(b, 1, 1, 1, -1), 2);
    CHECK_EQ(toggleMainSquadron(b, 1, 1, 1, 3), 3);
    CHECK_EQ(toggleMainSquadron(b, 1, 1, 3, 3), 1);
}

TEST(view_toggleMain_only_considers_the_given_player) {
    Battle b(twoPlayerConfig());  // 味方 id 0 (player 1), 1 (player 2)、敵 id 2, 3
    CHECK(b.splitSquadron(1, 2));  // player 2 の分隊 id 4, 5
    CHECK(b.splitSquadron(0, 1));  // player 1 の分隊 id 6
    CHECK_EQ(F(b, 4).player, 2);
    CHECK_EQ(F(b, 6).player, 1);
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 1, 5), 5);
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 1, 6), 4);   // 6 は player 1 の分隊 → 使わず最小 index
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 1, 0), 4);   // 0 は player 1 の旗艦
    CHECK_EQ(toggleMainSquadron(b, 0, 1, 0, 5), 6);   // player 1 には player 2 の分隊 5 は使えない
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 0, -1), 1);  // current が他 player の旗艦 → player 2 の旗艦へ
    CHECK_EQ(toggleMainSquadron(b, 0, 2, 4, -1), 1);
}

TEST(view_followFleet_centers_camera_on_alive_fleet) {
    Battle b(killConfig());
    CHECK(moveTo(b, 0, Vec2{2200.0, 6600.0}));
    Camera c = makeCam(Vec2{300.0, 300.0}, 0.75, 640, 480);
    followFleet(c, b, 0);
    CHECK(nearV(c.center, F(b, 0).pos));
    CHECK(near(c.zoom, 0.75));
    CHECK_EQ(c.viewW, 640);
    CHECK_EQ(c.viewH, 480);
    Vec2 s = worldToScreen(c, F(b, 0).pos);
    CHECK(nearV(s, Vec2{320.0, 240.0}, 1e-6));
}

TEST(view_followFleet_can_follow_a_squadron_and_its_movement) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{1800.0, 2400.0}));
    Camera c = makeCam(Vec2{999.0, 999.0}, 1.0);
    followFleet(c, b, 2);
    CHECK(nearV(c.center, F(b, 2).pos));
    CHECK(moveTo(b, 2, Vec2{1900.0, 2900.0}));
    followFleet(c, b, 2);
    CHECK(nearV(c.center, F(b, 2).pos));
}

TEST(view_followFleet_uses_given_fleet_id) {
    Battle b(twoPlayerConfig());
    Camera c = makeCam(Vec2{10.0, 10.0}, 1.0);
    followFleet(c, b, 0);  // 味方大将 (x=1000) はクランプされず画面中央に来る
    CHECK(nearV(c.center, F(b, 0).pos));
    followFleet(c, b, 2);
    CHECK(nearV(c.center, F(b, 2).pos));
}

TEST(view_followFleet_does_nothing_when_fleet_is_dead_or_missing) {
    Battle b(killConfig());
    CHECK(killAllyFlagship(b));
    Camera c = makeCam(Vec2{123.0, 456.0}, 0.6, 700, 500);
    followFleet(c, b, 0);
    CHECK(nearV(c.center, Vec2{123.0, 456.0}));
    followFleet(c, b, 99);
    followFleet(c, b, -1);
    CHECK(nearV(c.center, Vec2{123.0, 456.0}));
    CHECK(near(c.zoom, 0.6));
    CHECK_EQ(c.viewW, 700);
    CHECK_EQ(c.viewH, 500);
}

namespace {
// splitFailureReason が空 ⇔ splitSquadron が成功、を (id, 数) の総当たりで確かめる。
void checkReasonMatchesSplit(const Battle& b) {
    const int ids[] = {-1, 0, 1, 2, 3, 99};
    const int counts[] = {-1, 0, 1, 2, 3, 18, 19, 20, 21};
    int mismatches = 0;
    for (int id : ids)
        for (int cnt : counts) {
            Battle copy = b;
            std::string reason = splitFailureReason(b, id, cnt);
            bool ok = copy.splitSquadron(id, cnt);
            if (ok != reason.empty() && mismatches++ < 3) {
                std::ostringstream os;
                os << "id=" << id << " count=" << cnt << " ok=" << ok << " reason=[" << reason << "]";
                ::testing::reportFailure(__FILE__, __LINE__, os.str());
            }
        }
}
}  // namespace

TEST(view_splitFailureReason_empty_on_success) {
    Battle b(fastConfig());
    CHECK(splitFailureReason(b, 0, 1).empty());
    CHECK(splitFailureReason(b, 0, 19).empty());
    CHECK(splitFailureReason(b, 0, 2).empty());
    CHECK(splitFailureReason(b, 1, 1).empty());  // 敵側の艦隊でも条件は同じ
}

TEST(view_splitFailureReason_messages_for_each_failure_condition) {
    Battle b(fastConfig());
    CHECK(splitFailureReason(b, 0, 0).find("分隊の数は 1 以上にしてください") != std::string::npos);
    CHECK(splitFailureReason(b, 0, -1).find("分隊の数は 1 以上にしてください") != std::string::npos);
    CHECK(splitFailureReason(b, 0, 20).find("艦隊の数が上限（20）を超えます") != std::string::npos);
    CHECK(!splitFailureReason(b, -1, 1).empty());  // 艦隊なし
    CHECK(!splitFailureReason(b, 99, 1).empty());
}

TEST(view_splitFailureReason_parent_with_one_ship_is_fine) {
    Battle b(fastConfig());
    BattleSnapshot s = b.snapshot();
    s.fleets[0].ships = 1;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(splitFailureReason(r, 0, 3).empty());
}

TEST(view_splitFailureReason_fleet_cap_reached) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 19));
    CHECK(!splitFailureReason(b, 0, 1).empty());
    CHECK(!splitFailureReason(b, 2, 1).empty());  // 分隊からでも同じ上限
    CHECK(!b.splitSquadron(0, 1));
}

TEST(view_splitFailureReason_dead_fleet) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(!splitFailureReason(b, 2, 1).empty());  // 生きていても分隊からは発艦できない
    CHECK(killSquadron(b, 2));
    CHECK(!splitFailureReason(b, 2, 1).empty());
    CHECK(!b.splitSquadron(2, 1));
}

TEST(view_splitFailureReason_has_no_side_effects) {
    Battle b(fastConfig());
    size_t n = b.fleets().size();
    int ships = F(b, 0).ships;
    int missiles = F(b, 0).missiles;
    (void)splitFailureReason(b, 0, 1);
    (void)splitFailureReason(b, 0, 0);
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
    CHECK(b.splitSquadron(0, 2));  // 2, 3
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 4
    CHECK(killSquadron(b, 3));
    checkReasonMatchesSplit(b);
}

TEST(view_splitFailureReason_matches_splitSquadron_near_cap) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 18));  // 生存 19 艦隊
    checkReasonMatchesSplit(b);
    CHECK(b.splitSquadron(0, 1));   // 生存 20 艦隊（上限）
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
    // zoom 0.37 では収まる範囲が無い軸はマップ中央に固定されるので、最初から中央にしておく。
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.37);
    zoomCamera(c, 0, Vec2{100.0, 500.0});
    CHECK(near(c.zoom, 0.37, 1e-12));
    CHECK(nearV(c.center, Vec2{1000.0, 2000.0}, 1e-12));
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

namespace {
// 仕様どおりのクランプ（収まる軸は [half, map-half]、収まらない軸はマップ中央）。
double clampAxis(double v, double half, double map) {
    double lo = half, hi = map - half;
    if (lo > hi) return map / 2.0;
    return v < lo ? lo : (v > hi ? hi : v);
}
}  // namespace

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
            Vec2 expected{clampAxis(need.x, 400.0 / newZoom, mapWidthFor(1)), clampAxis(need.y, 300.0 / newZoom, mapHeightFor(1))};
            zoomCamera(c, s, a);
            CHECK(near(c.zoom, newZoom, 1e-12));
            CHECK(nearV(c.center, expected, 1e-6));
            if (nearV(expected, need, 1e-9)) {  // クランプが効かない組は anchor の下が動かない
                Vec2 after = screenToWorld(c, a);
                CHECK(near(before.x, after.x, 1e-6));
                CHECK(near(before.y, after.y, 1e-6));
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
    const Vec2 mid{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0};
    Camera c = makeCam(mid, 0.5);
    zoomCamera(c, 2, Vec2{400.0, 300.0});
    CHECK(nearV(c.center, mid, 1e-6));
    zoomCamera(c, -4, Vec2{400.0, 300.0});
    CHECK(nearV(c.center, mid, 1e-6));
}

TEST(zoom_anchor_off_center_moves_center_toward_anchor_when_zooming_in) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
    zoomCamera(c, 1, Vec2{700.0, 100.0});  // 右上
    CHECK(c.center.x > 1000.0);
    CHECK(c.center.y < 2000.0);
}

TEST(zoom_center_is_clamped_to_visible_range) {
    // 縮小しても、収まる軸では画面の端がマップ外に出ない（収まらない軸は中央固定）。
    const double steps[] = {-3, -2, -1, 1, 2, 4};
    const Vec2 anchors[] = {{0.0, 0.0}, {799.0, 599.0}, {0.0, 599.0}, {799.0, 0.0}, {400.0, 300.0}};
    const Vec2 starts[] = {{1000.0, 2000.0}, {800.0, 600.0}, {1200.0, 3400.0}};
    for (Vec2 st : starts)
        for (Vec2 a : anchors)
            for (double sd : steps) {
                Camera c = makeCam(st, 0.5);
                zoomCamera(c, static_cast<int>(sd), a);
                double hx = 400.0 / c.zoom, hy = 300.0 / c.zoom;
                if (hx <= mapWidthFor(1) - hx) {
                    CHECK(c.center.x >= hx - 1e-9 && c.center.x <= mapWidthFor(1) - hx + 1e-9);
                } else {
                    CHECK(near(c.center.x, mapWidthFor(1) / 2.0, 1e-9));
                }
                if (hy <= mapHeightFor(1) - hy) {
                    CHECK(c.center.y >= hy - 1e-9 && c.center.y <= mapHeightFor(1) - hy + 1e-9);
                } else {
                    CHECK(near(c.center.y, mapHeightFor(1) / 2.0, 1e-9));
                }
            }
}

TEST(zoom_in_at_corner_stops_at_lower_and_upper_bounds) {
    Camera e = makeCam(Vec2{800.0, 600.0}, 0.5);
    zoomCamera(e, 2, Vec2{0.0, 0.0});  // zoom 0.7: x [571.43,1428.57]、y [428.57,3571.43]
    CHECK_EQ(e.zoom, 0.7);
    CHECK(near(e.center.x, 400.0 / 0.7, 1e-6));
    CHECK(near(e.center.y, 300.0 / 0.7, 1e-6));
    Camera f = makeCam(Vec2{mapWidthFor(1) - 800.0, mapHeightFor(1) - 600.0}, 0.5);
    zoomCamera(f, 2, Vec2{800.0, 600.0});
    CHECK_EQ(f.zoom, 0.7);
    CHECK(near(f.center.x, mapWidthFor(1) - 400.0 / 0.7, 1e-6));
    CHECK(near(f.center.y, mapHeightFor(1) - 300.0 / 0.7, 1e-6));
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
    CHECK(moveTo(b, 0, Vec2{2500.0, 1300.0}));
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
    Camera cam = camOn(Vec2{mapWidthFor(1) / 2.0, allyBaseYFor(1)});
    Vec2 p = worldToScreen(cam, F(b, 0).pos);
    CHECK_EQ(pickEnemyFleet(b, 1, cam, p), 0);  // チートで常に見える
    CHECK_EQ(pickEnemyFleet(b, 0, camOn(Vec2{1000.0, 400.0}), worldToScreen(camOn(Vec2{1000.0, 400.0}), F(b, 1).pos)),
             -1);  // team 0 の視界は変わらない
}

TEST(pickEnemy_excludes_dead_enemy) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 2));  // 味方 id 2, 3
    CHECK(killSquadron(b, 3));
    Camera cam = camOn(F(b, 3).pos);
    // 敵（team 1）から見て、撃破された味方 id 3 は対象外
    CHECK_EQ(pickEnemyFleet(b, 1, cam, worldToScreen(cam, F(b, 3).pos)), -1);
}

TEST(pickEnemy_picks_nearest_of_several) {
    // 敵（team 1）から見て、味方 id 0 と分隊 id 2 が 40 離れて並ぶ。
    Battle b(fastConfig());
    CHECK(moveTo(b, 0, Vec2{2500.0, 1200.0}));
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(moveTo(b, 2, Vec2{2540.0, 1200.0}));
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
    CHECK(moveTo(b, 0, Vec2{2500.0, 1300.0}));
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK(moveTo(b, 2, Vec2{2500.0, 1250.0}));
    CHECK(moveTo(b, 3, Vec2{2500.0, 1290.0}));  // 距離 290（分隊 2 のほうが近い）
    CHECK(b.isVisible(1, 0));
    CHECK(b.isVisible(1, 2));
    CHECK(b.isVisible(1, 3));
    CHECK_EQ(b.nearestVisibleEnemy(1), 2);
    return b;
}
}  // namespace

TEST(orderTorpidAt_valid_target_is_used_even_if_not_nearest) {
    Battle b = twoTargets();
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, simtest::L(3)));  // 段階 41: ミサイルの目標は分隊。遠いほうの分隊 3 を指定
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 3);
    CHECK_EQ(b.missiles().back().team, 1);
}

TEST(orderTorpidAt_valid_target_nearest_too) {
    Battle b = twoTargets();
    CHECK(orderTorpidAt(b, 1, simtest::L(2)));
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK_EQ(aliveMissiles(b), 1);
}

TEST(orderTorpidAt_minus1_falls_back_to_nearest) {
    Battle b = twoTargets();
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, simtest::L(-1)));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(orderTorpidAt_invalid_ids_fall_back_to_nearest) {
    Battle b = twoTargets();
    CHECK(orderTorpidAt(b, 1, simtest::L(99)));  // 範囲外
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK(orderTorpidAt(b, 1, simtest::L(-7)));
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK(orderTorpidAt(b, 1, simtest::L(1)));  // 自分自身（味方）は撃てない
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
    CHECK_EQ(aliveMissiles(b), 3);
}

TEST(orderTorpidAt_invisible_target_falls_back_to_nearest) {
    Battle b = twoTargets();
    CHECK(moveTo(b, 0, Vec2{2500.0, 1800.0}));  // 敵 1 から 800。見えない
    CHECK(!b.isVisible(1, 0));
    CHECK(b.isVisible(1, 2));
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, simtest::L(0)));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(orderTorpidAt_out_of_range_target_falls_back_to_nearest) {
    Battle b = twoTargets();
    CHECK(moveTo(b, 0, Vec2{2500.0, 1550.0}));  // 距離 550（旗艦はミサイルの目標にならない）
    CHECK(!b.fireMissile(1, 0));
    int before = F(b, 1).missiles;
    CHECK(orderTorpidAt(b, 1, simtest::L(0)));
    CHECK_EQ(F(b, 1).missiles, before - 1);
    CHECK_EQ(b.missiles().back().targetFleetId, 2);
}

TEST(orderTorpidAt_out_of_ammo_returns_false) {
    Battle b = twoTargets();
    for (int i = 0; i < 100 && F(b, 1).missiles > 0; ++i) CHECK(orderTorpidAt(b, 1, simtest::L(0)));
    CHECK_EQ(F(b, 1).missiles, 0);
    int shots = aliveMissiles(b);
    CHECK(!orderTorpidAt(b, 1, simtest::L(0)));
    CHECK(!orderTorpidAt(b, 1, simtest::L(-1)));
    CHECK_EQ(aliveMissiles(b), shots);
}

TEST(orderTorpidAt_no_visible_enemy_returns_false) {
    Battle b(fastConfig());
    int before = F(b, 0).missiles;
    CHECK(!orderTorpidAt(b, 0, simtest::L(1)));
    CHECK(!orderTorpidAt(b, 0, simtest::L(-1)));
    CHECK_EQ(F(b, 0).missiles, before);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(orderTorpidAt_invalid_shooter_returns_false) {
    Battle b = twoTargets();
    CHECK(!orderTorpidAt(b, -1, simtest::L(0)));
    CHECK(!orderTorpidAt(b, 99, simtest::L(0)));
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(orderTorpidAt_same_as_orderTorpid_for_single_target) {
    Battle a = squadDuel();
    Battle c = squadDuel();
    CHECK(orderTorpidAt(a, 0, simtest::L(2)));
    CHECK(orderTorpid(c, 0));
    CHECK_EQ(F(a, 0).missiles, F(c, 0).missiles);
    CHECK_EQ(a.missiles().back().targetFleetId, c.missiles().back().targetFleetId);
}

// ---- 段階 16: 視点クランプ ----

namespace {
// 画面の四隅（0,0)(w,0)(0,h)(w,h) が world でマップ内か。
bool cornersInsideMap(const Camera& c) {
    const double w = static_cast<double>(c.viewW), h = static_cast<double>(c.viewH);
    const Vec2 pts[] = {{0.0, 0.0}, {w, 0.0}, {0.0, h}, {w, h}};
    for (Vec2 p : pts) {
        Vec2 q = screenToWorld(c, p);
        if (q.x < -1e-6 || q.x > mapWidthFor(1) + 1e-6 || q.y < -1e-6 || q.y > mapHeightFor(1) + 1e-6) return false;
    }
    return true;
}
}  // namespace

TEST(camera_clamp_corners_stay_inside_map_when_view_fits_both_axes) {
    // zoom 0.5・800x600: 画面は 1600x1200 ワールドで、幅 2000・高さ 4000 のマップに収まる。
    const Vec2 targets[] = {{-500.0, -500.0}, {0.0, 0.0}, {5000.0, 9000.0}, {mapWidthFor(1), mapHeightFor(1)}, {1000.0, 2000.0}};
    for (Vec2 t : targets) {
        Camera c = makeCam(Vec2{1000.0, 2000.0}, 0.5);
        centerCamera(c, t);
        CHECK(cornersInsideMap(c));
        Camera d = makeCam(Vec2{1000.0, 2000.0}, 0.5);
        panCamera(d, t.x, t.y);
        CHECK(cornersInsideMap(d));
        panCamera(d, -3 * t.x, -3 * t.y);
        CHECK(cornersInsideMap(d));
    }
    for (int zoom10 = 5; zoom10 <= 10; ++zoom10) {
        Camera c = makeCam(Vec2{1000.0, 2000.0}, zoom10 / 10.0);
        // zoom 0.5 〜 1.0 は x 方向（800/zoom <= 1600 <= 2000）に収まる
        centerCamera(c, Vec2{0.0, 0.0});
        CHECK(cornersInsideMap(c));
        centerCamera(c, Vec2{mapWidthFor(1), mapHeightFor(1)});
        CHECK(cornersInsideMap(c));
    }
}

TEST(camera_clamp_axis_that_does_not_fit_is_fixed_to_map_center) {
    // zoom 0.15: 画面幅 800/0.15 ≈ 5333 > 5000 なので x は中央固定。y は 600/0.15 = 4000 < 10000 で動ける。
    Camera c = makeCam(Vec2{mapWidthFor(1) / 2.0, mapHeightFor(1) / 2.0}, 0.15);
    centerCamera(c, Vec2{50.0, 100.0});
    CHECK(near(c.center.x, mapWidthFor(1) / 2.0, 1e-9));
    CHECK(near(c.center.y, 300.0 / 0.15, 1e-6));  // 下限 2000
    panCamera(c, 5000.0, 100000.0);
    CHECK(near(c.center.x, mapWidthFor(1) / 2.0, 1e-9));
    CHECK(near(c.center.y, mapHeightFor(1) - 300.0 / 0.15, 1e-6));  // 上限
    // 縦も収まらない（zoom 0.05: 画面 16000x12000）なら両軸とも中央固定
    Camera d = makeCam(Vec2{10.0, 10.0}, 0.05);
    centerCamera(d, Vec2{0.0, 0.0});
    CHECK(near(d.center.x, mapWidthFor(1) / 2.0, 1e-9));
    CHECK(near(d.center.y, mapHeightFor(1) / 2.0, 1e-9));
    panCamera(d, 300.0, -300.0);
    CHECK(near(d.center.x, mapWidthFor(1) / 2.0, 1e-9));
    CHECK(near(d.center.y, mapHeightFor(1) / 2.0, 1e-9));
}

TEST(camera_clamp_boundary_zoom_where_view_exactly_equals_map_width) {
    // viewW/zoom == mapWidthFor(1)（800/zoom = 幅）: 下限 = 上限 = 幅/2 で成立し、x は中央に固定。
    Camera c = makeCam(Vec2{0.0, 0.0}, 800.0 / mapWidthFor(1));
    centerCamera(c, Vec2{0.0, 2000.0});
    CHECK(near(c.center.x, mapWidthFor(1) / 2.0, 1e-6));
    centerCamera(c, Vec2{mapWidthFor(1), 2000.0});
    CHECK(near(c.center.x, mapWidthFor(1) / 2.0, 1e-6));
}

TEST(camera_clamp_zoom_out_never_exposes_outside_of_map_on_fitting_axes) {
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 1.0);
    centerCamera(c, Vec2{0.0, 0.0});  // zoom 1.0: x [400,1600]、y [300,3700] の左上
    for (int i = 0; i < 9; ++i) {
        zoomCamera(c, -1, Vec2{0.0, 0.0});
        double hy = 300.0 / c.zoom;
        if (hy <= mapHeightFor(1) - hy) CHECK(c.center.y >= hy - 1e-9);
        double hx = 400.0 / c.zoom;
        if (hx <= mapWidthFor(1) - hx) CHECK(c.center.x >= hx - 1e-9);
    }
    CHECK_EQ(c.zoom, 0.1);
    CHECK(near(c.center.x, mapWidthFor(1) / 2.0, 1e-9));
    CHECK(near(c.center.y, 300.0 / 0.1, 1e-6));  // 高さ 8000 は 3000 に収まらないので下限（上端）
}

TEST(camera_clamp_follows_other_view_size) {
    // 640x480・zoom 1.0: x [320,1680]、y [240,3760]
    Camera c = makeCam(Vec2{1000.0, 2000.0}, 1.0, 640, 480);
    centerCamera(c, Vec2{0.0, 0.0});
    CHECK(nearV(c.center, Vec2{320.0, 240.0}));
    centerCamera(c, Vec2{9999.0, 9999.0});
    CHECK(nearV(c.center, Vec2{mapWidthFor(1) - 320.0, mapHeightFor(1) - 240.0}));
}

// ---- 段階 16: newestSquadronId ----

TEST(newestSquadronId_none_gives_minus_one) {
    Battle b(fastConfig());
    CHECK_EQ(newestSquadronId(b, 0, 1), -1);
    CHECK_EQ(newestSquadronId(b, 1, 1), -1);
    CHECK_EQ(newestSquadronId(b, 0, 9), -1);
    CHECK_EQ(newestSquadronId(b, 2, 1), -1);
}

TEST(newestSquadronId_is_largest_id_of_non_flagship) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 2));  // id 2, 3
    CHECK_EQ(newestSquadronId(b, 0, 1), 3);
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 4
    CHECK_EQ(newestSquadronId(b, 0, 1), 3);
    CHECK_EQ(newestSquadronId(b, 1, 1), 4);
    CHECK(b.splitSquadron(0, 1));  // id 5
    CHECK_EQ(newestSquadronId(b, 0, 1), 5);
}

TEST(newestSquadronId_skips_dead_and_only_considers_given_player) {
    Battle b(twoPlayerConfig());  // 味方 id 0(player1), 1(player2)、敵 id 2, 3
    CHECK(b.splitSquadron(0, 1));  // id 4（player 1）
    CHECK(b.splitSquadron(1, 1));  // id 5（player 2）
    CHECK_EQ(newestSquadronId(b, 0, 1), 4);
    CHECK_EQ(newestSquadronId(b, 0, 2), 5);
    CHECK(b.splitSquadron(0, 1));  // id 6（player 1）
    CHECK_EQ(newestSquadronId(b, 0, 1), 6);
    CHECK_EQ(newestSquadronId(b, 0, 2), 5);
}

TEST(newestSquadronId_dead_newest_gives_previous) {
    Battle b(killConfig());
    CHECK(b.splitSquadron(0, 2));  // 味方 id 2, 3
    CHECK(killSquadron(b, 3));
    CHECK_EQ(newestSquadronId(b, 0, 1), 2);
    CHECK(killSquadron(b, 2));
    CHECK_EQ(newestSquadronId(b, 0, 1), -1);  // 旗艦は対象外
}

// ---- 段階 16: orderCannon ----

namespace {
// 味方 id 0 を (1000, 600) へ（敵 id 1 の (1000,400) まで 200: 見えて、射程 350 以内）。
Battle cannonDuel() {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 1200.0}));
    return b;
}
}  // namespace

TEST(orderCannon_valid_target_connects_beam) {
    Battle b = cannonDuel();
    CHECK(orderCannon(b, 0, simtest::L(1)));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(F(b, 1).ships, 15000);  // つないだ tick にはまだ減らない
}

TEST(orderCannon_minus1_falls_back_to_nearest_in_range) {
    Battle b = cannonDuel();
    CHECK(orderCannon(b, 0, simtest::L(-1)));
    CHECK_EQ(F(b, 0).beamTarget, 1);
}

TEST(orderCannon_invalid_or_friendly_target_falls_back_to_nearest) {
    Battle b = cannonDuel();
    CHECK(orderCannon(b, 0, simtest::L(99)));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    b = cannonDuel();
    CHECK(orderCannon(b, 0, simtest::L(0)));  // 自分自身
    CHECK_EQ(F(b, 0).beamTarget, 1);
}

TEST(orderCannon_nearest_is_chosen_among_visible_enemies_in_range) {
    // 段階 41: レーザーは旗艦だけ。敵旗艦 id 2, 3 を味方旗艦 id 0 の近く（150 と 250）へ置き、近いほうへ撃つ。
    Battle b(makeConfig(2, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 1150.0}));
    CHECK(b.warpFleet(3, Vec2{2500.0, 1050.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1300.0}));  // 旗艦 id 2: 150、旗艦 id 3: 250
    CHECK(orderCannon(b, 0, simtest::L(-1)));
    CHECK_EQ(F(b, 0).beamTarget, 2);  // 最寄りの旗艦（150）へ
    for (int i = 0; i < 20; ++i) b.tick();
    CHECK(F(b, 2).ships < 15000);     // 近いほうだけ被弾している
    CHECK_EQ(F(b, 3).ships, 15000);
}

TEST(orderCannon_out_of_range_flagship_fails_and_never_falls_back_to_squadron) {
    // 旗艦（id 1）は 2000 先（射程 900 の外）、分隊（id 2）は 100 先。旗艦は味方分隊 id 3 が見ている。
    // 段階 41: レーザーは旗艦しか撃たないので、射程外の旗艦しか無ければ撃てない（近い分隊へは向かない）。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.splitSquadron(1, 1));  // id 2
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 3
    CHECK(b.warpFleet(2, Vec2{2500.0, 1500.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 2900.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 900.0}));  // 旗艦 id 1 は距離 2000（射程外）
    CHECK(b.warpFleet(3, Vec2{2500.0, 1150.0}));
    CHECK_EQ(F(b, 3).speedLevel, 0);  // 分隊は速度 0 で出る。分隊の視界は 300 固定なので、旗艦（距離 250）が見える
    CHECK(b.isVisible(0, 1));
    CHECK(!b.fireCannon(0, 1));
    CHECK(!orderCannon(b, 0, simtest::L(1)));
    CHECK_EQ(F(b, 0).beamTarget, -1);  // 分隊（id 2）には撃たない
}

TEST(orderCannon_invisible_target_falls_back_but_nothing_to_shoot_gives_false) {
    Battle b(fastConfig());  // 距離 3200: 見えない
    CHECK(!orderCannon(b, 0, simtest::L(1)));
    CHECK(!orderCannon(b, 0, simtest::L(-1)));
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(F(b, 0).beamCarry, 0);
}

TEST(orderCannon_visible_but_beyond_range_gives_false) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 1400.0}));  // 距離 400: 見えない（300 超）
    CHECK(!orderCannon(b, 0, simtest::L(1)));
    Battle c(fastConfig());
    c.setEnemyCheat(true);  // 敵側が見える。距離 3200 は射程外
    CHECK(!orderCannon(c, 1, simtest::L(0)));
    CHECK(!orderCannon(c, 1, simtest::L(-1)));
    CHECK_EQ(F(c, 1).beamTarget, -1);
}

TEST(orderCannon_has_no_cooldown_repeated_calls_keep_true_without_double_damage) {
    Battle b = cannonDuel();
    CHECK(orderCannon(b, 0, simtest::L(1)));
    CHECK(orderCannon(b, 0, simtest::L(1)));
    CHECK(orderCannon(b, 0, simtest::L(-1)));
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(F(b, 1).ships, 15000);  // つないだ tick には減らない
}

TEST(orderCannon_invalid_shooter_gives_false) {
    Battle b = cannonDuel();
    CHECK(!orderCannon(b, -1, simtest::L(1)));
    CHECK(!orderCannon(b, 99, simtest::L(1)));
    CHECK_EQ(F(b, 0).beamTarget, -1);
}

TEST(orderCannon_does_not_consume_missiles) {
    Battle b = cannonDuel();
    int m = F(b, 0).missiles;
    CHECK(orderCannon(b, 0, simtest::L(1)));
    CHECK_EQ(F(b, 0).missiles, m);
    CHECK_EQ(aliveMissiles(b), 0);
}

// ---- 段階 18: displayFleetName / statusLine(f, displayName) ----

TEST(view_displayFleetName_human_uses_player_name) {
    CHECK_EQ(displayFleetName(mkFleet(0, 1, 1, 15000, 4, 30), "ナガト"), std::string("ナガト"));
    CHECK_EQ(displayFleetName(mkFleet(0, 1, 2, 700, 4, 1), "ナガト"), std::string("ナガト・分隊1"));
    CHECK_EQ(displayFleetName(mkFleet(0, 1, 4, 700, 4, 1), "ナガト"), std::string("ナガト・分隊3"));
}

TEST(view_displayFleetName_others_use_fleetName) {
    Fleet ally = mkFleet(0, 2, 1, 15000, 4, 30);
    CHECK_EQ(displayFleetName(ally, "ナガト"), fleetName(ally));
    Fleet allySq = mkFleet(0, 2, 3, 700, 4, 1);
    CHECK_EQ(displayFleetName(allySq, "ナガト"), fleetName(allySq));
    Fleet enemy = mkFleet(1, 1, 1, 15000, 4, 30);
    CHECK_EQ(displayFleetName(enemy, "ナガト"), fleetName(enemy));
    Fleet enemySq = mkFleet(1, 1, 2, 700, 4, 1);
    CHECK_EQ(displayFleetName(enemySq, "ナガト"), fleetName(enemySq));
}

TEST(view_statusLine_with_display_name) {
    CHECK_EQ(statusLine(mkFleet(0, 1, 1, 15000, 4, 30), "ナガト"),
             std::string("1-1 ナガト / 残り 15000 隻 / 速度 4 / ミサイル 誘導 / 残弾 30"));
}

TEST(view_statusLine_default_equals_fleetName_version) {
    Fleet f = mkFleet(0, 2, 3, 700, 0, 1);
    CHECK_EQ(statusLine(f), statusLine(f, fleetName(f)));
    Fleet e = mkFleet(1, 1, 2, 123, 2, 7);
    CHECK_EQ(statusLine(e), statusLine(e, fleetName(e)));
}
