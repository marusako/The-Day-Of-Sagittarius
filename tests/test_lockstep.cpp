// 段階 138: ロックステップの核（core/lockstep.h）。状態のチェックサム・通信の抽象（Transport / MemoryLink）・LockstepSession を、
// 公開の形だけで確かめる。受け入れ条件 1・3〜8（docs/plans/68-online.md）。条件 2（ToggleGather）は test_command.cpp。
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "core/command.h"
#include "core/lockstep.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// ---- 戦闘の状態を文字列にして比べる（snapshot の全フィールド）----
std::string dump(const Battle& b) {
    const BattleSnapshot s = b.snapshot();
    std::ostringstream o;
    o.precision(17);
    o << "tick=" << s.tickCount << " winner=" << s.winner << "\n";
    for (const Fleet& f : s.fleets) {
        o << f.id << ',' << f.team << ',' << f.player << ',' << f.index << ',' << f.ships << ',' << f.pos.x << ',' << f.pos.y << ','
          << f.dest.x << ',' << f.dest.y << ',' << f.hasDest << ',' << f.speedLevel << ',' << f.alive << ',' << f.torpidLeft << ','
          << f.relaunchAt << ',' << f.heading << ',' << f.gathering << ',' << f.ordered << ',' << f.beamTarget << ',' << f.beamCarry
          << ',' << f.pace << ',' << f.followTarget << ',' << f.followLastSeen.x << ',' << f.followLastSeen.y << ','
          << f.preGatherSaved << ',' << f.preGatherHasDest << ',' << f.preGatherDest.x << ',' << f.preGatherDest.y << ','
          << f.preGatherFollow << ',' << f.preGatherOrdered << "\n";
    }
    for (const Missile& m : s.missiles)
        o << "m" << m.team << ',' << m.pos.x << ',' << m.pos.y << ',' << m.targetFleetId << ',' << m.alive << ',' << m.heading << ','
          << m.lost << ',' << m.travelled << ',' << m.shooterId << "\n";
    return o.str();
}

Battle clone(const Battle& b) {
    Battle r(BattleConfig{});
    Battle::fromSnapshot(b.snapshot(), r);
    return r;
}

// 初期盤面: 味方旗艦 0・敵旗艦 1、味方分隊 2・3、敵分隊 4。旗艦どうしは互いに見える近さ（距離 100）。
Battle scene() {
    Battle b(fastConfig());
    b.splitSquadron(0, 2);
    b.splitSquadron(1, 1);
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    return b;
}

Command mk(CommandType t, std::vector<int> ids) {
    Command c;
    c.type = t;
    c.ids = std::move(ids);
    return c;
}

// 2 つのセッション（team 0 と team 1）を MemoryLink でつないだ一式。
struct Pair {
    Battle a, b;
    MemoryLink link;
    LockstepSession s0, s1;
    int queuedAt[2] = {-1, -1};
    Pair(const Battle& x, const Battle& y) : a(x), b(y), link(), s0(a, 0, link.a()), s1(b, 1, link.b()) {}
    Pair(const Pair&) = delete;
    Pair& operator=(const Pair&) = delete;

    LockstepSession& sess(int team) { return team == 0 ? s0 : s1; }

    // 両方の turn() が target に達するまで交互に update する。各セッションがターン t に入ったとき script(team, t) の操作を 1 度だけ queue する。
    // 進まなくなったら（または回数の上限で）打ち切る。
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
    void run(int target) {
        run(target, [](int, int) { return std::vector<Command>{}; });
    }
};

// 1000 tick（約 334 ターン）分のスクリプト操作。Move・Speed・Split・Torpid・Gather（と ToggleGather・Laser）を含む。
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
        if (t == 300) {
            Command c = mk(CommandType::Move, {0});
            c.dest = Vec2{3000.0, 3000.0};
            v.push_back(c);
        }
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

// 敵（team 1）が全滅した盤面。最初の判定で team 0 の勝ちになる。
Battle wonScene() {
    Battle s = scene();
    BattleSnapshot snap = s.snapshot();
    for (Fleet& f : snap.fleets)
        if (f.team == 1) {
            f.alive = false;
            f.ships = 0;
        }
    Battle r(BattleConfig{});
    Battle::fromSnapshot(snap, r);
    return r;
}

}  // namespace

