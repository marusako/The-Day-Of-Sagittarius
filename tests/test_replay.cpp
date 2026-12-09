// 段階 154: リプレイ保存の core（core/replay.h）と LockstepSession::history()。
// 受け入れ条件（docs/plans/74-end-dialog-rematch-replay.md「段階 154 / テスト（core）」1〜4）を、公開の形だけで確かめる。
// 条件 5（既存のテスト全部が通る）は、全テストを走らせて確かめる。
#include <string>
#include <vector>
#include "core/command.h"
#include "core/lockstep.h"
#include "core/replay.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

Command mk(CommandType t, std::vector<int> ids) {
    Command c;
    c.type = t;
    c.ids = std::move(ids);
    return c;
}

// Command の全項目を直接比べる
bool sameCmd(const Command& a, const Command& b) {
    return a.type == b.type && a.ids == b.ids && a.dest.x == b.dest.x && a.dest.y == b.dest.y && a.value == b.value &&
           a.locked == b.locked;
}

bool sameOps(const std::vector<ReplayOp>& a, const std::vector<ReplayOp>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].tick != b[i].tick || a[i].team != b[i].team || !sameCmd(a[i].cmd, b[i].cmd)) return false;
    return true;
}

bool sameConfig(const BattleConfig& a, const BattleConfig& b) {
    if (a.playersPerTeam != b.playersPerTeam) return false;
    for (int i = 0; i < 2; ++i)
        if (a.allocation[i].speed != b.allocation[i].speed || a.allocation[i].defense != b.allocation[i].defense ||
            a.allocation[i].attack != b.allocation[i].attack)
            return false;
    return a.tune.laserMultiplier == b.tune.laserMultiplier && a.tune.laserRange == b.tune.laserRange &&
           a.tune.missileRange == b.tune.missileRange && a.tune.torpidCount == b.tune.torpidCount &&
           a.tune.missileSpeed == b.tune.missileSpeed && a.tune.fleetCircleRadius == b.tune.fleetCircleRadius &&
           a.tune.fleetSearchRadius == b.tune.fleetSearchRadius && a.tune.squadSearchRadius == b.tune.squadSearchRadius &&
           a.tune.lockSquadMax == b.tune.lockSquadMax && a.tune.squadSpeed == b.tune.squadSpeed && a.mapWidth == b.mapWidth &&
           a.mapHeight == b.mapHeight && a.startSpeed == b.startSpeed;
}

bool sameSetup(const SetupConfig& a, const SetupConfig& b) {
    return a.playersChoice == b.playersChoice && a.allyAi == b.allyAi && a.enemyAi == b.enemyAi &&
           a.allocation.speed == b.allocation.speed && a.allocation.defense == b.allocation.defense &&
           a.allocation.attack == b.allocation.attack;
}

bool sameData(const ReplayData& a, const ReplayData& b) {
    if (a.simVersion != b.simVersion || a.appVersion != b.appVersion || a.online != b.online || a.humanTeam != b.humanTeam ||
        a.winner != b.winner || a.ticks != b.ticks)
        return false;
    if (!sameConfig(a.config, b.config) || !sameSetup(a.setup, b.setup) || !sameOps(a.ops, b.ops)) return false;
    if (a.control.size() != b.control.size() || a.checks.size() != b.checks.size()) return false;
    for (size_t i = 0; i < a.control.size(); ++i)
        if (a.control[i].tick != b.control[i].tick || a.control[i].players != b.control[i].players) return false;
    for (size_t i = 0; i < a.checks.size(); ++i)
        if (a.checks[i].tick != b.checks[i].tick || a.checks[i].sum != b.checks[i].sum) return false;
    return true;
}

