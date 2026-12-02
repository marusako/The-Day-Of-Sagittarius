// 段階 33: scan 用の視界共有（Battle::setScanCheat / scanCheat）。仕様は docs/plans/21-revision10.md の「段階 33: core」。
#include <string>

#include "core/save.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// 味方 id 0（攻撃 100）、敵 id 1。味方を敵の gap 下へ置く（tick は回さない）。
Battle duelAt(double gap) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    CHECK(b.warpFleet(0, Vec2{F(b, 1).pos.x, F(b, 1).pos.y + gap}));
    return b;
}
}  // namespace

TEST(scan_flag_defaults_to_false_and_can_be_toggled) {
    Battle b(fastConfig());
    CHECK(!b.scanCheat());
    b.setScanCheat(true);
    CHECK(b.scanCheat());
    b.setScanCheat(true);
    CHECK(b.scanCheat());
    b.setScanCheat(false);
    CHECK(!b.scanCheat());
}

TEST(scan_off_visibility_is_unchanged) {
    Battle b = duelAt(450.0);  // 速度 4 の視界 300 の外
    CHECK(!b.isVisible(0, 1));
    CHECK_EQ(b.nearestVisibleEnemy(0), -1);
    CHECK(!b.fireCannon(0, 1));
    CHECK(!b.fireMissile(0, 1));
    CHECK(b.isVisible(0, 0));
    CHECK(b.isVisible(1, 1));
}

TEST(scan_on_makes_enemy_visible_to_team0_beyond_own_search_radius) {
    Battle b = duelAt(450.0);
    b.setScanCheat(true);
    CHECK(b.isVisible(0, 1));
    CHECK_EQ(b.nearestVisibleEnemy(0), 1);
    b.setScanCheat(false);
    CHECK(!b.isVisible(0, 1));
}

TEST(scan_on_enemy_squadron_inside_enemy_search_radius_is_visible) {
    Battle b = duelAt(2000.0);
    CHECK(b.splitSquadron(1, 1));  // 敵の分隊 id 2（敵旗艦の円の中）
    CHECK(b.warpFleet(2, Vec2{F(b, 1).pos.x + 250.0, F(b, 1).pos.y}));  // 旗艦の視界（300）の内側
    CHECK(!b.isVisible(0, 2));
    b.setScanCheat(true);
    CHECK(b.isVisible(0, 2));
    CHECK(b.isVisible(0, 1));
}

TEST(scan_on_does_not_change_what_the_enemy_team_sees) {
    Battle b = duelAt(450.0);
    b.setScanCheat(true);
    CHECK(!b.isVisible(1, 0));  // viewerTeam 1 は従来どおり
    CHECK_EQ(b.nearestVisibleEnemy(1), -1);
}

TEST(scan_on_allows_laser_and_missile_at_enemy_seen_through_enemy_vision) {
    Battle b = duelAt(450.0);  // レーザー射程 1800 の内側（ミサイルは段階 41 で分隊だけ。敵旗艦には撃てない）
    CHECK(!b.fireCannon(0, 1));
    b.setScanCheat(true);
    CHECK(b.fireCannon(0, 1));
    CHECK_EQ(F(b, 0).beamTarget, 1);
}

TEST(scan_on_still_respects_weapon_range) {
    Battle b = duelAt(1800.0);  // レーザー 1800 ちょうど（内側）
    b.setScanCheat(true);
    CHECK(b.isVisible(0, 1));
    CHECK(b.fireCannon(0, 1));
    Battle c = duelAt(1801.0);  // レーザー 1800 の外
    c.setScanCheat(true);
    CHECK(c.isVisible(0, 1));
    CHECK(!c.fireCannon(0, 1));
    CHECK_EQ(F(c, 0).beamTarget, -1);
}

TEST(scan_missile_lost_follows_the_shared_visibility) {
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0}));
    const int sq = squadInPlaceOf(b, 1);  // 段階 41: ミサイルは分隊だけ。敵分隊（旗艦の円の外）を撃つ
    CHECK_EQ(sq, 2);
    CHECK(b.warpFleet(0, Vec2{F(b, sq).pos.x, F(b, sq).pos.y + 450.0}));
    b.setScanCheat(true);
    CHECK(b.fireMissile(0, sq));
    b.tick();
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK(!b.missiles().back().lost);  // 共有視界の中なので見失わない
    b.setScanCheat(false);
    b.tick();
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK(b.missiles().back().lost);   // 旗を落とすと自分の視界（300）の外なので見失う
}

TEST(scan_flag_is_not_saved_and_resets_to_false_on_restore) {
    Battle b = duelAt(450.0);
    b.setScanCheat(true);
    BattleSnapshot s = b.snapshot();
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(!r.scanCheat());
    Battle t(BattleConfig{});
    t.setScanCheat(true);
    CHECK(Battle::fromSnapshot(s, t));  // 旗が立っていた戦闘へ復元しても false に戻る
    CHECK(!t.scanCheat());
    CHECK(!t.isVisible(0, 1));
    // セーブの文面は旗の有無で変わらない
    Battle c = duelAt(450.0);
    SaveData d1, d2;
    d1.battle = c.snapshot();
    c.setScanCheat(true);
    d2.battle = c.snapshot();
    CHECK(serializeSave(d1) == serializeSave(d2));
}