// ================= 条件 1: battleChecksum =================
TEST(checksum_same_config_same_value) {
    Battle a = scene(), b = scene();
    CHECK(battleChecksum(a) == battleChecksum(b));
    Battle c(fastConfig()), d(fastConfig());
    CHECK(battleChecksum(c) == battleChecksum(d));
    // 同じ操作・同じ tick 数でも同じ
    for (Battle* x : {&a, &b}) {
        orderMoveFor(*x, {0}, Vec2{2000.0, 4000.0});
        runSeconds(*x, 3);
    }
    CHECK(battleChecksum(a) == battleChecksum(b));
}

TEST(checksum_changes_when_a_position_changes) {
    Battle a = scene(), b = scene();
    b.warpFleet(2, Vec2{2600.0, 3000.0});
    CHECK(battleChecksum(a) != battleChecksum(b));
    // ごく小さな違い（1e-9）でも変わる
    Battle c = scene(), d = scene();
    c.warpFleet(1, Vec2{2500.0, 3100.0});
    d.warpFleet(1, Vec2{2500.0, 3100.0 + 1e-9});
    CHECK(battleChecksum(c) != battleChecksum(d));
}

TEST(checksum_changes_when_ships_or_fleet_count_changes) {
    Battle a = scene();
    BattleSnapshot s = a.snapshot();
    s.fleets[0].ships -= 1;
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, b));
    CHECK(battleChecksum(a) != battleChecksum(b));
    Battle c = scene();
    CHECK(c.splitSquadron(0, 1));
    CHECK(battleChecksum(a) != battleChecksum(c));
}

TEST(checksum_changes_with_one_tick) {
    Battle a = scene(), b = scene();
    b.tick();
    CHECK(battleChecksum(a) != battleChecksum(b));
    a.tick();
    CHECK(battleChecksum(a) == battleChecksum(b));
}

TEST(checksum_is_the_same_after_snapshot_restore) {
    Battle a = scene();
    // ミサイルが飛んでいる状態にして復元する
    a.warpFleet(1, Vec2{2500.0, 4200.0});
    a.warpFleet(4, Vec2{2500.0, 3150.0});
    autoFireFor(a, {}, {0}, {4});
    runSeconds(a, 2);
    CHECK(!a.snapshot().missiles.empty());
    Battle b = clone(a);
    CHECK(battleChecksum(a) == battleChecksum(b));
    a.tick();
    b.tick();
    CHECK(battleChecksum(a) == battleChecksum(b));
}

// ================= 条件 3: 操作なしで進める =================
TEST(lockstep_no_commands_300_turns_stay_in_sync) {
    Pair p(scene(), scene());
    p.run(300);
    CHECK_EQ(p.s0.turn(), 300);
    CHECK_EQ(p.s1.turn(), 300);
    CHECK_EQ(p.a.tickCount(), 300 * kTurnTicks);
    CHECK_EQ(p.b.tickCount(), 300 * kTurnTicks);
    CHECK(battleChecksum(p.a) == battleChecksum(p.b));
    CHECK(!p.s0.desynced());
    CHECK(!p.s1.desynced());
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
}

TEST(lockstep_first_update_alone_waits_for_the_peer) {
    Pair p(scene(), scene());
    CHECK_EQ(p.s0.update(), 0);  // 相手の操作がまだ届いていない
    CHECK(p.s0.waiting());
    CHECK_EQ(p.s0.turn(), 0);
    CHECK_EQ(p.a.tickCount(), 0);
    CHECK_EQ(p.s1.update(), 1);  // s0 が送った最初の（空の）操作で 1 ターン進める
    CHECK_EQ(p.s1.turn(), 1);
    CHECK_EQ(p.b.tickCount(), kTurnTicks);
}

TEST(lockstep_update_with_maxTurns_advances_up_to_that_many) {
    Pair p(scene(), scene());
    p.s0.update();
    p.s1.update(5);
    CHECK(p.s1.turn() <= 5);
    CHECK(p.s1.turn() >= 1);
    CHECK_EQ(p.b.tickCount(), p.s1.turn() * kTurnTicks);
}