// 既定値でない値を全項目に入れた BattleConfig
BattleConfig filledConfig() {
    BattleConfig c;
    c.playersPerTeam = 3;
    c.allocation[0] = StatusAllocation{40, 30, 30};
    c.allocation[1] = StatusAllocation{10, 20, 70};
    c.tune.laserMultiplier = 7;
    c.tune.laserRange = 1234;
    c.tune.missileRange = 321;
    c.tune.torpidCount = 5;
    c.tune.missileSpeed = 222;
    c.tune.fleetCircleRadius = 111;
    c.tune.fleetSearchRadius = 333;
    c.tune.squadSearchRadius = 444;
    c.tune.lockSquadMax = 3;
    c.tune.squadSpeed = 8;
    c.mapWidth = 5000.5;
    c.mapHeight = 10000.25;
    c.startSpeed = 2;
    return c;
}

SetupConfig filledSetup() {
    SetupConfig s;
    s.playersChoice = 1;
    s.allyAi = 2;
    s.enemyAi = 4;
    s.allocation = {20, 30, 50};
    return s;
}

ReplayData filledData() {
    ReplayData d;
    d.simVersion = kSimVersion;
    d.appVersion = "0.6.2";
    d.online = true;
    d.humanTeam = 1;
    d.config = filledConfig();
    d.setup = filledSetup();
    Command m = mk(CommandType::Move, {0, 2, 5});
    m.dest = Vec2{2000.125, -3600.3};  // 2 進で割り切れない値・負の値
    m.value = 3;
    d.ops.push_back({0, 0, m});
    Command l = mk(CommandType::Laser, {1});
    l.locked = {4, 7};
    d.ops.push_back({30, 1, l});
    d.ops.push_back({30, 0, mk(CommandType::ToggleGather, {0})});
    Command sp = mk(CommandType::Split, {2});
    sp.value = -1;
    sp.dest = Vec2{1e-9, 1e12};
    d.ops.push_back({600, 1, sp});
    d.control.push_back({0, {0, 1}});
    d.control.push_back({300, {1}});
    d.control.push_back({900, {}});
    d.checks.push_back({300, 0xFFFFFFFFFFFFFFFFull});
    d.checks.push_back({600, 0x0123456789ABCDEFull});
    d.winner = 1;
    d.ticks = 1234;
    return d;
}

// 呼び出し前と同じ値のままか調べるための見本（全項目が既定値と違う）
ReplayData sentinel() {
    ReplayData d = filledData();
    d.appVersion = "sentinel";
    d.winner = 0;
    d.ticks = 777;
    d.ops.clear();
    return d;
}

// 壊れた入力は false で、out が変わらない
bool rejects(const std::string& text) {
    ReplayData out = sentinel();
    const ReplayData before = sentinel();
    std::string err;
    const bool ok = parseReplay(text, out, &err);
    return !ok && sameData(out, before);
}

std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> v;
    std::string cur;
    for (char ch : s) {
        if (ch == '\n') {
            v.push_back(cur);
            cur.clear();
        } else {
            cur += ch;
        }
    }
    if (!cur.empty()) v.push_back(cur);
    return v;
}

std::string joinLines(const std::vector<std::string>& v, size_t n) {
    std::string r;
    for (size_t i = 0; i < n && i < v.size(); ++i) r += v[i] + "\n";
    return r;
}

// ---- LockstepSession 用（test_lockstep.cpp と同じ作り）----
Battle scene() {
    Battle b(fastConfig());
    b.splitSquadron(0, 2);
    b.splitSquadron(1, 1);
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    return b;
}

struct Pair {
    Battle a, b;
    MemoryLink link;
    LockstepSession s0, s1;
    int queuedAt[2] = {-1, -1};
    Pair(const Battle& x, const Battle& y) : a(x), b(y), link(), s0(a, 0, link.a()), s1(b, 1, link.b()) {}
    Pair(const Pair&) = delete;
    Pair& operator=(const Pair&) = delete;
    LockstepSession& sess(int team) { return team == 0 ? s0 : s1; }
    template <class Script>
    void run(int target, Script script) {
        for (int guard = 0; guard < target * 4 + 50; ++guard) {
            if (s0.turn() >= target && s1.turn() >= target) break;
            for (int team = 0; team < 2; ++team) {
                LockstepSession& s = sess(team);
                if (s.turn() >= target) continue;
                if (queuedAt[team] != s.turn()) {
                    queuedAt[team] = s.turn();
                    for (const Command& c : script(team, s.turn())) s.queue(c);
                }
                s.update();
            }
        }
    }
};

