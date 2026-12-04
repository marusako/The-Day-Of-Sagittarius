// 段階 50（修正 24）の core: squadsInRect／ズームの範囲と zoomLabel／レーザーは旗艦どうしだけ／
// BattleEventType::BeamLost／Battle::lostMarks／分隊の対ミサイル安全圏＝旗艦の視界／分隊が指示どおり動く。
// 仕様は docs/plans/35-revision24.md の 4・5・7・8・9・11・12。公開の API だけで確かめる。
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

using Ids24 = std::vector<int>;

// 両軍とも攻撃 100。発射間隔なし。
BattleConfig cfg24(int n = 1) {
    return makeConfig(n, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
}

// 艦隊 mainId から分隊を 1 つ出して p に置く。
int addSquad24(Battle& b, int mainId, Vec2 p) {
    CHECK(b.splitSquadron(mainId, 1));
    int id = b.fleets().back().id;
    CHECK(b.warpFleet(id, p));
    return id;
}

// 1v1。味方旗艦 id 0 は (2500,4200)、敵旗艦 id 1 は (2500,800)。中央付近は空いている。
Battle neutral24(BattleConfig c = cfg24()) {
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 4200.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 800.0}));
    return b;
}

}  // namespace

// =============================== 4. squadsInRect ===============================

TEST(rev24_squadsInRect_returns_own_squads_inside_sorted_any_corner_order) {
    Battle b = neutral24();
    int a = addSquad24(b, 0, Vec2{2600.0, 2600.0});
    int c = addSquad24(b, 0, Vec2{2400.0, 2400.0});
    int out = addSquad24(b, 0, Vec2{2800.0, 2500.0});
    addSquad24(b, 1, Vec2{2500.0, 2500.0});  // 敵の分隊は含めない
    const Vec2 lo{2300.0, 2300.0}, hi{2700.0, 2700.0};
    const Ids24 want{a, c};
    CHECK(squadsInRect(b, 0, 1, lo, hi) == want);
    CHECK(squadsInRect(b, 0, 1, hi, lo) == want);
    CHECK(squadsInRect(b, 0, 1, Vec2{lo.x, hi.y}, Vec2{hi.x, lo.y}) == want);
    CHECK(squadsInRect(b, 0, 1, Vec2{hi.x, lo.y}, Vec2{lo.x, hi.y}) == want);
    (void)out;
}

TEST(rev24_squadsInRect_includes_boundary_and_excludes_just_outside) {
    Battle b = neutral24();
    int onCorner = addSquad24(b, 0, Vec2{2300.0, 2300.0});
    int onEdge = addSquad24(b, 0, Vec2{2700.0, 2500.0});
    addSquad24(b, 0, Vec2{2700.5, 2600.0});
    addSquad24(b, 0, Vec2{2500.0, 2299.5});
    CHECK((squadsInRect(b, 0, 1, Vec2{2300.0, 2300.0}, Vec2{2700.0, 2700.0}) == Ids24{onCorner, onEdge}));
}

TEST(rev24_squadsInRect_excludes_flagships_and_dead_squads) {
    Battle b = neutral24();
    int a = addSquad24(b, 0, Vec2{2500.0, 3000.0});
    int dead = addSquad24(b, 0, Vec2{2600.0, 3000.0});
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(dead)].alive = false;
    s.fleets[static_cast<size_t>(dead)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK((squadsInRect(r, 0, 1, Vec2{0.0, 0.0}, Vec2{5000.0, 10000.0}) == Ids24{a}));
}

TEST(rev24_squadsInRect_filters_by_player_and_team) {
    Battle b(cfg24(3));  // 味方 id 0..2（player 1..3）、敵 id 3..5
    CHECK(b.splitSquadron(0, 1));
    int p1 = b.fleets().back().id;
    CHECK(b.splitSquadron(1, 2));
    int p2b = b.fleets().back().id;
    CHECK(b.splitSquadron(3, 1));
    int enemy = b.fleets().back().id;
    const Vec2 a{0.0, 0.0}, c{b.mapW(), b.mapH()};
    CHECK((squadsInRect(b, 0, 1, a, c) == Ids24{p1}));
    CHECK((squadsInRect(b, 0, 2, a, c) == Ids24{p2b - 1, p2b}));
    CHECK(squadsInRect(b, 0, 3, a, c).empty());
    CHECK((squadsInRect(b, 1, 1, a, c) == Ids24{enemy}));
}

