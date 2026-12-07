// 段階 136: Windows 側にあった判断を core へ寄せたもの（この PC でテストできるように）。
// resolveMapClick: MAP の左クリックが「敵艦隊のロック」「味方の選択」「移動」のどれになるか。
// toggledLockIds: ロックの切り替え（敵艦隊だけ・1 つまで）。
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
Camera cam66(Vec2 center) {
    Camera c;
    c.center = center;
    c.zoom = 1.0;
    c.viewW = 800;
    c.viewH = 600;
    return c;
}
const Vec2 kCenter{400.0, 300.0};  // center を置いた点は画面の (400, 300)
}  // namespace

TEST(rev66_click_on_empty_ground_is_a_move) {
    Battle b(fastConfig());
    const Camera c = cam66(Vec2{2500.0, 5000.0});
    CHECK(resolveMapClick(b, 0, c, kCenter).kind == MapClickKind::Move);
    CHECK_EQ(resolveMapClick(b, 0, c, kCenter).id, -1);
}

TEST(rev66_click_on_an_ally_selects_it) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 2
    CHECK(b.warpFleet(2, Vec2{2500.0, 5000.0}));
    const MapClick r = resolveMapClick(b, 0, cam66(Vec2{2500.0, 5000.0}), kCenter);
    CHECK(r.kind == MapClickKind::SelectAlly);
    CHECK_EQ(r.id, 2);
}

TEST(rev66_click_on_a_visible_enemy_flagship_locks_it) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3100.0}));
    CHECK(b.isVisible(0, 1));
    const MapClick r = resolveMapClick(b, 0, cam66(Vec2{2500.0, 3100.0}), kCenter);
    CHECK(r.kind == MapClickKind::LockEnemy);
    CHECK_EQ(r.id, 1);
}

TEST(rev66_enemy_squads_are_ignored_by_the_click) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 2950.0}));
    CHECK(b.isVisible(0, 2));
    const MapClick r = resolveMapClick(b, 0, cam66(Vec2{2500.0, 2950.0}), kCenter);
    CHECK(r.kind == MapClickKind::Move);  // 敵の分隊は、無いものとして扱う
}

TEST(rev66_when_enemy_and_ally_overlap_the_nearer_one_wins) {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 3010.0}));  // 敵旗艦（視界内）
    CHECK(b.isVisible(0, 1));
    // クリック位置は敵旗艦のすぐ近く（画面で 2px）、味方旗艦は 8px
    CHECK(resolveMapClick(b, 0, cam66(Vec2{2500.0, 3012.0}), kCenter).kind == MapClickKind::LockEnemy);
    // 味方旗艦のすぐ近く（2px）、敵旗艦は 8px
    CHECK(resolveMapClick(b, 0, cam66(Vec2{2500.0, 3002.0}), kCenter).kind == MapClickKind::SelectAlly);
}

TEST(rev66_toggledLockIds_flagship_only_one_at_a_time_and_toggle_off) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    const std::vector<int> none;
    CHECK((toggledLockIds(b, none, 1) == std::vector<int>{1}));       // 敵旗艦をロック
    CHECK((toggledLockIds(b, std::vector<int>{1}, 1) == none));       // もう一度で解除
    CHECK((toggledLockIds(b, none, 2) == none));                      // 分隊はロックしない
    CHECK((toggledLockIds(b, std::vector<int>{1}, 2) == std::vector<int>{1}));  // 分隊のクリックでロックは変わらない
    CHECK((toggledLockIds(b, none, 99) == none));                     // 範囲外は無視
}
