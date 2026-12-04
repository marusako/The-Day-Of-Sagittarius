// 段階 52: CPU Lv1〜4 と行動原理。仕様は docs/plans/37-revision26.md の「行動原理」「外から見える形」。
// 性質のテストは座標や実装の細部に寄せすぎないよう、しきい値を緩めにしている。
#include <algorithm>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
SetupConfig setupOf(int choice, int allyAi, int enemyAi) {
    SetupConfig sc;
    sc.playersChoice = choice;
    sc.allyAi = allyAi;
    sc.enemyAi = enemyAi;
    return sc;
}

// いまの tick が判断の tick でなければ、そこまで進めてから 1 回判断する（判断のあとは進めない）。
void decide(Battle& b, AiRunner& r) {
    while (b.tickCount() % kAiIntervalTicks != 0) b.tick();
    r.update(b);
}

// n 回判断する。最後の判断のあとは 1 tick だけ進めるので、続けて decide を呼ぶと次の判断になる。
void decideTimes(Battle& b, AiRunner& r, int n) {
    for (int i = 0; i < n; ++i) {
        decide(b, r);
        b.tick();
    }
}

std::vector<int> squadIds(const Battle& b, int team, int player) {
    std::vector<int> v;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && f.index >= 2) v.push_back(f.id);
    return v;
}

// 初動の扇形の索敵（段階 60）を終わらせる: 分隊を行き先へ運んで、もう一度判断させる。
void finishOpening(Battle& b, AiRunner& r, int team, int player) {
    CHECK(b.warpFleet(0, Vec2{50.0, 50.0}));  // 行き先の近くの味方旗艦が見つからないよう、隅へ退ける
    for (int id : squadIds(b, team, player))
        if (F(b, id).hasDest) CHECK(b.warpFleet(id, F(b, id).dest));
    decideTimes(b, r, 1);
}

// (team, player) の生きている分隊のうち、行き先が p から radius 以内の数。
int destsNear(const Battle& b, int team, int player, Vec2 p, double radius) {
    int n = 0;
    for (int id : squadIds(b, team, player))
        if (F(b, id).hasDest && dist(F(b, id).dest, p) <= radius) ++n;
    return n;
}

// snapshot 経由で艦隊を撃破された状態にする（AiRunner から見れば撃破と同じ）。
void kill(Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    b = r;
}

// team のどの艦隊の位置・行き先からも margin 以上離れた点を探す（「もともと向かっていた」を除くため）。
bool findQuietPoint(const Battle& b, int team, double margin, Vec2& out) {
    for (double fy : {0.5, 0.4, 0.6, 0.3, 0.7}) {
        for (double fx = 0.1; fx < 0.95; fx += 0.05) {
            Vec2 p{b.mapW() * fx, b.mapH() * fy};
            bool ok = true;
            for (const Fleet& f : b.fleets()) {
                if (f.team != team || !f.alive) continue;
                if (dist(f.pos, p) < margin || (f.hasDest && dist(f.dest, p) < margin)) ok = false;
            }
            if (ok) {
                out = p;
                return true;
            }
        }
    }
    return false;
}

bool sameState(const Battle& a, const Battle& b) {
    if (a.fleets().size() != b.fleets().size() || a.missiles().size() != b.missiles().size()) return false;
    for (size_t i = 0; i < a.fleets().size(); ++i) {
        const Fleet &x = a.fleets()[i], &y = b.fleets()[i];
        if (x.alive != y.alive || x.ships != y.ships || x.pos.x != y.pos.x || x.pos.y != y.pos.y ||
            x.hasDest != y.hasDest || x.dest.x != y.dest.x || x.dest.y != y.dest.y ||
            x.speedLevel != y.speedLevel || x.missiles != y.missiles || x.beamTarget != y.beamTarget)
            return false;
    }
    return true;
}