// =============================== 5. zoomLabel ===============================

TEST(rev24_zoomLabel_shows_display_scale_with_one_decimal) {
    CHECK_EQ(zoomLabel(0.3), std::string("\xC3\x97" "1.0"));  // "×1.0"
    CHECK_EQ(zoomLabel(0.15), std::string("\xC3\x97" "0.5"));
    CHECK_EQ(zoomLabel(1.5), std::string("\xC3\x97" "5.0"));
    for (int k = 1; k <= 10; ++k) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "\xC3\x97%d.%d", k / 2, (k % 2) * 5);
        CHECK_EQ(zoomLabel(0.15 * k), std::string(buf));
    }
}

TEST(rev24_zoomLabel_follows_zoomCamera_through_all_ten_steps) {
    Camera c{Vec2{2500.0, 5000.0}, kZoomMin, 800, 600};
    const char* want[] = {"0.5", "1.0", "1.5", "2.0", "2.5", "3.0", "3.5", "4.0", "4.5", "5.0"};
    for (int i = 0; i < 10; ++i) {
        CHECK_EQ(zoomLabel(c.zoom), std::string("\xC3\x97") + want[i]);
        zoomCamera(c, 1, Vec2{400.0, 300.0});
    }
    CHECK_EQ(zoomLabel(c.zoom), std::string("\xC3\x97" "5.0"));
}

// =============================== 5. ズームの定数と刻み ===============================

TEST(rev24_zoom_constants) {
    CHECK(near(kZoomMin, 0.15, 1e-12));
    CHECK(near(kZoomMax, 1.5, 1e-12));
    CHECK(near(kZoomStep, 0.15, 1e-12));
    CHECK(near(kDefaultZoom, 0.3, 1e-12));
}

TEST(rev24_zoomCamera_moves_one_step_per_notch_and_clamps) {
    Camera c{Vec2{2500.0, 5000.0}, 0.3, 800, 600};
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK(near(c.zoom, 0.45, 1e-12));
    zoomCamera(c, -2, Vec2{400.0, 300.0});
    CHECK(near(c.zoom, 0.15, 1e-12));
    zoomCamera(c, -1, Vec2{400.0, 300.0});
    CHECK(near(c.zoom, 0.15, 1e-12));
    zoomCamera(c, 100, Vec2{400.0, 300.0});
    CHECK(near(c.zoom, 1.5, 1e-12));
    zoomCamera(c, 1, Vec2{400.0, 300.0});
    CHECK(near(c.zoom, 1.5, 1e-12));
    zoomCamera(c, -100, Vec2{400.0, 300.0});
    CHECK(near(c.zoom, 0.15, 1e-12));
}

TEST(rev24_zoomCamera_round_trips_do_not_drift) {
    Camera c{Vec2{2500.0, 5000.0}, kDefaultZoom, 800, 600};
    std::vector<double> up;
    Camera first{c.center, kZoomMin, 800, 600};
    for (int i = 0; i < 10; ++i) {
        up.push_back(first.zoom);
        CHECK(near(first.zoom, 0.15 * (i + 1), 1e-12));
        zoomCamera(first, 1, Vec2{400.0, 300.0});
    }
    // 何度往復しても、同じ段は同じ値（ビット単位）になる。
    for (int round = 0; round < 50; ++round) {
        for (int i = 8; i >= 0; --i) {
            zoomCamera(first, -1, Vec2{400.0, 300.0});
            CHECK(near(first.zoom, up[static_cast<size_t>(i)], 1e-12));
        }
        for (int i = 1; i < 10; ++i) zoomCamera(first, 1, Vec2{400.0, 300.0});
        CHECK(near(first.zoom, up[9], 1e-12));
    }
    for (int i = 0; i < 100; ++i) {
        zoomCamera(c, 1, Vec2{400.0, 300.0});
        zoomCamera(c, -1, Vec2{400.0, 300.0});
    }
    CHECK(near(c.zoom, kDefaultZoom, 1e-12));
}

// =============================== 7. レーザーは旗艦どうしだけ ===============================