// 両チームがコマンドを出すスクリプト（ターン 0〜299 のうち、team 0 は 9 個、team 1 は 6 個）
std::vector<Command> script(int team, int t) {
    std::vector<Command> v;
    if (team == 0) {
        if (t == 3) {
            Command c = mk(CommandType::Move, {0, 2});
            c.dest = Vec2{2000.0, 3600.0};
            v.push_back(c);
        }
        if (t == 5) {
            Command c = mk(CommandType::Speed, {0, 2, 3});
            c.value = 3;
            v.push_back(c);
        }
        if (t == 20) {
            Command c = mk(CommandType::Split, {0});
            c.value = 2;
            v.push_back(c);
        }
        if (t == 40) {
            Command c = mk(CommandType::Torpid, {0});
            c.locked = {1};
            v.push_back(c);
        }
        if (t == 60) {
            Command c = mk(CommandType::Laser, {0});
            c.locked = {1};
            v.push_back(c);
        }
        if (t == 100) v.push_back(mk(CommandType::Gather, {0}));
        if (t == 150) v.push_back(mk(CommandType::ToggleGather, {0}));
        if (t == 200) v.push_back(mk(CommandType::ToggleGather, {0}));
        if (t == 250) v.push_back(mk(CommandType::StopCannon, {0}));
    } else {
        if (t == 4) {
            Command c = mk(CommandType::Move, {1, 4});
            c.dest = Vec2{3000.0, 2500.0};
            v.push_back(c);
        }
        if (t == 30) {
            Command c = mk(CommandType::Speed, {1});
            c.value = 2;
            v.push_back(c);
        }
        if (t == 80) {
            Command c = mk(CommandType::Torpid, {1});
            c.locked = {0};
            v.push_back(c);
        }
        if (t == 120) v.push_back(mk(CommandType::Gather, {1}));
        if (t == 140) {
            Command c = mk(CommandType::Split, {1});
            c.value = 1;
            v.push_back(c);
        }
        if (t == 220) {
            Command c = mk(CommandType::Move, {1});
            c.dest = Vec2{2000.0, 2000.0};
            v.push_back(c);
        }
    }
    return v;
}

}  // namespace

// ================= 条件 1: 往復 =================
TEST(replay_roundtrip_restores_every_field) {
    const ReplayData d = filledData();
    const std::string text = serializeReplay(d);
    CHECK(text.rfind("TDOS-REPLAY 1", 0) == 0);
    ReplayData out = sentinel();
    std::string err;
    CHECK(parseReplay(text, out, &err));
    CHECK(sameData(d, out));
    // 比較が空振りでない: 見本とは違う
    CHECK(!sameData(d, sentinel()));
    CHECK_EQ(out.ops.size(), static_cast<size_t>(4));
    CHECK_EQ(out.control.size(), static_cast<size_t>(3));
    CHECK_EQ(out.checks.size(), static_cast<size_t>(2));
}

TEST(replay_roundtrip_keeps_exact_doubles_and_u64) {
    ReplayData d = filledData();
    ReplayData out;
    CHECK(parseReplay(serializeReplay(d), out, nullptr));
    CHECK(out.ops[0].cmd.dest.x == 2000.125);
    CHECK(out.ops[0].cmd.dest.y == -3600.3);
    CHECK(out.ops[3].cmd.dest.x == 1e-9);
    CHECK(out.config.mapWidth == 5000.5);
    CHECK(out.checks[0].sum == 0xFFFFFFFFFFFFFFFFull);
    CHECK(out.checks[1].sum == 0x0123456789ABCDEFull);
}

TEST(replay_roundtrip_with_empty_ops) {
    ReplayData d = filledData();
    d.ops.clear();
    ReplayData out = sentinel();
    CHECK(parseReplay(serializeReplay(d), out, nullptr));
    CHECK(sameData(d, out));
    CHECK(out.ops.empty());
    // 何も入れていない既定値でも往復できる
    ReplayData e;
    ReplayData out2 = sentinel();
    CHECK(parseReplay(serializeReplay(e), out2, nullptr));
    CHECK(sameData(e, out2));
}