// ⑤ の場面。敵 CPU の旗艦 id 1 (2500,3000)。味方旗艦は初期位置（遠い）。
// 味方の分隊を count 個、敵旗艦の下 offset の位置に並べる。spotter が true なら敵の分隊を 1 つ近くに置いて見えるようにする。
Battle missileScene(const SetupConfig& sc, int lockMax, int count, double offset, bool spotter, std::vector<int>& targets) {
    BattleConfig c = toBattleConfig(sc);
    c.tune.lockSquadMax = lockMax;
    Battle b(c);
    CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0}));
    targets.clear();
    for (int i = 0; i < count; ++i) {
        CHECK(b.splitSquadron(0, 1));
        int id = b.fleets().back().id;
        CHECK(b.warpFleet(id, Vec2{2440.0 + 30.0 * i, 3000.0 + offset}));
        targets.push_back(id);
    }
    if (spotter) {
        CHECK(b.splitSquadron(1, 1));
        CHECK(b.warpFleet(b.fleets().back().id, Vec2{2500.0, 3000.0 + offset + 100.0}));
    }
    return b;
}
}  // namespace

// ---- 外から見える形 ----

TEST(rev26_ai_names_and_count) {
    CHECK_EQ(kAiCount, 4);
    CHECK_EQ(std::string(aiName(0)), std::string("CPU Lv1"));
    CHECK_EQ(std::string(aiName(1)), std::string("CPU Lv2"));
    CHECK_EQ(std::string(aiName(2)), std::string("CPU Lv3"));
    CHECK_EQ(std::string(aiName(3)), std::string("CPU Lv4"));
    CHECK_EQ(std::string(aiName(-1)), std::string("CPU"));
    CHECK_EQ(std::string(aiName(4)), std::string("CPU"));
    CHECK_EQ(std::string(aiName(999)), std::string("CPU"));
}

TEST(rev26_unit_limit_per_level_and_clamped) {
    CHECK_EQ(cpuUnitLimit(1), 5);
    CHECK_EQ(cpuUnitLimit(2), 10);
    CHECK_EQ(cpuUnitLimit(3), 15);
    CHECK_EQ(cpuUnitLimit(4), 20);
    CHECK_EQ(cpuUnitLimit(0), 5);
    CHECK_EQ(cpuUnitLimit(-7), 5);
    CHECK_EQ(cpuUnitLimit(5), 20);
    CHECK_EQ(cpuUnitLimit(99), 20);
}

// ---- 数と出し直し ----

TEST(rev26_each_level_keeps_its_unit_limit) {
    for (int lv = 0; lv < 4; ++lv) {
        SetupConfig sc = setupOf(0, 0, lv);
        Battle b(toBattleConfig(sc));
        AiRunner r(sc);
        decideTimes(b, r, 5);
        CHECK_EQ(aliveFleets(b, 1, 1), cpuUnitLimit(lv + 1));
        CHECK_EQ(aliveFleets(b, 0, 1), 1);  // 人間は触らない
    }
}

TEST(rev26_ally_and_enemy_levels_are_separate) {
    SetupConfig sc = setupOf(1, 1, 3);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    Fleet human = F(b, 0);
    decideTimes(b, r, 5);
    CHECK_EQ(aliveFleets(b, 0, 1), 1);
    CHECK(!F(b, 0).hasDest);
    CHECK_EQ(F(b, 0).speedLevel, human.speedLevel);
    for (int p = 2; p <= 3; ++p) CHECK_EQ(aliveFleets(b, 0, p), 10);
    for (int p = 1; p <= 3; ++p) CHECK_EQ(aliveFleets(b, 1, p), 20);
}

TEST(rev26_destroyed_squads_are_relaunched) {
    SetupConfig sc = setupOf(0, 0, 1);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    std::vector<int> s = squadIds(b, 1, 1);
    CHECK(s.size() >= 3u);
    if (s.size() < 3u) return;
    for (int i = 0; i < 3; ++i) kill(b, s[static_cast<size_t>(i)]);
    CHECK_EQ(aliveFleets(b, 1, 1), 7);
    decideTimes(b, r, 3);
    CHECK_EQ(aliveFleets(b, 1, 1), 10);
}