namespace {

// 分隊は beamTarget=-1。旗艦は -1 か、敵の旗艦（index 1）。破れたら false。
bool beamsAreSound(const Battle& b) {
    for (const Fleet& f : b.fleets()) {
        if (f.beamTarget == -1) continue;
        if (f.index != 1) return false;
        if (f.beamTarget < 0 || f.beamTarget >= static_cast<int>(b.fleets().size())) return false;
        const Fleet& t = F(b, f.beamTarget);
        if (t.index != 1 || t.team == f.team) return false;
    }
    return true;
}

bool idsMatchIndex(const Battle& b) {
    for (size_t i = 0; i < b.fleets().size(); ++i)
        if (b.fleets()[i].id != static_cast<int>(i)) return false;
    return true;
}

// 乱数で操作を重ねる。壊れた操作番号（なければ -1）を返す。beamsSeen はレーザーがつながっていた回数。
int fuzzBeams(int players, unsigned seed, int steps, int& beamsSeen) {
    std::mt19937 rng(seed);
    auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    Battle b(cfg24(players));
    // 全艦隊を中央に寄せて、見える・撃てる状況を作る。
    for (int i = 0; i < 2 * players; ++i) b.warpFleet(i, Vec2{2000.0 + 120.0 * i, 4000.0 + (i < players ? 300.0 : 0.0)});
    for (int step = 0; step < steps; ++step) {
        int n = static_cast<int>(b.fleets().size());
        int id = pick(n), other = pick(n);
        Vec2 p{1900.0 + pick(900), 3800.0 + pick(700)};
        switch (pick(11)) {
            case 0: b.splitSquadron(pick(2 * players), 1 + pick(3)); break;
            case 1: b.warpFleet(id, p); break;
            case 2: b.setDestination(id, p); break;
            case 3: b.fireCannon(id, other); break;
            case 4: b.fireMissile(id, other); break;
            case 5: b.orderGather(id); break;
            case 6: orderCannonFor(b, Ids24{id, other}, Ids24{pick(n)}); break;
            case 7: autoFireFor(b, Ids24{id, other}, Ids24{id, other}, Ids24{pick(n)}); break;
            case 8: {
                Battle r(BattleConfig{});
                if (!Battle::fromSnapshot(b.snapshot(), r)) return step;
                b = r;
                break;
            }
            case 9: b.stopCannon(id); break;
            default:
                for (int t = pick(40); t >= 0; --t) b.tick();
                break;
        }
        for (const Fleet& f : b.fleets())
            if (f.beamTarget != -1) ++beamsSeen;
        if (!beamsAreSound(b) || !idsMatchIndex(b)) return step;
        b.tick();
        if (!beamsAreSound(b) || !idsMatchIndex(b)) return step;
        if (b.winner() != -1) {
            b = Battle(cfg24(players));
            for (int i = 0; i < 2 * players; ++i)
                b.warpFleet(i, Vec2{2000.0 + 120.0 * i, 4000.0 + (i < players ? 300.0 : 0.0)});
        }
    }
    return -1;
}

}  // namespace

TEST(rev24_regress_beams_only_between_flagships_under_random_operations) {
    for (int players : {1, 3}) {
        int seen = 0;
        for (unsigned seed = 1; seed <= 40; ++seed) CHECK_EQ(fuzzBeams(players, seed, 400, seen), -1);
        CHECK(seen > 100);  // 実際にレーザーがつながる状況を通っている
    }
}

// 再現: レーザーを撃っている最中の旗艦から分隊を出すと、分隊が線を引き継いではいけない。
TEST(rev24_regress_squad_split_from_a_firing_flagship_has_no_beam) {
    for (int shooter : {0, 1}) {
        Battle b(cfg24());
        CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
        CHECK(b.warpFleet(1, Vec2{2500.0, 2750.0}));
        CHECK(b.fireCannon(shooter, 1 - shooter));
        b.tick();
        CHECK(b.splitSquadron(shooter, 2));
        for (const Fleet& f : b.fleets())
            if (f.index >= 2) {
                CHECK_EQ(f.beamTarget, -1);
                CHECK_EQ(f.beamCarry, 0);
            }
        b.tick();
        CHECK(beamsAreSound(b));
        CHECK_EQ(F(b, shooter).beamTarget, 1 - shooter);  // 旗艦の線はそのまま
    }
}