TEST(replay_serialize_is_deterministic_and_reserializes_identically) {
    const ReplayData d = filledData();
    const std::string a = serializeReplay(d);
    CHECK_EQ(a, serializeReplay(d));
    ReplayData out;
    CHECK(parseReplay(a, out, nullptr));
    CHECK_EQ(a, serializeReplay(out));
}

TEST(replay_roundtrip_with_offline_flags) {
    ReplayData d = filledData();
    d.online = false;
    d.humanTeam = 0;
    d.winner = -1;
    d.ticks = 0;
    ReplayData out = sentinel();
    CHECK(parseReplay(serializeReplay(d), out, nullptr));
    CHECK(sameData(d, out));
}

// ================= 条件 2: 壊れた入力 =================
TEST(replay_parse_rejects_wrong_header_and_empty) {
    const std::string good = serializeReplay(filledData());
    CHECK(rejects(""));
    CHECK(rejects("\n"));
    const size_t nl = good.find('\n');
    CHECK(nl != std::string::npos);
    CHECK(rejects("TDOS-REPLAY 2" + good.substr(nl)));
    CHECK(rejects("NOT-A-REPLAY 1" + good.substr(nl)));
    CHECK(rejects(good.substr(nl + 1)));  // 先頭行が無い
    CHECK(rejects("TDOS-REPLAY 1\n"));    // 先頭行だけ（項目が無い）
    CHECK(rejects("hello world"));
}

TEST(replay_parse_rejects_truncated_or_garbled_body) {
    const std::string good = serializeReplay(filledData());
    const std::vector<std::string> lines = splitLines(good);
    CHECK(lines.size() >= 5);
    // 末尾の行を 1 つ欠く / 半分だけ
    CHECK(rejects(joinLines(lines, lines.size() - 1)));
    CHECK(rejects(joinLines(lines, lines.size() / 2)));
    // 先頭行のあとを意味のない行に替える（型が不正）
    std::string garbage = lines[0] + "\n";
    for (size_t i = 1; i < lines.size(); ++i) garbage += "garbage\n";
    CHECK(rejects(garbage));
}

TEST(replay_parse_rejects_negative_ticks) {
    {
        ReplayData d = filledData();
        d.ops[1].tick = -1;
        CHECK(rejects(serializeReplay(d)));
    }
    {
        ReplayData d = filledData();
        d.control[0].tick = -5;
        CHECK(rejects(serializeReplay(d)));
    }
    {
        ReplayData d = filledData();
        d.checks[0].tick = -300;
        CHECK(rejects(serializeReplay(d)));
    }
    {
        ReplayData d = filledData();
        d.ticks = -1;
        CHECK(rejects(serializeReplay(d)));
    }
    // 対照: 負でなければ通る
    ReplayData ok;
    CHECK(parseReplay(serializeReplay(filledData()), ok, nullptr));
}

TEST(replay_parse_allows_bom_and_crlf) {
    const ReplayData d = filledData();
    const std::string good = serializeReplay(d);
    std::string crlf;
    for (char ch : good) {
        if (ch == '\n') crlf += '\r';
        crlf += ch;
    }
    ReplayData out = sentinel();
    CHECK(parseReplay(crlf, out, nullptr));
    CHECK(sameData(d, out));
    const std::string bom = "\xEF\xBB\xBF";
    ReplayData out2 = sentinel();
    CHECK(parseReplay(bom + good, out2, nullptr));
    CHECK(sameData(d, out2));
    ReplayData out3 = sentinel();
    CHECK(parseReplay(bom + crlf, out3, nullptr));
    CHECK(sameData(d, out3));
}

TEST(replay_parse_error_message_is_filled_on_failure) {
    ReplayData out;
    std::string err;
    CHECK(!parseReplay("", out, &err));
    CHECK(!err.empty());
}

