// P1（観測と命令の記録）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P1」。
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;

namespace {

// ---- 命令の記録 ----

struct TraceRun {
    std::vector<std::vector<double>> positions;  // tick ごとの、全艦隊の (x, y, alive)
    std::vector<AiCommand> log;
};

// 3v3・Lv4 どうし。runMatch は使わず AiRunner を自分で回す。withLog が false なら記録しない。
TraceRun runTrace(bool withLog, int ticks) {
    SetupConfig sc;
    sc.playersChoice = 1;  // 3v3
    sc.allyAi = 3;
    sc.enemyAi = 3;
    BattleConfig bc = toBattleConfig(sc);
    Battle b(bc);
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    TraceRun r;
    if (withLog) runner.setCommandLog(&r.log);
    for (int i = 0; i < ticks && b.winner() == -1; ++i) {
        runner.update(b);
        b.tick();
        std::vector<double> row;
        for (const Fleet& f : b.fleets()) {
            row.push_back(f.pos.x);
            row.push_back(f.pos.y);
            row.push_back(f.alive ? 1.0 : 0.0);
        }
        r.positions.push_back(row);
    }
    return r;
}

constexpr int kTraceTicks = 9000;  // 300 秒

const char* kindName(AiCommandKind k) {
    switch (k) {
        case AiCommandKind::Destination: return "Destination";
        case AiCommandKind::Speed: return "Speed";
        case AiCommandKind::Pace: return "Pace";
        case AiCommandKind::Follow: return "Follow";
        case AiCommandKind::Missile: return "Missile";
        case AiCommandKind::Cannon: return "Cannon";
        case AiCommandKind::Split: return "Split";
    }
    return "?";
}

}  // namespace

TEST_HEAVY(aitrace_logging_does_not_change_the_match) {
    TraceRun with = runTrace(true, kTraceTicks);
    TraceRun without = runTrace(false, kTraceTicks);
    CHECK(!without.positions.empty());
    CHECK_EQ(with.positions.size(), without.positions.size());
    CHECK(with.positions == without.positions);  // 各 tick の全艦隊の位置の列が完全に同じ
    CHECK(without.log.empty());                  // 記録しない（既定）なら何も入らない
}

TEST_HEAVY(aitrace_log_is_nonempty_and_ticks_never_decrease) {
    TraceRun r = runTrace(true, kTraceTicks);
    CHECK(!r.log.empty());
    for (size_t i = 1; i < r.log.size(); ++i) {
        if (r.log[i].tick < r.log[i - 1].tick) {
            CHECK_EQ(r.log[i].tick >= r.log[i - 1].tick, true);
            break;
        }
    }
    for (const AiCommand& c : r.log) {
        CHECK(c.tick >= 0 && c.tick <= kTraceTicks);
        CHECK(c.team == 0 || c.team == 1);
        CHECK(c.player >= 1 && c.player <= 3);
        CHECK(c.fleetId >= 0);
    }
}

TEST_HEAVY(aitrace_all_seven_kinds_appear) {
    TraceRun r = runTrace(true, kTraceTicks);
    const AiCommandKind kinds[] = {AiCommandKind::Destination, AiCommandKind::Speed,   AiCommandKind::Pace, AiCommandKind::Follow,
                                   AiCommandKind::Missile,     AiCommandKind::Cannon, AiCommandKind::Split};
    for (AiCommandKind k : kinds) {
        int n = 0;
        for (const AiCommand& c : r.log)
            if (c.kind == k) ++n;
        if (n == 0) std::cerr << "  (出なかった種: " << kindName(k) << ")\n";
        CHECK(n > 0);
    }
}

TEST_HEAVY(aitrace_command_arguments_follow_the_table) {
    TraceRun r = runTrace(true, kTraceTicks);
    SetupConfig sc;
    sc.playersChoice = 1;
    const double w = mapWidthFor(3), h = mapHeightFor(3);
    for (const AiCommand& c : r.log) {
        switch (c.kind) {
            case AiCommandKind::Destination:
                CHECK(c.x >= 0.0 && c.x <= w);
                CHECK(c.y >= 0.0 && c.y <= h);
                CHECK_EQ(c.arg, 0);
                break;
            case AiCommandKind::Speed:
                CHECK(c.arg >= 0 && c.arg <= kMaxSpeed);
                CHECK(c.x == 0.0 && c.y == 0.0);
                break;
            case AiCommandKind::Pace:
                CHECK(c.value >= 0.0 && c.value <= 1.0);
                CHECK_EQ(c.arg, 0);
                break;
            case AiCommandKind::Follow:
            case AiCommandKind::Cannon:
                CHECK(c.arg >= 0);
                CHECK(c.x == 0.0 && c.y == 0.0);
                break;
            case AiCommandKind::Missile:
            case AiCommandKind::Split:
                CHECK(c.arg >= 1);
                CHECK(c.x == 0.0 && c.y == 0.0);
                break;
        }
        if (c.kind != AiCommandKind::Pace) CHECK(c.value == 0.0);
    }
}