TEST(rev24_regress_squads_never_get_a_beam_and_cannot_be_beamed) {
    Battle b(cfg24());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 2750.0}));
    int mine = addSquad24(b, 0, Vec2{2450.0, 2900.0});
    int theirs = addSquad24(b, 1, Vec2{2550.0, 2850.0});
    CHECK(b.fireCannon(0, 1));
    CHECK(!b.fireCannon(mine, 1));
    CHECK(!b.fireCannon(0, theirs));
    CHECK(!b.fireCannon(0, mine));
    CHECK(!b.fireCannon(1, mine));
    orderCannonFor(b, Ids24{mine, theirs}, Ids24{});
    for (int i = 0; i < 60; ++i) {
        b.tick();
        CHECK(beamsAreSound(b));
    }
}

// =============================== 8. BeamLost ===============================

namespace {

std::vector<BattleEvent> beamLost(const std::vector<BattleEvent>& ev) {
    std::vector<BattleEvent> r;
    for (const BattleEvent& e : ev)
        if (e.type == BattleEventType::BeamLost) r.push_back(e);
    return r;
}

// 旗艦どうし距離 250 で shooter（0 か 1）がレーザーをつないだ状態。イベントは取り出し済み。
Battle beamScene(int shooter) {
    Battle b(cfg24());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 2750.0}));
    CHECK(b.fireCannon(shooter, 1 - shooter));
    b.tick();
    CHECK_EQ(F(b, shooter).beamTarget, 1 - shooter);
    b.takeEvents();
    return b;
}

}  // namespace

TEST(rev24_beamLost_once_when_target_leaves_sight_within_range) {
    for (int shooter : {0, 1}) {
        Battle b = beamScene(shooter);
        const double dir = shooter == 0 ? -1.0 : 1.0;  // 目標を遠ざける向き
        Vec2 s = F(b, shooter).pos;
        CHECK(b.warpFleet(1 - shooter, Vec2{s.x, s.y + dir * 600.0}));  // 射程 900 内・視界の外
        CHECK(!b.isVisible(shooter, 1 - shooter));
        b.tick();
        CHECK_EQ(F(b, shooter).beamTarget, -1);
        std::vector<BattleEvent> ev = beamLost(b.takeEvents());
        // 相手側は撃っていないので、出るのは撃っていた側の 1 回だけ。
        CHECK_EQ(ev.size(), 1u);
        if (ev.size() == 1) {
            CHECK_EQ(ev[0].team, shooter);
            CHECK_EQ(ev[0].fleetId, shooter);
        }
        for (int i = 0; i < 30; ++i) b.tick();
        CHECK_EQ(beamLost(b.takeEvents()).size(), 0u);
    }
}

TEST(rev24_beamLost_when_the_spotter_leaves) {
    Battle b(cfg24());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3500.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 2750.0}));  // 距離 750: 旗艦だけでは見えない
    int spotter = addSquad24(b, 0, Vec2{2500.0, 2900.0});
    CHECK(b.fireCannon(0, 1));
    b.tick();
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK_EQ(beamLost(b.takeEvents()).size(), 0u);
    CHECK(b.warpFleet(spotter, Vec2{500.0, 8000.0}));
    b.tick();
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(beamLost(b.takeEvents()).size(), 1u);
}

TEST(rev24_no_beamLost_when_target_goes_out_of_range_but_stays_visible) {
    Battle b = beamScene(0);
    addSquad24(b, 0, Vec2{2500.0, 1900.0});
    CHECK(b.warpFleet(1, Vec2{2500.0, 1800.0}));  // 距離 1200: 射程外、分隊からは見える
    CHECK(b.isVisible(0, 1));
    b.tick();
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(beamLost(b.takeEvents()).size(), 0u);
}

TEST(rev24_no_beamLost_when_target_is_destroyed) {
    Battle b = withShips(beamScene(0), 1, 5);
    std::vector<BattleEvent> all;
    for (int i = 0; i < 90; ++i) {
        b.tick();
        for (const BattleEvent& e : b.takeEvents()) all.push_back(e);
    }
    CHECK(!F(b, 1).alive);
    CHECK_EQ(F(b, 0).beamTarget, -1);
    CHECK_EQ(beamLost(all).size(), 0u);
}

TEST(rev24_no_beamLost_on_stopCannon_or_without_a_beam) {
    Battle b = beamScene(0);
    b.stopCannon(0);
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    for (int i = 0; i < 10; ++i) b.tick();
    CHECK_EQ(beamLost(b.takeEvents()).size(), 0u);
}

// =============================== 9. lostMarks ===============================

