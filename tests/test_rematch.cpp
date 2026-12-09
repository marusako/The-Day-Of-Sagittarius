// 段階 153: ONLINE の再戦（core）。LockstepSession の sendRematch / sendLeave / iWantRematch / peerWantsRematch / peerLeft と、
// receiveAll の打ち切り（docs/plans/74-end-dialog-rematch-replay.md の「テスト（core）」1〜6）。
#include <string>
#include <vector>
#include "core/command.h"
#include "core/lockstep.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

Battle scene() {
    Battle b(fastConfig());
    b.splitSquadron(0, 2);
    b.splitSquadron(1, 1);
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    return b;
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

// 2 つのセッションを、両方が target ターンに達するまで交互に update する（進まなくなったら打ち切る）。
void runTo(LockstepSession& s0, LockstepSession& s1, int target) {
    for (int guard = 0; guard < target * 4 + 50; ++guard) {
        if (s0.turn() >= target && s1.turn() >= target) break;
        if (s0.turn() < target) s0.update();
        if (s1.turn() < target) s1.update();
    }
}

// 決着まで進めた 2 者（勝敗が決まっていること）。
struct Decided {
    Battle a, b;
    MemoryLink link;
    LockstepSession s0, s1;
    Decided() : a(wonScene()), b(wonScene()), link(), s0(a, 0, link.a()), s1(b, 1, link.b()) {
        for (int i = 0; i < 100; ++i) {
            s0.update();
            s1.update();
        }
    }
    Decided(const Decided&) = delete;
    Decided& operator=(const Decided&) = delete;
};

// 新しい Battle・新しいセッション 2 つで 300 ターン進め、同期していることを確かめる。
void expectFreshMatchSyncs(MemoryLink& link) {
    Battle a = scene(), b = scene();
    LockstepSession n0(a, 0, link.a());
    LockstepSession n1(b, 1, link.b());
    runTo(n0, n1, 300);
    CHECK_EQ(n0.turn(), 300);
    CHECK_EQ(n1.turn(), 300);
    CHECK_EQ(a.tickCount(), 300 * kTurnTicks);
    CHECK_EQ(b.tickCount(), 300 * kTurnTicks);
    CHECK(battleChecksum(a) == battleChecksum(b));
    CHECK(!n0.desynced());
    CHECK(!n1.desynced());
    CHECK(!n0.failed());
    CHECK(!n1.failed());
}

}  // namespace

// ---- 条件 1 ----
TEST(rematch_sendRematch_reaches_the_peer) {
    Battle a = scene(), b = scene();
    MemoryLink link;
    LockstepSession s0(a, 0, link.a());
    LockstepSession s1(b, 1, link.b());
    runTo(s0, s1, 5);
    CHECK(!s0.iWantRematch());
    CHECK(!s1.iWantRematch());
    CHECK(!s1.peerWantsRematch());
    CHECK(!s1.peerLeft());
    s0.sendRematch();
    CHECK(s0.iWantRematch());
    CHECK(!s1.iWantRematch());  // B が送るまで false
    for (int i = 0; i < 5; ++i) s1.update();
    CHECK(s1.peerWantsRematch());
    CHECK(!s1.iWantRematch());
    CHECK(!s1.peerLeft());
    CHECK(!s1.failed());
    CHECK(!s0.peerWantsRematch());  // A は相手からまだ受け取っていない
    // B も送ると A に届く
    s1.sendRematch();
    CHECK(s1.iWantRematch());
    for (int i = 0; i < 5; ++i) s0.update();
    CHECK(s0.peerWantsRematch());
    CHECK(!s0.failed());
}

// ---- 条件 2 ----
TEST(rematch_messages_reach_the_peer_after_the_winner_is_decided) {
    Decided d;
    CHECK(d.a.winner() != -1);
    CHECK(d.b.winner() != -1);
    d.s0.sendRematch();
    for (int i = 0; i < 5; ++i) d.s1.update();
    CHECK(d.s1.peerWantsRematch());
    CHECK(!d.s1.failed());
    d.s1.sendLeave();
    for (int i = 0; i < 5; ++i) d.s0.update();
    CHECK(d.s0.peerLeft());
    CHECK(!d.s0.failed());
    // 決着後なので進行は止まったまま
    CHECK_EQ(d.s0.update(), 0);
    CHECK_EQ(d.s1.update(), 0);
}