// ================= 条件 3: ReplayRecorder =================
TEST(recorder_begin_stores_the_settings) {
    ReplayRecorder r;
    r.begin(filledConfig(), filledSetup(), true, 1, "0.6.2");
    const ReplayData& d = r.data();
    CHECK(sameConfig(d.config, filledConfig()));
    CHECK(sameSetup(d.setup, filledSetup()));
    CHECK(d.online);
    CHECK_EQ(d.humanTeam, 1);
    CHECK_EQ(d.appVersion, std::string("0.6.2"));
    CHECK_EQ(d.simVersion, kSimVersion);
    CHECK(d.ops.empty());
    CHECK(!r.tainted());
}

TEST(recorder_addOp_and_addCheck_append_in_order) {
    ReplayRecorder r;
    r.begin(filledConfig(), filledSetup(), false, 0, "0.6.2");
    Command m = mk(CommandType::Move, {0});
    m.dest = Vec2{10.5, 20.25};
    r.addOp(0, 0, m);
    r.addOp(30, 0, mk(CommandType::Gather, {0}));
    r.addCheck(300, 99);
    r.addCheck(600, 100);
    CHECK_EQ(r.data().ops.size(), static_cast<size_t>(2));
    CHECK_EQ(r.data().ops[0].tick, 0);
    CHECK_EQ(r.data().ops[1].tick, 30);
    CHECK(sameCmd(r.data().ops[0].cmd, m));
    CHECK(r.data().ops[1].cmd.type == CommandType::Gather);
    CHECK_EQ(r.data().checks.size(), static_cast<size_t>(2));
    CHECK_EQ(r.data().checks[0].tick, 300);
    CHECK(r.data().checks[1].sum == 100ull);
}

TEST(recorder_setControl_skips_the_same_value_as_before) {
    ReplayRecorder r;
    r.begin(filledConfig(), filledSetup(), false, 0, "0.6.2");
    r.setControl(0, {0, 1});
    CHECK_EQ(r.data().control.size(), static_cast<size_t>(1));
    r.setControl(30, {0, 1});  // 前回と同じ
    r.setControl(60, {0, 1});
    CHECK_EQ(r.data().control.size(), static_cast<size_t>(1));
    r.setControl(90, {1});  // 変わった
    CHECK_EQ(r.data().control.size(), static_cast<size_t>(2));
    CHECK_EQ(r.data().control[1].tick, 90);
    CHECK(r.data().control[1].players == std::vector<int>{1});
    r.setControl(120, {1});
    CHECK_EQ(r.data().control.size(), static_cast<size_t>(2));
    r.setControl(150, {0, 1});  // 元の値に戻った（直前とは違う）ので記録する
    CHECK_EQ(r.data().control.size(), static_cast<size_t>(3));
    CHECK_EQ(r.data().control[0].tick, 0);
}

TEST(recorder_markTainted_sets_tainted) {
    ReplayRecorder r;
    r.begin(filledConfig(), filledSetup(), false, 0, "0.6.2");
    CHECK(!r.tainted());
    r.markTainted();
    CHECK(r.tainted());
    r.markTainted();
    CHECK(r.tainted());
}

TEST(recorder_finish_stores_winner_and_ticks) {
    ReplayRecorder r;
    r.begin(filledConfig(), filledSetup(), false, 0, "0.6.2");
    r.finish(1, 4321);
    CHECK_EQ(r.data().winner, 1);
    CHECK_EQ(r.data().ticks, 4321);
    ReplayRecorder q;
    q.begin(filledConfig(), filledSetup(), false, 0, "0.6.2");
    CHECK_EQ(q.data().winner, -1);  // 決着前は -1
    q.finish(-1, 10);
    CHECK_EQ(q.data().winner, -1);
    CHECK_EQ(q.data().ticks, 10);
}

TEST(recorder_data_roundtrips_through_serialize) {
    ReplayRecorder r;
    r.begin(filledConfig(), filledSetup(), true, 1, "0.6.2");
    r.addOp(0, 1, mk(CommandType::Gather, {1}));
    r.setControl(0, {1});
    r.addCheck(300, 42);
    r.finish(0, 900);
    ReplayData out;
    CHECK(parseReplay(serializeReplay(r.data()), out, nullptr));
    CHECK(sameData(r.data(), out));
}