namespace {

std::vector<LostMark> marksOf(const Battle& b, int id) {
    std::vector<LostMark> r;
    for (const LostMark& m : b.lostMarks())
        if (m.fleetId == id) r.push_back(m);
    return r;
}

const Vec2 kSeen{2500.0, 3950.0};    // 味方旗艦 (2500,4200) から 250: 見える
const Vec2 kHidden{2500.0, 3000.0};  // 1200: 見えない

}  // namespace

TEST(rev24_lostMarks_records_enemy_squad_and_flagship_that_leave_sight) {
    for (bool flagship : {false, true}) {
        Battle b = neutral24();
        int id = 1;
        if (flagship) CHECK(b.warpFleet(1, kSeen));
        else id = addSquad24(b, 1, kSeen);
        b.tick();
        CHECK(b.isVisible(0, id));
        CHECK_EQ(b.lostMarks().size(), 0u);
        CHECK(b.warpFleet(id, kHidden));
        b.tick();
        std::vector<LostMark> m = marksOf(b, id);
        CHECK_EQ(m.size(), 1u);
        CHECK_EQ(b.lostMarks().size(), 1u);
        if (m.size() == 1) {
            // 直前に見えていた位置か、現在位置。
            CHECK(dist(m[0].pos, kSeen) < 1.0 || dist(m[0].pos, kHidden) < 1.0);
            CHECK(m[0].tick >= b.tickCount() - 1 && m[0].tick <= b.tickCount());
        }
    }
}

TEST(rev24_lostMarks_position_is_where_a_walking_enemy_vanished) {
    Battle b = neutral24();
    int id = addSquad24(b, 1, Vec2{2500.0, 3950.0});
    CHECK(b.setDestination(id, Vec2{2500.0, 3000.0}));
    b.tick();
    CHECK(b.isVisible(0, id));
    for (int i = 0; i < 3000 && b.isVisible(0, id); ++i) b.tick();
    CHECK(!b.isVisible(0, id));
    std::vector<LostMark> m = marksOf(b, id);
    CHECK_EQ(m.size(), 1u);
    if (m.size() == 1) CHECK(dist(m[0].pos, F(b, id).pos) < 20.0);
}

TEST(rev24_lostMarks_stay_90_ticks_then_disappear_and_do_not_move) {
    Battle b = neutral24();
    int id = addSquad24(b, 1, kSeen);
    b.tick();
    CHECK(b.warpFleet(id, kHidden));
    b.tick();
    CHECK_EQ(marksOf(b, id).size(), 1u);
    if (marksOf(b, id).size() != 1) return;
    const LostMark first = marksOf(b, id)[0];
    CHECK(b.warpFleet(id, Vec2{1000.0, 2000.0}));  // 見えないまま動いても記録は変わらない
    while (b.tickCount() - first.tick < 90) b.tick();
    CHECK_EQ(marksOf(b, id).size(), 1u);
    if (marksOf(b, id).size() == 1) {
        CHECK_EQ(marksOf(b, id)[0].tick, first.tick);
        CHECK(dist(marksOf(b, id)[0].pos, first.pos) < 1e-6);
    }
    b.tick();
    CHECK_EQ(marksOf(b, id).size(), 0u);
}

TEST(rev24_lostMarks_cleared_when_seen_again_and_only_latest_kept) {
    Battle b = neutral24();
    int id = addSquad24(b, 1, kSeen);
    b.tick();
    CHECK(b.warpFleet(id, kHidden));
    b.tick();
    CHECK_EQ(marksOf(b, id).size(), 1u);
    CHECK(b.warpFleet(id, kSeen));
    b.tick();
    CHECK_EQ(marksOf(b, id).size(), 0u);
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK(b.warpFleet(id, kHidden));
    b.tick();
    std::vector<LostMark> m = marksOf(b, id);
    CHECK_EQ(m.size(), 1u);
    if (m.size() == 1) CHECK(m[0].tick >= b.tickCount() - 1);
}

TEST(rev24_lostMarks_keeps_one_mark_per_enemy) {
    Battle b = neutral24();
    int a = addSquad24(b, 1, kSeen);
    int c = addSquad24(b, 1, Vec2{2600.0, 3950.0});
    b.tick();
    CHECK(b.warpFleet(a, kHidden));
    CHECK(b.warpFleet(c, Vec2{3000.0, 3000.0}));
    b.tick();
    CHECK_EQ(marksOf(b, a).size(), 1u);
    CHECK_EQ(marksOf(b, c).size(), 1u);
    CHECK_EQ(b.lostMarks().size(), 2u);
}