// ---- 観測 ----

namespace {

struct Scene {
    Battle b;
    int allyFlag = -1, enemyFlag = -1;
    explicit Scene(const BattleConfig& c) : b(c) {
        for (const Fleet& f : b.fleets()) {
            if (f.index != 1) continue;
            (f.team == 0 ? allyFlag : enemyFlag) = f.id;
        }
    }
    int split(int flag, Vec2 pos) {
        CHECK(b.splitSquadron(flag, 1));
        int id = b.fleets().back().id;
        b.warpFleet(id, pos);
        return id;
    }
};

BattleConfig obsConfig() {
    BattleConfig c = simtest::makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune.fleetSearchRadius = 300;
    c.tune.squadSearchRadius = 300;
    return c;
}

const Vec2 kAlly{2000.0, 5000.0};

// 味方旗艦 kAlly、味方分隊 3 隻（距離 30・60・100）、敵: 分隊 150・分隊 200・旗艦 250（すべて 300 未満で見える）、遠い敵分隊 1 隻（見えない）。
struct Standard {
    Scene s;
    int sq[3] = {-1, -1, -1};
    int eNear = -1, eMid = -1, eFar = -1;
    Standard() : s(obsConfig()) {
        s.b.warpFleet(s.allyFlag, kAlly);
        sq[0] = s.split(s.allyFlag, Vec2{kAlly.x + 100, kAlly.y});  // 100（先に出して、近い順と出した順が違うようにする）
        sq[1] = s.split(s.allyFlag, Vec2{kAlly.x, kAlly.y + 30});   // 30
        sq[2] = s.split(s.allyFlag, Vec2{kAlly.x - 60, kAlly.y});   // 60
        s.b.warpFleet(s.enemyFlag, Vec2{kAlly.x, kAlly.y - 250});
        eNear = s.split(s.enemyFlag, Vec2{kAlly.x - 150, kAlly.y});
        eMid = s.split(s.enemyFlag, Vec2{kAlly.x, kAlly.y - 200});
        eFar = s.split(s.enemyFlag, Vec2{4500.0, 9500.0});
    }
};

}  // namespace

TEST(aitrace_observe_length_and_determinism) {
    Standard st;
    for (int team = 0; team < 2; ++team) {
        std::vector<double> a = observe(st.s.b, team, 1);
        std::vector<double> b2 = observe(st.s.b, team, 1);
        CHECK_EQ(static_cast<int>(a.size()), kObservationSize);
        CHECK_EQ(kObservationSize, 4 + 3 * kObsSquads + 3 * kObsEnemies);
        CHECK(a == b2);
    }
    // tick を進めても、長さは変わらない
    for (int i = 0; i < 60; ++i) st.s.b.tick();
    CHECK_EQ(static_cast<int>(observe(st.s.b, 0, 1).size()), kObservationSize);
    // 観測は Battle を変えない
    std::vector<double> before = observe(st.s.b, 0, 1);
    int t = st.s.b.tickCount();
    observe(st.s.b, 0, 1);
    CHECK_EQ(st.s.b.tickCount(), t);
    CHECK(observe(st.s.b, 0, 1) == before);
}

TEST(aitrace_observe_header_values) {
    Standard st;
    st.s.b.tick();
    st.s.b.tick();
    const Battle& b = st.s.b;
    std::vector<double> o = observe(b, 0, 1);
    const Fleet& f = simtest::F(b, st.s.allyFlag);
    CHECK(simtest::near(o[0], static_cast<double>(b.tickCount()) / (kTimeLimitSeconds * kTicksPerSec), 1e-9));
    CHECK(simtest::near(o[1], f.pos.x / b.mapW(), 1e-9));
    CHECK(simtest::near(o[2], f.pos.y / b.mapH(), 1e-9));
    CHECK(simtest::near(o[3], static_cast<double>(f.torpidLeft) / b.tune().torpidCount, 1e-9));
    CHECK(o[3] > 0.0);
}