// ================= 条件 4: LockstepSession::history() =================
TEST(lockstep_history_is_empty_without_commands) {
    Pair p(scene(), scene());
    p.run(20, [](int, int) { return std::vector<Command>{}; });
    CHECK(p.s0.history().empty());
    CHECK(p.s1.history().empty());
}

TEST(lockstep_history_is_identical_on_both_sides_after_300_turns) {
    Pair p(scene(), scene());
    p.run(300, script);
    CHECK_EQ(p.s0.turn(), 300);
    CHECK_EQ(p.s1.turn(), 300);
    const std::vector<ReplayOp>& h0 = p.s0.history();
    const std::vector<ReplayOp>& h1 = p.s1.history();
    CHECK(!h0.empty());
    CHECK(sameOps(h0, h1));
    // 出したコマンドがすべて入っている（team 0 が 9 個、team 1 が 6 個）
    CHECK_EQ(h0.size(), static_cast<size_t>(15));
    // 比べる元が両側とも空振りでない: team ごとの列は script の出した順
    for (int team = 0; team < 2; ++team) {
        std::vector<Command> expected;
        for (int t = 0; t < 300; ++t)
            for (const Command& c : script(team, t)) expected.push_back(c);
        std::vector<Command> got;
        for (const ReplayOp& op : h0)
            if (op.team == team) got.push_back(op.cmd);
        CHECK_EQ(got.size(), expected.size());
        if (got.size() == expected.size())
            for (size_t i = 0; i < got.size(); ++i) CHECK(sameCmd(got[i], expected[i]));
    }
}

TEST(lockstep_history_ticks_are_turn_starts_in_order_and_team0_before_team1) {
    Pair p(scene(), scene());
    // 同じターンに両チームが出す（team 0 → 1 の順になる）
    p.run(60, [](int team, int t) {
        std::vector<Command> v;
        if (t == 10 || t == 30) v.push_back(mk(CommandType::Gather, {team == 0 ? 0 : 1}));
        return v;
    });
    const std::vector<ReplayOp>& h = p.s0.history();
    CHECK_EQ(h.size(), static_cast<size_t>(4));
    if (h.size() != 4) return;
    for (size_t i = 0; i < h.size(); ++i) {
        CHECK_EQ(h[i].tick % kTurnTicks, 0);
        CHECK(h[i].tick >= 10 * kTurnTicks);
        if (i > 0) CHECK(h[i].tick >= h[i - 1].tick);
    }
    CHECK_EQ(h[0].tick, h[1].tick);
    CHECK_EQ(h[0].team, 0);
    CHECK_EQ(h[1].team, 1);
    CHECK_EQ(h[2].tick, h[3].tick);
    CHECK_EQ(h[2].team, 0);
    CHECK_EQ(h[3].team, 1);
    CHECK(h[2].tick > h[1].tick);
    CHECK(sameOps(h, p.s1.history()));
}

TEST(lockstep_history_does_not_break_sync_or_checksum) {
    Pair p(scene(), scene());
    p.run(300, script);
    CHECK(!p.s0.desynced());
    CHECK(!p.s1.desynced());
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
    CHECK_EQ(p.a.tickCount(), 300 * kTurnTicks);
    CHECK_EQ(p.b.tickCount(), 300 * kTurnTicks);
    CHECK(battleChecksum(p.a) == battleChecksum(p.b));
    // history() を何度呼んでも、状態は変わらない
    (void)p.s0.history();
    (void)p.s1.history();
    CHECK(battleChecksum(p.a) == battleChecksum(p.b));
}

TEST(lockstep_history_roundtrips_through_replay_serialize) {
    Pair p(scene(), scene());
    p.run(300, script);
    ReplayData d;
    d.ops = p.s0.history();
    d.ticks = p.a.tickCount();
    ReplayData out;
    CHECK(parseReplay(serializeReplay(d), out, nullptr));
    CHECK(sameOps(out.ops, p.s1.history()));
}