TEST(rev24_lostMarks_none_for_never_seen_enemy_or_own_fleets) {
    Battle b = neutral24();
    int id = addSquad24(b, 1, kHidden);
    int mine = addSquad24(b, 0, Vec2{2500.0, 1000.0});  // 敵旗艦の近く（敵から見える）
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK(b.warpFleet(id, Vec2{1000.0, 2000.0}));
    CHECK(b.warpFleet(mine, Vec2{4500.0, 6000.0}));  // 敵の視界から出る
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK_EQ(marksOf(b, id).size(), 0u);
    CHECK_EQ(marksOf(b, mine).size(), 0u);
    CHECK_EQ(marksOf(b, 0).size(), 0u);
}

TEST(rev24_lostMarks_none_for_destroyed_enemy) {
    BattleConfig c = cfg24();
    Battle b = neutral24(c);
    int id = addSquad24(b, 1, Vec2{2500.0, 3700.0});
    int shooterEyes = addSquad24(b, 0, Vec2{2500.0, 3850.0});
    (void)shooterEyes;
    b.tick();
    CHECK(b.isVisible(0, id));
    CHECK(b.fireMissile(0, id));
    for (int i = 0; i < 600 && F(b, id).alive; ++i) b.tick();
    CHECK(!F(b, id).alive);
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK_EQ(marksOf(b, id).size(), 0u);
}

// =============================== 11. 安全圏 = 自軍旗艦の視界 ===============================

namespace {

// 敵旗艦 id 1 (2500,2000)、敵分隊 id 2 を旗艦の下 off に、味方旗艦 id 0 を分隊のさらに下 250 に置く。
Battle zoneScene(double off, int enemySpeed) {
    Battle b(cfg24());
    CHECK(b.warpFleet(1, Vec2{2500.0, 2000.0}));
    CHECK(b.setSpeed(1, enemySpeed));
    int sq = addSquad24(b, 1, Vec2{2500.0, 2000.0 + off});
    CHECK_EQ(sq, 2);
    CHECK(b.warpFleet(0, Vec2{2500.0, 2000.0 + off + 250.0}));
    CHECK(b.isVisible(0, 2));
    return b;
}

}  // namespace

TEST(rev24_safe_zone_is_flagship_sight_radius_and_depends_on_speed) {
    for (int speed : {0, 4}) {
        Battle probe = zoneScene(200.0, speed);
        const double r = probe.searchRadiusOf(1);
        CHECK(near(r, speed == 0 ? 400.0 : 300.0));
        for (double off : {101.0, 200.0, r}) {  // 艦隊円の外・視界の中（境界を含む）
            Battle b = zoneScene(off, speed);
            CHECK(b.inOwnFleetCircle(2));
            CHECK(b.fireMissile(0, 2));  // 安全圏内でも発射はできる
            CHECK_EQ(aliveMissiles(b), 1);
            b.tick();
            CHECK_EQ(aliveMissiles(b), 0);
            CHECK(F(b, 2).alive);
        }
        Battle out = zoneScene(r + 1.0, speed);
        CHECK(!out.inOwnFleetCircle(2));
        CHECK(out.fireMissile(0, 2));
        out.tick();
        CHECK_EQ(aliveMissiles(out), 1);
        runSeconds(out, 3.0);
        CHECK(!F(out, 2).alive);
    }
}

TEST(rev24_safe_zone_spends_ammo_when_firing_inside) {
    Battle b = zoneScene(200.0, 4);
    int m0 = F(b, 0).missiles;
    CHECK(b.fireMissile(0, 2));
    CHECK_EQ(F(b, 0).missiles, m0 - 1);
}

TEST(rev24_safe_zone_removes_missile_when_squad_enters_sight) {
    Battle b = zoneScene(600.0, 4);
    CHECK(b.fireMissile(0, 2));
    for (int i = 0; i < 3; ++i) b.tick();
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK(b.warpFleet(2, Vec2{2500.0, 2250.0}));
    b.tick();
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK(F(b, 2).alive);
}