TEST(aitrace_observe_torpid_zero_count_gives_zero) {
    BattleConfig c = obsConfig();
    c.tune.torpidCount = 0;
    Scene s(c);
    CHECK(simtest::near(observe(s.b, 0, 1)[3], 0.0));
}

TEST(aitrace_observe_squads_sorted_by_distance_and_zero_padded) {
    Standard st;
    const Battle& b = st.s.b;
    std::vector<double> o = observe(b, 0, 1);
    const Vec2 fp = simtest::F(b, st.s.allyFlag).pos;
    // 近い順: sq[1]（30）, sq[2]（60）, sq[0]（100）
    const int order[3] = {st.sq[1], st.sq[2], st.sq[0]};
    for (int i = 0; i < 3; ++i) {
        const Fleet& q = simtest::F(b, order[i]);
        CHECK(simtest::near(o[4 + 3 * i], (q.pos.x - fp.x) / b.mapW(), 1e-9));
        CHECK(simtest::near(o[4 + 3 * i + 1], (q.pos.y - fp.y) / b.mapH(), 1e-9));
        CHECK(simtest::near(o[4 + 3 * i + 2], 1.0));
    }
    for (int i = 3 * 3; i < 3 * kObsSquads; ++i) CHECK(simtest::near(o[4 + i], 0.0));
}

TEST(aitrace_observe_squads_capped_at_19) {
    Scene s(obsConfig());
    s.b.warpFleet(s.allyFlag, kAlly);
    int made = 0;
    for (int i = 0; i < 25; ++i) {
        if (!s.b.splitSquadron(s.allyFlag, 1)) break;
        ++made;
    }
    int alive = simtest::aliveFleets(s.b, 0, 1) - 1;
    CHECK(alive >= 1);
    std::vector<double> o = observe(s.b, 0, 1);
    int slots = 0;
    for (int i = 0; i < kObsSquads; ++i)
        if (o[4 + 3 * i + 2] == 1.0) ++slots;
    CHECK_EQ(slots, std::min(alive, kObsSquads));
}

TEST(aitrace_observe_enemies_visible_only_sorted_with_kind) {
    Standard st;
    const Battle& b = st.s.b;
    CHECK(b.isVisible(0, st.eNear) && b.isVisible(0, st.eMid) && b.isVisible(0, st.s.enemyFlag));
    CHECK(!b.isVisible(0, st.eFar));
    std::vector<double> o = observe(b, 0, 1);
    const Vec2 fp = simtest::F(b, st.s.allyFlag).pos;
    const int order[3] = {st.eNear, st.eMid, st.s.enemyFlag};  // 150, 200, 250
    const double kind[3] = {0.5, 0.5, 1.0};
    const int base = 4 + 3 * kObsSquads;
    for (int i = 0; i < 3; ++i) {
        const Fleet& e = simtest::F(b, order[i]);
        CHECK(simtest::near(o[base + 3 * i], (e.pos.x - fp.x) / b.mapW(), 1e-9));
        CHECK(simtest::near(o[base + 3 * i + 1], (e.pos.y - fp.y) / b.mapH(), 1e-9));
        CHECK(simtest::near(o[base + 3 * i + 2], kind[i]));
    }
    for (int i = 3 * 3; i < 3 * kObsEnemies; ++i) CHECK(simtest::near(o[base + i], 0.0));
}

TEST(aitrace_observe_equal_distance_ties_break_by_id) {
    Scene s(obsConfig());
    s.b.warpFleet(s.allyFlag, kAlly);
    s.b.warpFleet(s.enemyFlag, Vec2{4500.0, 9500.0});
    int a = s.split(s.enemyFlag, Vec2{kAlly.x + 100, kAlly.y});
    int c = s.split(s.enemyFlag, Vec2{kAlly.x - 100, kAlly.y});
    CHECK(a < c);
    std::vector<double> o = observe(s.b, 0, 1);
    const int base = 4 + 3 * kObsSquads;
    CHECK(o[base] > 0.0);  // id の小さい a（右）が先
    CHECK(o[base + 3] < 0.0);
    // 味方の分隊でも同様
    int p = s.split(s.allyFlag, Vec2{kAlly.x + 50, kAlly.y});
    int q = s.split(s.allyFlag, Vec2{kAlly.x - 50, kAlly.y});
    CHECK(p < q);
    std::vector<double> o2 = observe(s.b, 0, 1);
    CHECK(o2[4] > 0.0);
    CHECK(o2[4 + 3] < 0.0);
}

