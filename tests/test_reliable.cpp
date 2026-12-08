// 段階 146: 信頼できる UDP の層（core/reliable.h）。DatagramLink・LossyDatagramLink・ReliableChannel を、公開の形だけで確かめる。
// 時刻はテストが now を進めて advance / update に渡す。受け入れ条件は docs/plans/70-p2p.md「段階 146 の外から見える形」。
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "core/lockstep.h"
#include "core/reliable.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

using Bytes = std::vector<unsigned char>;

// 送ったデータグラムの数と最大の大きさを数えながら、中身はそのまま渡す DatagramLink。
struct SpyLink : DatagramLink {
    DatagramLink& inner;
    size_t sent = 0, maxSize = 0;
    explicit SpyLink(DatagramLink& l) : inner(l) {}
    void sendDatagram(const Bytes& d) override {
        ++sent;
        if (d.size() > maxSize) maxSize = d.size();
        inner.sendDatagram(d);
    }
    bool recvDatagram(Bytes& d) override { return inner.recvDatagram(d); }
};

Bytes pattern(size_t n, unsigned seed) {
    Bytes v(n);
    unsigned x = seed * 2654435761u + 12345u;
    for (size_t i = 0; i < n; ++i) {
        x = x * 1664525u + 1013904223u;
        v[i] = static_cast<unsigned char>(x >> 24);
    }
    return v;
}

// 2 つの ReliableChannel を LossyDatagramLink でつないだ一式。a が送り手、b が受け手として使うことが多い。
struct Net {
    LossyDatagramLink link;
    SpyLink spyA, spyB;
    ReliableChannel a, b;
    unsigned long long now = 0;
    std::vector<Bytes> gotA, gotB;  // a・b が受け取ったメッセージ（順）
    explicit Net(const LossyOptions& o) : link(o), spyA(link.a()), spyB(link.b()), a(spyA), b(spyB) {
        link.advance(now);
        a.update(now);
        b.update(now);
    }
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;
    void step(unsigned ms) {
        now += ms;
        link.advance(now);
        a.update(now);
        b.update(now);
        Bytes m;
        while (a.receive(m)) gotA.push_back(m);
        while (b.receive(m)) gotB.push_back(m);
    }
    // b が want 通受け取る（かつ a も wantA 通受け取る）まで進める。届かなければ false。
    bool runUntil(size_t want, size_t wantA = 0, unsigned stepMs = 10, unsigned long long limitMs = 600000) {
        while (now < limitMs) {
            if (gotB.size() >= want && gotA.size() >= wantA) return true;
            step(stepMs);
        }
        return gotB.size() >= want && gotA.size() >= wantA;
    }
};

LossyOptions lossy(double loss, double dup = 0, int minD = 0, int maxD = 0, unsigned seed = 1) {
    LossyOptions o;
    o.loss = loss;
    o.duplicate = dup;
    o.minDelayMs = minD;
    o.maxDelayMs = maxD;
    o.seed = seed;
    return o;
}

// 大きさのまちまちなメッセージを a→b に n 通、b→a に n/2 通送って、順序・内容・重複なしを確かめる。
void exchange(const LossyOptions& o, int n) {
    Net net(o);
    std::vector<Bytes> sentA, sentB;
    for (int i = 0; i < n; ++i) {
        const size_t sz = (i % 7 == 0) ? 3000 : (i % 3 == 0 ? 1 : 20 + static_cast<size_t>(i) * 5);
        Bytes m = pattern(sz, static_cast<unsigned>(i) + 1);
        m[0] = static_cast<unsigned char>(i);  // 番号
        sentA.push_back(m);
        net.a.send(m);
    }
    for (int i = 0; i < n / 2; ++i) {
        Bytes m = pattern(40, static_cast<unsigned>(i) + 500);
        sentB.push_back(m);
        net.b.send(m);
    }
    CHECK(net.runUntil(sentA.size(), sentB.size()));
    // 余分に進めても、重複して届かない
    for (int i = 0; i < 300; ++i) net.step(10);
    CHECK_EQ(net.gotB.size(), sentA.size());
    CHECK_EQ(net.gotA.size(), sentB.size());
    CHECK(net.gotB == sentA);
    CHECK(net.gotA == sentB);
    CHECK(net.spyA.maxSize <= kMaxDatagramBytes);
    CHECK(net.spyB.maxSize <= kMaxDatagramBytes);
    CHECK(net.a.alive());
    CHECK(net.b.alive());
}

}  // namespace