TEST(rev24_safe_zone_applies_to_ally_squads_and_only_own_flagship) {
    for (double off : {200.0, 350.0}) {
        Battle b = neutral24();
        int sq = addSquad24(b, 0, Vec2{2500.0, 4200.0 - off});
        CHECK(b.warpFleet(1, Vec2{2500.0, 4200.0 - off - 250.0}));
        const double r = b.searchRadiusOf(0);
        CHECK(b.isVisible(1, sq));
        CHECK(b.fireMissile(1, sq));
        b.tick();
        CHECK_EQ(aliveMissiles(b), off <= r ? 0 : 1);
    }
    // 敵の旗艦の視界の中でも、自軍の旗艦から遠ければ守られない。
    Battle b = neutral24();
    int sq = addSquad24(b, 0, Vec2{2500.0, 1000.0});
    CHECK(!b.inOwnFleetCircle(sq));
}

TEST(rev24_safe_zone_does_not_use_other_players_flagship) {
    Battle b(cfg24(3));
    CHECK(b.warpFleet(0, Vec2{1000.0, 9000.0}));
    CHECK(b.warpFleet(1, Vec2{4000.0, 9000.0}));
    CHECK(b.splitSquadron(0, 1));
    int sq = b.fleets().back().id;
    CHECK(b.warpFleet(sq, Vec2{4000.0, 8800.0}));  // 味方 player 2 の視界の中
    CHECK(!b.inOwnFleetCircle(sq));
}

// =============================== 12. 分隊が指示どおり動く ===============================

namespace {

const double kArrive = 12.0 + 1e-6;

// ids がすべて hasDest=false になるまで進める（最大 120 秒）。
void runUntilStopped(Battle& b, const Ids24& ids) {
    for (int i = 0; i < 120 * kTicksPerSec; ++i) {
        bool moving = false;
        for (int id : ids) moving = moving || F(b, id).hasDest;
        if (!moving) return;
        b.tick();
    }
}

// 止まったあと 2 秒間、動かない（震えない）。
bool staysStill(Battle b, const Ids24& ids) {
    std::vector<Vec2> p;
    for (int id : ids) p.push_back(F(b, id).pos);
    for (int i = 0; i < 2 * kTicksPerSec; ++i) {
        b.tick();
        for (size_t k = 0; k < ids.size(); ++k)
            if (dist(F(b, ids[k]).pos, p[k]) > 0.5 || F(b, ids[k]).hasDest) return false;
    }
    return true;
}

void expectArrives(Battle& b, int id, Vec2 dest) {
    CHECK(b.setDestination(id, dest));
    runUntilStopped(b, Ids24{id});
    CHECK(!F(b, id).hasDest);
    CHECK(dist(F(b, id).pos, dest) <= kArrive);
    CHECK(staysStill(b, Ids24{id}));
}

const Vec2 kDest{2500.0, 2500.0};

}  // namespace

TEST(rev24_move_to_point_occupied_by_a_squad) {
    for (int owner : {0, 1}) {
        for (double dx : {0.0, 3.0}) {
            Battle b = neutral24();
            addSquad24(b, owner, Vec2{kDest.x + dx, kDest.y});
            int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
            expectArrives(b, sq, kDest);
        }
    }
}

TEST(rev24_move_several_squads_to_the_same_point) {
    for (int n : {2, 3}) {
        Battle b = neutral24();
        Ids24 ids;
        for (int i = 0; i < n; ++i) ids.push_back(addSquad24(b, 0, Vec2{2300.0 + 200.0 * i, 3000.0}));
        for (int id : ids) CHECK(b.setDestination(id, kDest));
        runUntilStopped(b, ids);
        for (int id : ids) {
            CHECK(!F(b, id).hasDest);
            CHECK(dist(F(b, id).pos, kDest) <= kArrive);
        }
        CHECK(staysStill(b, ids));
    }
}

TEST(rev24_move_many_squads_to_the_same_point_all_stop) {
    Battle b = neutral24();
    Ids24 ids;
    for (int i = 0; i < 10; ++i) ids.push_back(addSquad24(b, 0, Vec2{2050.0 + 100.0 * i, 3000.0 + 13.0 * i}));
    for (int id : ids) CHECK(b.setDestination(id, kDest));
    runUntilStopped(b, ids);
    for (int id : ids) {
        CHECK(!F(b, id).hasDest);
        CHECK(dist(F(b, id).pos, kDest) <= 36.0);  // 10 個が重ならずに集まれる範囲
    }
    CHECK(staysStill(b, ids));
}

