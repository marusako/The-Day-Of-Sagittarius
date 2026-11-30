// 段階 3: 画面の頭脳（src/core/view.h）。座標変換・選択・命令・文字列を、公開の形だけで確かめる。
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