TEST(reliable_loss_0_delivers_in_order) { exchange(lossy(0.0), 40); }

TEST(reliable_loss_20_delivers_in_order) { exchange(lossy(0.2, 0, 0, 0, 7), 40); }

TEST(reliable_loss_50_delivers_in_order) { exchange(lossy(0.5, 0, 0, 0, 11), 30); }

TEST(reliable_duplicates_are_removed) { exchange(lossy(0.0, 0.5, 0, 0, 3), 40); }

TEST(reliable_duplicates_and_loss_together) { exchange(lossy(0.3, 0.5, 0, 0, 5), 30); }

TEST(reliable_reordering_by_delay_is_fixed) { exchange(lossy(0.0, 0.0, 0, 400, 9), 40); }

TEST(reliable_loss_dup_and_reorder_together) { exchange(lossy(0.2, 0.3, 10, 300, 13), 40); }

TEST(reliable_empty_message_arrives_as_one_message) {
    Net net(lossy(0.0));
    net.a.send({});
    net.a.send({1, 2, 3});
    net.a.send({});
    CHECK(net.runUntil(3));
    CHECK_EQ(net.gotB.size(), static_cast<size_t>(3));
    if (net.gotB.size() == 3) {
        CHECK(net.gotB[0].empty());
        CHECK(net.gotB[1] == (Bytes{1, 2, 3}));
        CHECK(net.gotB[2].empty());
    }
}

TEST(reliable_large_message_is_fragmented_and_reassembled) {
    for (double loss : {0.0, 0.2}) {
        Net net(lossy(loss, 0.1, 0, 50, 21));
        const Bytes big = pattern(40000, 1);
        const Bytes max = pattern(65536, 2);  // 上限ちょうどは届く
        net.a.send(big);
        net.a.send(max);
        net.a.send({9});
        CHECK(net.runUntil(3));
        CHECK_EQ(net.gotB.size(), static_cast<size_t>(3));
        if (net.gotB.size() == 3) {
            CHECK(net.gotB[0] == big);
            CHECK(net.gotB[1] == max);
            CHECK(net.gotB[2] == (Bytes{9}));
        }
        CHECK(net.spyA.maxSize <= kMaxDatagramBytes);
        CHECK(net.spyA.sent >= 40000 / kMaxDatagramBytes);  // 1 通には収まらないので複数に割られている
    }
}

TEST(reliable_message_over_limit_is_ignored) {
    Net net(lossy(0.0));
    net.a.send(pattern(65537, 3));
    net.a.send({5, 6});
    CHECK(net.runUntil(1));
    for (int i = 0; i < 200; ++i) net.step(10);
    CHECK_EQ(net.gotB.size(), static_cast<size_t>(1));
    if (!net.gotB.empty()) CHECK(net.gotB[0] == (Bytes{5, 6}));
    CHECK(net.a.alive());
}

TEST(reliable_receive_with_nothing_returns_false) {
    Net net(lossy(0.0));
    Bytes m;
    CHECK(!net.a.receive(m));
    net.step(100);
    CHECK(!net.b.receive(m));
}

TEST(reliable_keepalive_keeps_idle_channel_alive) {
    Net net(lossy(0.0));
    for (int i = 0; i < 1200; ++i) net.step(50);  // 60 秒、何も送らない
    CHECK(net.a.alive());
    CHECK(net.b.alive());
    CHECK(net.gotA.empty());  // keep-alive はメッセージとして見えない
    CHECK(net.gotB.empty());
}