TEST(rev24_move_through_a_parked_squad_on_the_straight_line) {
    for (double dx : {0.0, 0.5}) {
        Battle b = neutral24();
        addSquad24(b, 0, Vec2{2500.0 + dx, 2800.0});
        int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
        expectArrives(b, sq, kDest);
    }
}

TEST(rev24_two_squads_swap_places_head_on) {
    Battle b = neutral24();
    int a = addSquad24(b, 0, Vec2{2500.0, 2500.0});
    int c = addSquad24(b, 0, Vec2{2500.0, 3000.0});
    CHECK(b.setDestination(a, Vec2{2500.0, 3000.0}));
    CHECK(b.setDestination(c, Vec2{2500.0, 2500.0}));
    runUntilStopped(b, Ids24{a, c});
    CHECK(!F(b, a).hasDest);
    CHECK(!F(b, c).hasDest);
    CHECK(dist(F(b, a).pos, Vec2{2500.0, 3000.0}) <= kArrive);
    CHECK(dist(F(b, c).pos, Vec2{2500.0, 2500.0}) <= kArrive);
}

TEST(rev24_move_into_another_fleet_circle_stops_at_the_edge) {
    // 相手: 敵の旗艦（1v1）と、味方の別 player の旗艦（3v3）。
    for (bool enemy : {true, false}) {
        for (Vec2 off : {Vec2{0.0, 0.0}, Vec2{0.0, 50.0}, Vec2{40.0, 30.0}, Vec2{0.0, -50.0}, Vec2{95.0, 0.0}}) {
            Battle b(cfg24(enemy ? 1 : 3));
            const int other = 1;  // 1v1 は敵旗艦、3v3 は味方 player 2 の旗艦
            CHECK(b.warpFleet(other, kDest));
            CHECK(b.warpFleet(0, Vec2{1000.0, 8000.0}));
            int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
            CHECK(b.setDestination(sq, Vec2{kDest.x + off.x, kDest.y + off.y}));
            runUntilStopped(b, Ids24{sq});
            CHECK(!F(b, sq).hasDest);
            const double d = dist(F(b, sq).pos, F(b, other).pos);
            CHECK(d >= kFleetCircleRadius - 0.5);
            CHECK(d <= kFleetCircleRadius + kArrive);
            CHECK(staysStill(b, Ids24{sq}));
        }
    }
}

TEST(rev24_move_past_another_fleet_circle_reaches_the_far_side) {
    for (double dx : {0.0, 0.5, 60.0}) {
        Battle b = neutral24();
        CHECK(b.warpFleet(1, Vec2{2500.0 + dx, 2800.0}));  // 直線の途中に敵の艦隊円
        int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
        expectArrives(b, sq, kDest);
    }
}

TEST(rev24_move_inside_own_fleet_circle) {
    for (Vec2 off : {Vec2{0.0, 0.0}, Vec2{50.0, 0.0}, Vec2{0.0, -80.0}}) {
        Battle b = neutral24();
        CHECK(b.warpFleet(0, kDest));
        int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
        expectArrives(b, sq, Vec2{kDest.x + off.x, kDest.y + off.y});
        CHECK(F(b, sq).alive);
    }
}

TEST(rev24_move_order_after_gather_order_wins) {
    for (int ticks : {0, 1, 30}) {
        Battle b = neutral24();
        int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
        CHECK(b.orderGather(sq));
        for (int i = 0; i < ticks; ++i) b.tick();
        CHECK(b.setDestination(sq, kDest));
        CHECK(!F(b, sq).gathering);
        runUntilStopped(b, Ids24{sq});
        CHECK(F(b, sq).alive);
        CHECK(!F(b, sq).hasDest);
        CHECK(dist(F(b, sq).pos, kDest) <= kArrive);
    }
}

TEST(rev24_move_into_own_circle_after_gather_does_not_merge) {
    Battle b = neutral24();
    CHECK(b.warpFleet(0, kDest));
    int sq = addSquad24(b, 0, Vec2{2500.0, 3100.0});
    CHECK(b.orderGather(sq));
    b.tick();
    CHECK(b.setDestination(sq, Vec2{2550.0, 2500.0}));
    runUntilStopped(b, Ids24{sq});
    CHECK(F(b, sq).alive);
    CHECK(dist(F(b, sq).pos, Vec2{2550.0, 2500.0}) <= kArrive);
}