// ================= 条件 4: 操作を queue する =================
TEST(lockstep_scripted_commands_give_identical_snapshots) {
    Pair p(scene(), scene());
    const int turns = 1000 / kTurnTicks + 1;
    p.run(turns, script);
    CHECK_EQ(p.s0.turn(), turns);
    CHECK_EQ(p.s1.turn(), turns);
    CHECK_EQ(p.a.tickCount(), turns * kTurnTicks);
    CHECK_EQ(p.b.tickCount(), turns * kTurnTicks);
    CHECK_EQ(dump(p.a), dump(p.b));
    CHECK(battleChecksum(p.a) == battleChecksum(p.b));
    CHECK(!p.s0.desynced());
    CHECK(!p.s1.desynced());
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
    // 比較が空振りでない: 操作は実際に効いている（Split で艦隊が増え、旗艦が動いた）
    CHECK(p.a.fleets().size() > 5);
    CHECK(F(p.a, 0).pos.x != 2500.0 || F(p.a, 0).pos.y != 3000.0);
}

TEST(lockstep_scripted_run_differs_from_a_run_without_commands) {
    Pair p(scene(), scene());
    Pair q(scene(), scene());
    p.run(200, script);
    q.run(200);
    CHECK(battleChecksum(p.a) != battleChecksum(q.a));
}

TEST(lockstep_a_queued_command_does_not_take_effect_before_the_delay) {
    Pair p(scene(), scene());
    p.run(10);
    CHECK_EQ(p.s0.turn(), 10);
    CHECK_EQ(p.s1.turn(), 10);
    CHECK(!F(p.a, 0).hasDest);
    const int t = p.s0.turn();
    Command c = mk(CommandType::Move, {0});
    c.dest = Vec2{2500.0, 9000.0};
    p.s0.queue(c);
    // queue のあと kInputDelayTurns ターン進めるあいだ（ターン t〜t+kInputDelayTurns-1）は効かない
    p.run(t + kInputDelayTurns);
    CHECK(p.s0.turn() >= t + kInputDelayTurns);
    CHECK(!F(p.a, 0).hasDest);
    CHECK(!F(p.b, 0).hasDest);
    // やがて両方に効く
    p.run(t + kInputDelayTurns + 5);
    CHECK(F(p.a, 0).hasDest);
    CHECK(F(p.b, 0).hasDest);
    CHECK_EQ(dump(p.a), dump(p.b));
}

TEST(lockstep_commands_from_both_teams_apply_in_the_same_order_on_both_sides) {
    // 同じターンに、両チームが互いに影響する操作（相手を狙う Laser と動かす Move）を出す。
    Pair p(scene(), scene());
    p.run(50, [](int team, int t) {
        std::vector<Command> v;
        if (t == 10) {
            Command c = mk(CommandType::Move, {team == 0 ? 0 : 1});
            c.dest = Vec2{2500.0 + 50.0 * team, 3050.0};
            v.push_back(c);
            Command l = mk(CommandType::Laser, {team == 0 ? 0 : 1});
            l.locked = {team == 0 ? 1 : 0};
            v.push_back(l);
        }
        return v;
    });
    CHECK_EQ(dump(p.a), dump(p.b));
    CHECK(!p.s0.desynced());
}

// ================= 条件 5: 待ち =================
TEST(lockstep_hold_stops_the_session_within_the_input_delay) {
    Pair p(scene(), scene());
    p.run(5);
    const int t0 = p.s0.turn(), t1 = p.s1.turn();
    p.link.hold(true);
    int last0 = -1, last1 = -1;
    for (int i = 0; i < 50; ++i) {
        last0 = p.s0.update();
        last1 = p.s1.update();
    }
    // 保留が始まったときの相手の位置から、kInputDelayTurns ターンより先へは進めない
    CHECK(p.s0.turn() <= t1 + kInputDelayTurns);
    CHECK(p.s1.turn() <= t0 + kInputDelayTurns);
    CHECK_EQ(last0, 0);
    CHECK_EQ(last1, 0);
    CHECK(p.s0.waiting());
    CHECK(p.s1.waiting());
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
    // 止まっている間は状態も動かない
    const std::string d0 = dump(p.a);
    p.s0.update();
    CHECK_EQ(dump(p.a), d0);
}