TEST(rev26_runner_acts_only_on_interval_ticks) {
    CHECK_EQ(kAiIntervalTicks, 10);
    SetupConfig sc = setupOf(0, 0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    b.tick();
    r.update(b);
    CHECK_EQ(aliveFleets(b, 1, 1), 1);
    while (b.tickCount() < kAiIntervalTicks) b.tick();
    r.update(b);
    CHECK_EQ(aliveFleets(b, 1, 1), 5);
}

// ---- ③ 陣形用は格子状に散らばる ----

TEST(rev26_formation_squads_spread_over_the_map) {
    for (int lv = 0; lv < 4; ++lv) {
        SetupConfig sc = setupOf(0, 0, lv);
        Battle b(toBattleConfig(sc));
        AiRunner r(sc);
        decideTimes(b, r, 3);
        finishOpening(b, r, 1, 1);
        int squads = cpuUnitLimit(lv + 1) - 1;
        int formation = squads - squads / 3;  // 攻撃用は約 1/3、端数は陣形用
        // 行き先が互いに 500 以上離れる組を貪欲に拾う（攻撃用がまとまっていても陣形用の数は残る）。
        std::vector<Vec2> picked;
        for (int id : squadIds(b, 1, 1)) {
            if (!F(b, id).hasDest) continue;
            Vec2 d = F(b, id).dest;
            bool apart = true;
            for (Vec2 p : picked) apart = apart && dist(p, d) >= 500.0;
            if (apart) picked.push_back(d);
        }
        CHECK(static_cast<int>(picked.size()) >= formation);
        // Lv1 は陣形用が 3 つだけなので、左右・前後の広がりは Lv2 以上で見る。
        if (lv >= 1 && !picked.empty()) {
            double x0 = picked[0].x, x1 = x0, y0 = picked[0].y, y1 = y0;
            for (Vec2 p : picked) {
                x0 = std::min(x0, p.x);
                x1 = std::max(x1, p.x);
                y0 = std::min(y0, p.y);
                y1 = std::max(y1, p.y);
            }
            CHECK(x1 - x0 >= b.mapW() * 0.4);
            CHECK(y1 - y0 >= b.mapH() * 0.4);
        }
    }
}

// ---- ② 攻撃用 ----

TEST(rev26_attack_squads_wait_ahead_of_own_flagship_while_enemy_unknown) {
    SetupConfig sc = setupOf(0, 0, 3);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    finishOpening(b, r, 1, 1);
    Vec2 flag = F(b, 1).pos;  // 敵 CPU の前方は +y
    int n = 0;
    for (int id : squadIds(b, 1, 1)) {
        const Fleet& f = F(b, id);
        if (f.hasDest && f.dest.y >= flag.y && dist(f.dest, flag) <= 1800.0) ++n;
    }
    CHECK(n >= 19 / 3);
}

TEST(rev26_attack_squads_head_to_visible_enemy_flagship) {
    SetupConfig sc = setupOf(0, 0, 3);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    Vec2 p{3900.0, 4300.0};
    CHECK(b.warpFleet(0, p));
    std::vector<int> s = squadIds(b, 1, 1);
    CHECK(!s.empty());
    if (s.empty()) return;
    CHECK(b.warpFleet(s.back(), Vec2{p.x, p.y - 200.0}));
    decide(b, r);
    CHECK(destsNear(b, 1, 1, p, 600.0) >= 19 / 3);
}

// ---- ⑦ 見張りと、最後に見えた位置 ----

TEST(rev26_formation_squad_also_watches_enemy_flagship_and_goes_to_last_seen) {
    SetupConfig sc = setupOf(0, 0, 0);  // Lv1: 攻撃用 1・陣形用 3
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    Vec2 p{3900.0, 4300.0};
    CHECK(b.warpFleet(0, p));
    std::vector<int> s = squadIds(b, 1, 1);
    CHECK(!s.empty());
    if (s.empty()) return;
    CHECK(b.warpFleet(s.back(), Vec2{p.x, p.y - 200.0}));
    decide(b, r);
    CHECK(destsNear(b, 1, 1, p, 600.0) >= 2);  // 攻撃用の 1 つに加えて、見張りの 1 つ
    // 敵旗艦が視界の外へ消える。分隊も p から離しておく。
    b.tick();
    CHECK(b.warpFleet(0, Vec2{300.0, 9800.0}));
    for (int id : squadIds(b, 1, 1)) CHECK(b.warpFleet(id, Vec2{500.0 + 40.0 * id, 1500.0}));
    CHECK(!b.isVisible(1, 0));
    decide(b, r);
    CHECK(destsNear(b, 1, 1, p, 600.0) >= 1);
}

TEST(rev26_flagship_closes_to_laser_range_of_known_enemy_flagship) {
    SetupConfig sc = setupOf(0, 0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    Vec2 p{3900.0, 4300.0};
    CHECK(b.warpFleet(0, p));
    std::vector<int> s = squadIds(b, 1, 1);
    CHECK(!s.empty());
    if (s.empty()) return;
    CHECK(b.warpFleet(s.back(), Vec2{p.x, p.y - 200.0}));
    decide(b, r);
    CHECK(F(b, 1).hasDest);
    // 射程 900 の 0.9 倍 = 810 まで近づく（突っ込みはしない）。
    double d = dist(F(b, 1).dest, p);
    CHECK(d >= 700.0);
    CHECK(d <= 900.0);
}

// ---- ④ 開戦時の遠回り ----

TEST(rev26_flagship_does_not_head_straight_to_enemy_base_at_start) {
    for (int choice = 0; choice <= 2; ++choice) {
        SetupConfig sc = setupOf(choice, 0, 0);
        Battle b(toBattleConfig(sc));
        AiRunner r(sc);
        std::vector<Fleet> start = b.fleets();
        decideTimes(b, r, 2);
        for (const Fleet& f : start) {
            if (f.team == 0 && f.player == 1) continue;
            const Fleet& now = F(b, f.id);
            CHECK(now.hasDest);
            CHECK(std::fabs(now.dest.x - f.pos.x) >= 200.0);  // 1 マス以上横へずれる
            CHECK(now.dest.x >= 0.0 && now.dest.x <= b.mapW());
        }
    }
}

// ---- ⑤ ミサイル ----

TEST(rev26_missile_not_fired_at_squad_outside_flagship_view) {
    SetupConfig sc = setupOf(0, 0, 0);
    std::vector<int> t;
    Battle b = missileScene(sc, 1, 1, 700.0, true, t);  // 射程 900 内で分隊からは見えるが、旗艦の視界（最大 400）の外
    CHECK(b.isVisible(1, t[0]));
    Battle probe = b;
    CHECK(probe.fireMissile(1, t[0]));  // 撃とうと思えば撃てる
    AiRunner r(sc);
    r.update(b);
    CHECK_EQ(aliveMissiles(b), 0);
}

TEST(rev26_missile_fired_at_squad_inside_flagship_view) {
    SetupConfig sc = setupOf(0, 0, 0);
    std::vector<int> t;
    Battle b = missileScene(sc, 1, 1, 200.0, false, t);
    AiRunner r(sc);
    r.update(b);
    CHECK_EQ(aliveMissiles(b), 1);
    if (!b.missiles().empty()) CHECK_EQ(b.missiles().back().targetFleetId, t[0]);
}

TEST(rev26_missile_volley_is_limited_by_lockSquadMax) {
    SetupConfig sc = setupOf(0, 0, 0);
    for (int lock : {1, 3}) {
        std::vector<int> t;
        Battle b = missileScene(sc, lock, 5, 200.0, false, t);
        AiRunner r(sc);
        r.update(b);
        CHECK_EQ(aliveMissiles(b), lock);
    }
}

TEST(rev26_autofire_uses_own_flagship_view_only) {
    // 味方旗艦 id 0 から 700 先の敵分隊。味方の分隊が見ていても撃たず、旗艦の視界に入れば撃つ。
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.splitSquadron(1, 1));  // 敵分隊 id 2
    CHECK(b.warpFleet(2, Vec2{2500.0, 3700.0}));
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 3
    CHECK(b.warpFleet(3, Vec2{2500.0, 3800.0}));
    CHECK(b.isVisible(0, 2));
    runAutoFire(b, 0, 1);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK(b.warpFleet(0, Vec2{2500.0, 3550.0}));
    runAutoFire(b, 0, 1);
    CHECK_EQ(aliveMissiles(b), 1);
}

// ---- ⑥ 撃破された位置の警戒 ----

TEST(rev26_squad_is_sent_to_where_own_squad_was_destroyed) {
    SetupConfig sc = setupOf(0, 0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    Vec2 q{};
    CHECK(findQuietPoint(b, 1, 700.0, q));
    std::vector<int> s = squadIds(b, 1, 1);
    CHECK(!s.empty());
    if (s.empty()) return;
    int victim = s.back();
    CHECK(b.warpFleet(victim, q));
    decideTimes(b, r, 1);  // 生きている状態を覚えさせる
    kill(b, victim);
    bool sent = false;
    for (int i = 0; i < 3; ++i) {
        decide(b, r);
        sent = sent || destsNear(b, 1, 1, q, 500.0) >= 1;
        CHECK(!(F(b, 1).hasDest && dist(F(b, 1).dest, q) < 200.0));  // 旗艦はまっすぐ突っ込まない
        b.tick();
    }
    CHECK(sent);
}

TEST(rev26_allied_cpu_also_watches_where_a_friend_was_destroyed) {
    SetupConfig sc = setupOf(1, 0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 3);
    Vec2 q{};
    CHECK(findQuietPoint(b, 1, 700.0, q));
    std::vector<int> s = squadIds(b, 1, 2);
    CHECK(!s.empty());
    if (s.empty()) return;
    int victim = s.back();
    CHECK(b.warpFleet(victim, q));
    decideTimes(b, r, 1);
    kill(b, victim);
    bool sent = false;
    for (int i = 0; i < 3; ++i) {
        decide(b, r);
        sent = sent || destsNear(b, 1, 1, q, 500.0) + destsNear(b, 1, 3, q, 500.0) >= 1;
        b.tick();
    }
    CHECK(sent);
}

// ---- レーザー ----

TEST(rev26_cpu_flagship_fires_laser_at_visible_flagship_in_range) {
    SetupConfig sc = setupOf(0, 0, 0);
    Battle b(toBattleConfig(sc));
    CHECK(b.warpFleet(0, Vec2{2500.0, 1250.0}));
    AiRunner r(sc);
    r.update(b);
    CHECK_EQ(F(b, 1).beamTarget, 0);
}

// ---- ordered ----

TEST(rev26_ordered_ally_fleets_are_not_moved) {
    SetupConfig sc = setupOf(1, 0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decideTimes(b, r, 2);
    std::vector<int> s = squadIds(b, 0, 2);
    CHECK(!s.empty());
    if (s.empty()) return;
    orderMoveFor(b, std::vector<int>{1, s[0]}, Vec2{1500.0, 11000.0});
    CHECK(b.setSpeed(1, 3));
    CHECK(F(b, 1).ordered);
    CHECK(F(b, s[0]).ordered);
    Fleet flag = F(b, 1), squad = F(b, s[0]);
    decideTimes(b, r, 5);
    for (const Fleet* before : {&flag, &squad}) {
        const Fleet& now = F(b, before->id);
        CHECK(now.hasDest);
        CHECK(near(now.dest.x, before->dest.x));
        CHECK(near(now.dest.y, before->dest.y));
        CHECK_EQ(now.speedLevel, before->speedLevel);
    }
}

TEST(rev26_ordered_flagship_still_fires_laser) {
    SetupConfig sc = setupOf(1, 0, 0);
    Battle b(toBattleConfig(sc));
    CHECK(b.warpFleet(1, Vec2{4000.0, 4000.0}));
    CHECK(b.warpFleet(3, Vec2{4000.0, 3750.0}));  // 敵旗艦
    orderMoveFor(b, std::vector<int>{1}, Vec2{4000.0, 11000.0});
    Vec2 dest = F(b, 1).dest;
    AiRunner r(sc);
    r.update(b);
    CHECK_EQ(F(b, 1).beamTarget, 3);
    CHECK(near(F(b, 1).dest.x, dest.x) && near(F(b, 1).dest.y, dest.y));
}

// ---- 決定的 ----

TEST(rev26_same_initial_state_gives_same_battle) {
    SetupConfig sc = setupOf(1, 2, 3);
    Battle a(toBattleConfig(sc)), b(toBattleConfig(sc));
    AiRunner ra(sc), rb(sc);
    for (int i = 0; i < 90 * kTicksPerSec; ++i) {
        ra.update(a);
        rb.update(b);
        a.tick();
        b.tick();
        if (i % 300 == 0) CHECK(sameState(a, b));
    }
    CHECK(sameState(a, b));
}