TEST(aitrace_observe_enemies_capped_at_20) {
    Scene s(obsConfig());
    s.b.warpFleet(s.allyFlag, kAlly);
    s.b.warpFleet(s.enemyFlag, Vec2{kAlly.x, kAlly.y - 250});
    for (int i = 0; i < 25; ++i)
        if (!s.b.splitSquadron(s.enemyFlag, 1)) break;
    int vis = 0;
    for (const Fleet& f : s.b.fleets()) {
        if (!f.alive || f.team != 1) continue;
        if (f.index != 1) s.b.warpFleet(f.id, Vec2{kAlly.x + 10.0 * f.id, kAlly.y + 100});
        if (s.b.isVisible(0, f.id)) ++vis;
    }
    std::vector<double> o = observe(s.b, 0, 1);
    int slots = 0;
    for (int i = 0; i < kObsEnemies; ++i)
        if (o[4 + 3 * kObsSquads + 3 * i + 2] != 0.0) ++slots;
    CHECK_EQ(slots, std::min(vis, kObsEnemies));
}

TEST(aitrace_observe_ignores_invisible_enemy_position) {
    Standard st;
    CHECK(!st.s.b.isVisible(0, st.eFar));
    std::vector<double> before = observe(st.s.b, 0, 1);
    st.s.b.warpFleet(st.eFar, Vec2{4000.0, 9000.0});
    CHECK(!st.s.b.isVisible(0, st.eFar));
    CHECK(observe(st.s.b, 0, 1) == before);
    // 遠い敵が 1 隻増えても変わらない
    st.s.split(st.s.enemyFlag, Vec2{100.0, 9800.0});
    CHECK(observe(st.s.b, 0, 1) == before);
}

TEST(aitrace_observe_changes_when_visible_enemy_moves) {
    Standard st;
    std::vector<double> before = observe(st.s.b, 0, 1);
    st.s.b.warpFleet(st.eNear, Vec2{st.s.b.fleets()[static_cast<size_t>(st.eNear)].pos.x, kAlly.y + 120});
    CHECK(st.s.b.isVisible(0, st.eNear));
    CHECK(observe(st.s.b, 0, 1) != before);
}

TEST(aitrace_observe_enemy_entering_sight_appears) {
    Standard st;
    std::vector<double> before = observe(st.s.b, 0, 1);
    st.s.b.warpFleet(st.eFar, Vec2{kAlly.x + 200, kAlly.y + 100});
    CHECK(st.s.b.isVisible(0, st.eFar));
    CHECK(observe(st.s.b, 0, 1) != before);
}

// 旗艦が沈んだ player（3v3 の team 0 の player 2）。スナップショットで alive=false・ships=0 にして作る。
TEST(aitrace_observe_dead_flagship_player_is_all_zero_except_tick) {
    BattleConfig c = simtest::makeConfig(3, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    Battle b0(c);
    BattleSnapshot snap = b0.snapshot();
    int dead = -1;
    for (const Fleet& f : snap.fleets)
        if (f.team == 0 && f.player == 2 && f.index == 1) dead = f.id;
    CHECK(dead >= 0);
    snap.fleets[static_cast<size_t>(dead)].alive = false;
    snap.fleets[static_cast<size_t>(dead)].ships = 0;
    snap.tickCount = 90;
    Battle b(c);
    CHECK(Battle::fromSnapshot(snap, b));
    CHECK(!simtest::F(b, dead).alive);
    // 同じ player の生きている分隊と、見えている敵がいても 0（旗艦が無いので基準が無い）
    Vec2 p = simtest::F(b, dead).pos;
    int foe = -1;
    for (const Fleet& f : b.fleets())
        if (f.team == 1 && f.player == 2 && f.index == 1) foe = f.id;
    CHECK(foe >= 0);
    CHECK(b.warpFleet(foe, Vec2{p.x + 100, p.y}));
    std::vector<double> o = observe(b, 0, 2);
    CHECK_EQ(static_cast<int>(o.size()), kObservationSize);
    CHECK(simtest::near(o[0], 90.0 / (kTimeLimitSeconds * kTicksPerSec), 1e-9));
    for (size_t i = 1; i < o.size(); ++i) CHECK(o[i] == 0.0);
    // 同じチームの生きている player の観測は 0 ではない
    std::vector<double> o1 = observe(b, 0, 1);
    CHECK(o1[1] > 0.0);
}