// ---- 条件 3 ----
TEST(rematch_sendLeave_sets_peerLeft_only) {
    Decided d;
    d.s0.sendLeave();
    CHECK(!d.s0.iWantRematch());
    for (int i = 0; i < 5; ++i) d.s1.update();
    CHECK(d.s1.peerLeft());
    CHECK(!d.s1.peerWantsRematch());
    CHECK(!d.s1.iWantRematch());
    CHECK(!d.s1.failed());
}

TEST(rematch_a_leave_message_on_a_fresh_session_is_not_a_failure) {
    for (unsigned char kind : {static_cast<unsigned char>(4), static_cast<unsigned char>(5)}) {
        MemoryLink link;
        Battle a = scene();
        LockstepSession s0(a, 0, link.a());
        link.b().send({kind});
        for (int i = 0; i < 5; ++i) s0.update();
        CHECK(!s0.failed());
        CHECK_EQ(s0.peerWantsRematch(), kind == 4);
        CHECK_EQ(s0.peerLeft(), kind == 5);
    }
}

// ---- 条件 4: 打ち切り ----
TEST(rematch_receiveAll_stops_at_the_rematch_message) {
    Decided d;
    d.s0.sendRematch();
    // A は新しい対戦を始め、最初の操作メッセージ（種別 1）を同じ link に流す
    Battle a2 = scene(), b2 = scene();
    LockstepSession n0(a2, 0, d.link.a());
    n0.update();
    // B の古いセッションは 1 回の受信で、種別 4 のところで止まる（後ろの種別 1 は読まない）
    d.s1.update();
    CHECK(d.s1.peerWantsRematch());
    CHECK(!d.s1.failed());
    CHECK(!d.s1.desynced());
    // 新しいセッションが、残っていた A の最初のメッセージから読んで、300 ターン同期できる
    LockstepSession n1(b2, 1, d.link.b());
    runTo(n0, n1, 300);
    CHECK_EQ(n0.turn(), 300);
    CHECK_EQ(n1.turn(), 300);
    CHECK(battleChecksum(a2) == battleChecksum(b2));
    CHECK(!n0.desynced());
    CHECK(!n1.desynced());
    CHECK(!n0.failed());
    CHECK(!n1.failed());
}

TEST(rematch_receiveAll_stops_at_the_leave_message) {
    Decided d;
    d.s0.sendLeave();
    Battle a2 = scene(), b2 = scene();
    LockstepSession n0(a2, 0, d.link.a());
    n0.update();
    d.s1.update();
    CHECK(d.s1.peerLeft());
    CHECK(!d.s1.failed());
    LockstepSession n1(b2, 1, d.link.b());
    runTo(n0, n1, 300);
    CHECK_EQ(n0.turn(), 300);
    CHECK_EQ(n1.turn(), 300);
    CHECK(battleChecksum(a2) == battleChecksum(b2));
    CHECK(!n0.failed());
    CHECK(!n1.failed());
}

// ---- 条件 5: 両者が再戦 ----
TEST(rematch_both_choose_rematch_and_the_new_match_syncs_300_turns) {
    Decided d;
    d.s0.sendRematch();
    d.s1.sendRematch();
    for (int i = 0; i < 10 && !(d.s0.peerWantsRematch() && d.s1.peerWantsRematch()); ++i) {
        d.s0.update();
        d.s1.update();
    }
    CHECK(d.s0.iWantRematch());
    CHECK(d.s1.iWantRematch());
    CHECK(d.s0.peerWantsRematch());
    CHECK(d.s1.peerWantsRematch());
    CHECK(!d.s0.failed());
    CHECK(!d.s1.failed());
    expectFreshMatchSyncs(d.link);
}

// ---- 条件 6: 未知の種別 ----
TEST(rematch_unknown_kinds_still_fail) {
    for (unsigned char kind : {static_cast<unsigned char>(200), static_cast<unsigned char>(0), static_cast<unsigned char>(6)}) {
        MemoryLink link;
        Battle a = scene();
        LockstepSession s0(a, 0, link.a());
        link.b().send({kind, 0, 0, 0, 0});
        for (int i = 0; i < 10 && !s0.failed(); ++i) s0.update();
        CHECK(s0.failed());
        CHECK(!s0.peerWantsRematch());
        CHECK(!s0.peerLeft());
    }
}