TEST(lockstep_resumes_after_hold_and_ends_in_the_same_state) {
    Pair p(scene(), scene());
    p.run(5, script);
    p.link.hold(true);
    for (int i = 0; i < 20; ++i) {
        p.s0.update();
        p.s1.update();
    }
    p.s0.queue(mk(CommandType::Gather, {0}));  // 保留中に予約した操作も、再開後に両者へ同じように効く
    p.link.hold(false);
    p.run(120, script);
    CHECK_EQ(p.s0.turn(), 120);
    CHECK_EQ(p.s1.turn(), 120);
    CHECK_EQ(dump(p.a), dump(p.b));
    CHECK(battleChecksum(p.a) == battleChecksum(p.b));
    CHECK(!p.s0.desynced());
    CHECK(!p.s1.desynced());
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
}

TEST(memorylink_keeps_order_and_holds_until_released) {
    MemoryLink link;
    std::vector<unsigned char> m;
    CHECK(!link.a().receive(m));
    CHECK(!link.b().receive(m));
    link.a().send({1});
    link.a().send({2, 2});
    link.b().send({9});
    CHECK(link.b().receive(m));
    CHECK_EQ(m.size(), static_cast<size_t>(1));
    CHECK_EQ(static_cast<int>(m[0]), 1);
    CHECK(link.b().receive(m));
    CHECK_EQ(m.size(), static_cast<size_t>(2));
    CHECK(!link.b().receive(m));
    CHECK(link.a().receive(m));
    CHECK_EQ(static_cast<int>(m[0]), 9);
    link.hold(true);
    link.a().send({3});
    link.b().send({4});
    CHECK(!link.b().receive(m));
    CHECK(!link.a().receive(m));
    link.hold(false);
    CHECK(link.b().receive(m));
    CHECK_EQ(static_cast<int>(m[0]), 3);
    CHECK(link.a().receive(m));
    CHECK_EQ(static_cast<int>(m[0]), 4);
}

// ================= 条件 6: ずれの検出 =================
TEST(lockstep_detects_a_change_made_outside_the_session_on_both_sides) {
    Pair p(scene(), scene());
    p.run(23);
    CHECK(!p.s0.desynced());
    CHECK(!p.s1.desynced());
    p.b.warpFleet(2, Vec2{2000.0, 3500.0});  // セッションを通さない変更（片側だけ）
    p.run(23 + kChecksumEveryTurns + kInputDelayTurns + 1);
    CHECK(p.s0.desynced());
    CHECK(p.s1.desynced());
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
}

TEST(lockstep_never_reports_desync_without_a_difference_over_1000_turns) {
    Pair p(scene(), scene());
    for (int t = 100; t <= 1000; t += 100) {
        p.run(t, script);
        CHECK(!p.s0.desynced());
        CHECK(!p.s1.desynced());
    }
    CHECK_EQ(p.s0.turn(), 1000);
    CHECK_EQ(p.s1.turn(), 1000);
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
}

// ================= 条件 7: 壊れたメッセージ =================
namespace {

// 本物のセッションどうし（s0 と相手側の proxy 経由の s1）が流したメッセージ（相手 → s0 向き）を、turns ターン分集める。
std::vector<std::vector<unsigned char>> recordPeerMessages(int turns) {
    MemoryLink l1, l2;
    Battle a = scene(), b = scene();
    LockstepSession s0(a, 0, l1.a());
    LockstepSession s1(b, 1, l2.b());
    std::vector<std::vector<unsigned char>> toS0;
    std::vector<unsigned char> m;
    for (int i = 0; i < turns * 4 + 20 && (s0.turn() < turns || s1.turn() < turns); ++i) {
        s0.update();
        s1.update();
        while (l1.b().receive(m)) l2.a().send(m);  // s0 → s1
        while (l2.a().receive(m)) {                // s1 → s0
            toS0.push_back(m);
            l1.b().send(m);
        }
    }
    return toS0;
}

// 新しい s0 に、injected を順に送り込んで update する。失敗したら failed() が true、Battle は変わらない。
void expectFailsAndFreezes(const std::vector<std::vector<unsigned char>>& injected) {
    MemoryLink link;
    Battle a = scene();
    const std::string before = dump(a);
    LockstepSession s0(a, 0, link.a());
    for (const auto& m : injected) link.b().send(m);
    for (int i = 0; i < 10 && !s0.failed(); ++i) s0.update();
    CHECK(s0.failed());
    const std::string frozen = dump(a);
    const int turnAt = s0.turn();
    for (int i = 0; i < 5; ++i) CHECK_EQ(s0.update(3), 0);
    CHECK_EQ(s0.turn(), turnAt);
    CHECK_EQ(dump(a), frozen);
    CHECK(s0.failed());
    // 最初のメッセージで壊れていたなら、Battle は一切進んでいない
    if (turnAt == 0) CHECK_EQ(frozen, before);
}

}  // namespace