TEST(reliable_keepalive_survives_light_loss) {
    Net net(lossy(0.5, 0, 0, 0, 17));
    for (int i = 0; i < 1200; ++i) net.step(50);
    CHECK(net.a.alive());
    CHECK(net.b.alive());
}

TEST(reliable_dead_after_10_seconds_of_silence) {
    Net net(lossy(1.0));  // 何も届かない
    net.a.send({1});
    bool aliveAt9 = false;
    for (int i = 0; i < 90; ++i) net.step(100);  // 9.0 秒
    aliveAt9 = net.a.alive();
    CHECK(aliveAt9);
    CHECK(net.b.alive());
    for (int i = 0; i < 20; ++i) net.step(100);  // 11.0 秒
    CHECK(!net.a.alive());
    CHECK(!net.b.alive());
    for (int i = 0; i < 50; ++i) net.step(100);
    CHECK(!net.a.alive());  // 以後 true に戻らない
}

TEST(reliable_dead_when_peer_goes_silent) {
    // b が update をやめる（相手が落ちた）と、a は 10 秒で切断を検出する
    LossyDatagramLink link(lossy(0.0));
    ReliableChannel a(link.a()), b(link.b());
    unsigned long long now = 0;
    for (int i = 0; i < 50; ++i) {
        now += 100;
        link.advance(now);
        a.update(now);
        b.update(now);
    }
    CHECK(a.alive());
    const unsigned long long silentFrom = now;
    while (now < silentFrom + 9000) {
        now += 100;
        link.advance(now);
        a.update(now);
    }
    CHECK(a.alive());
    while (now < silentFrom + 12000) {
        now += 100;
        link.advance(now);
        a.update(now);
    }
    CHECK(!a.alive());
}

namespace {

Battle lockScene() {
    Battle b(fastConfig());
    b.splitSquadron(0, 2);
    b.splitSquadron(1, 1);
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    return b;
}

// LockstepSession 2 つを ReliableChannel + LossyDatagramLink で約 1000 tick 分のターン動かし、状態の一致を確かめる。
void lockstepOver(const LossyOptions& o) {
    const int target = 1000 / kTurnTicks + 1;  // 約 1000 tick
    LossyDatagramLink link(o);
    ReliableChannel c0(link.a()), c1(link.b());
    Battle b0 = lockScene(), b1 = lockScene();
    LockstepSession s0(b0, 0, c0), s1(b1, 1, c1);
    unsigned long long now = 0;
    int queuedAt[2] = {-1, -1};
    long steps = 0;
    while ((s0.turn() < target || s1.turn() < target) && steps < 300000 && !s0.failed() && !s1.failed()) {
        ++steps;
        now += 33;
        link.advance(now);
        c0.update(now);
        c1.update(now);
        for (int team = 0; team < 2; ++team) {
            LockstepSession& s = team == 0 ? s0 : s1;
            if (s.turn() >= target) continue;
            if (queuedAt[team] != s.turn() && s.turn() == 3) {
                Command c;
                c.type = CommandType::Move;
                c.ids = team == 0 ? std::vector<int>{0, 2} : std::vector<int>{1};
                c.dest = team == 0 ? Vec2{2000.0, 3600.0} : Vec2{3000.0, 2400.0};
                s.queue(c);
            }
            queuedAt[team] = s.turn();
            s.update();
        }
    }
    CHECK_EQ(s0.turn(), target);
    CHECK_EQ(s1.turn(), target);
    CHECK(!s0.desynced());
    CHECK(!s1.desynced());
    CHECK(!s0.failed());
    CHECK(!s1.failed());
    CHECK(c0.alive());
    CHECK(c1.alive());
    CHECK(battleChecksum(b0) == battleChecksum(b1));
    CHECK(b0.snapshot().tickCount >= 1000);
}

}  // namespace

TEST(reliable_lockstep_1000_ticks_no_loss) { lockstepOver(lossy(0.0)); }

TEST(reliable_lockstep_1000_ticks_loss_20) { lockstepOver(lossy(0.2, 0.1, 0, 100, 31)); }