TEST(lockstep_empty_message_fails) { expectFailsAndFreezes({{}}); }

TEST(lockstep_unknown_message_kind_fails) {
    expectFailsAndFreezes({{200, 0, 0, 0, 0, 0, 0, 0, 0}});
    expectFailsAndFreezes({{0}});
}

TEST(lockstep_truncated_message_fails) {
    const auto rec = recordPeerMessages(6);
    CHECK(rec.size() >= 1);
    if (rec.empty()) return;
    const std::vector<unsigned char>& first = rec[0];
    CHECK(first.size() >= 2);
    std::vector<unsigned char> cutLast(first.begin(), first.end() - 1);
    expectFailsAndFreezes({cutLast});
    std::vector<unsigned char> cutHalf(first.begin(), first.begin() + static_cast<long>(first.size() / 2));
    expectFailsAndFreezes({cutHalf});
    std::vector<unsigned char> onlyKind(first.begin(), first.begin() + 1);
    expectFailsAndFreezes({onlyKind});
}

TEST(lockstep_a_skipped_turn_number_fails) {
    const auto rec = recordPeerMessages(8);
    CHECK(rec.size() >= 3);
    if (rec.size() < 3) return;
    // 対照: 欠けなしで送ればうまく進む
    {
        MemoryLink link;
        Battle a = scene();
        LockstepSession s0(a, 0, link.a());
        for (const auto& m : rec) link.b().send(m);
        for (int i = 0; i < 30; ++i) s0.update();
        CHECK(!s0.failed());
        CHECK(s0.turn() >= 1);
    }
    // 先頭の 1 通を飛ばす / 2 通目を飛ばす
    for (size_t skip = 0; skip < 2; ++skip) {
        std::vector<std::vector<unsigned char>> v;
        for (size_t i = 0; i < rec.size(); ++i)
            if (i != skip) v.push_back(rec[i]);
        expectFailsAndFreezes(v);
    }
}

TEST(lockstep_garbage_after_normal_play_fails_and_freezes) {
    Pair p(scene(), scene());
    p.run(12);
    p.link.b().send({});  // s1 側の口から s0 へ、空のメッセージ
    for (int i = 0; i < 20 && !p.s0.failed(); ++i) p.s0.update();
    CHECK(p.s0.failed());
    const std::string frozen = dump(p.a);
    const int turnAt = p.s0.turn();
    for (int i = 0; i < 5; ++i) CHECK_EQ(p.s0.update(5), 0);
    CHECK_EQ(dump(p.a), frozen);
    CHECK_EQ(p.s0.turn(), turnAt);
    // 片方が失敗しても、もう片方は failed ではない（自分が壊れたメッセージを受けたわけではない）
    CHECK(!p.s1.failed());
}

// ================= 条件 8: 勝敗が決まったら止まる =================
TEST(lockstep_stops_when_the_winner_is_decided) {
    Pair p(wonScene(), wonScene());
    int lastZero0 = 0, lastZero1 = 0;
    for (int i = 0; i < 100; ++i) {
        lastZero0 = p.s0.update();
        lastZero1 = p.s1.update();
    }
    CHECK(p.a.winner() != -1);
    CHECK_EQ(p.a.winner(), p.b.winner());
    CHECK_EQ(p.a.winner(), 0);
    CHECK_EQ(lastZero0, 0);
    CHECK_EQ(lastZero1, 0);
    // 100 回呼んでも、勝敗が決まってから先へは進まない
    CHECK(p.s0.turn() < 10);
    CHECK_EQ(p.s0.turn(), p.s1.turn());
    CHECK_EQ(p.a.tickCount(), p.b.tickCount());
    CHECK_EQ(dump(p.a), dump(p.b));
    const std::string frozen = dump(p.a);
    for (int i = 0; i < 5; ++i) {
        CHECK_EQ(p.s0.update(10), 0);
        CHECK_EQ(p.s1.update(10), 0);
    }
    CHECK_EQ(dump(p.a), frozen);
    CHECK(!p.s0.failed());
    CHECK(!p.s1.failed());
    CHECK(!p.s0.desynced());
    CHECK(!p.s1.desynced());
}
