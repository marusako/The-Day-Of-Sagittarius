// 段階 139a: 通信の枠組み（core/netproto.h）。フレーム（FrameReader）・握手のメッセージ（Hello / Start / Reject）・OnlineHandshake を、
// 公開の形だけで確かめる。受け入れ条件 1〜7（docs/plans/68-online.md「139a の受け入れ条件」）。
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>
#include "core/lockstep.h"
#include "core/netproto.h"
#include "core/rules.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "test_main.h"

using namespace tdos;

namespace {

using Bytes = std::vector<unsigned char>;

Bytes pattern(size_t n, unsigned seed = 1) {
    Bytes b(n);
    for (size_t i = 0; i < n; ++i) b[i] = static_cast<unsigned char>((i * 7 + seed * 31 + (i >> 8)) & 0xFF);
    return b;
}

// 長さの欄だけ（u32 リトルエンディアン）
Bytes lenField(uint32_t n) {
    return Bytes{static_cast<unsigned char>(n & 0xFF), static_cast<unsigned char>((n >> 8) & 0xFF),
                 static_cast<unsigned char>((n >> 16) & 0xFF), static_cast<unsigned char>((n >> 24) & 0xFF)};
}

void feed(FrameReader& r, const Bytes& b, size_t chunk) {
    for (size_t i = 0; i < b.size(); i += chunk) r.append(b.data() + i, std::min(chunk, b.size() - i));
}

BattleConfig sampleConfig() {
    BattleConfig c;
    c.playersPerTeam = 1;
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

// 2 つの値が（encodeStart のバイト列として）同じか
bool sameConfig(const BattleConfig& a, const BattleConfig& b) { return encodeStart(a) == encodeStart(b); }

const StatusAllocation kHostAlloc{60, 20, 20};
const StatusAllocation kGuestAlloc{10, 30, 60};

// host = link.a()、guest = link.b()。交互に update する。
void pump(OnlineHandshake& host, OnlineHandshake& guest, MemoryLink& link, int rounds = 10) {
    for (int i = 0; i < rounds; ++i) {
        host.update(link.a());
        guest.update(link.b());
    }
}

void drain(Transport& t) {
    Bytes m;
    while (t.receive(m)) {
    }
}

const std::string kBadMsg = "通信の内容が正しくありません";

}  // namespace

// ---------------- 条件 1: フレームの往復 ----------------

TEST(netproto_frame_roundtrip_sizes_bulk_and_bytewise) {
    for (size_t n : {size_t{0}, size_t{1}, size_t{2}, size_t{255}, size_t{256}, size_t{1000}, kMaxFrameBytes}) {
        const Bytes p = pattern(n);
        const Bytes f = encodeFrame(p);
        CHECK_EQ(f.size(), n + 4);
        for (size_t chunk : {size_t{1}, size_t{3}, f.size()}) {
            FrameReader r;
            feed(r, f, chunk);
            Bytes out{9, 9};
            CHECK(r.next(out));
            CHECK(out == p);
            CHECK(!r.next(out));
            CHECK(!r.broken());
        }
    }
}

TEST(netproto_frame_length_is_u32_little_endian) {
    const Bytes f = encodeFrame(pattern(300));
    CHECK(f.size() == 304);
    if (f.size() == 304) {
        CHECK_EQ(static_cast<int>(f[0]), 300 & 0xFF);
        CHECK_EQ(static_cast<int>(f[1]), 300 >> 8);
        CHECK_EQ(static_cast<int>(f[2]), 0);
        CHECK_EQ(static_cast<int>(f[3]), 0);
    }
}

TEST(netproto_frame_multiple_in_order) {
    const std::vector<Bytes> ps = {pattern(0), pattern(1, 2), pattern(500, 3), pattern(0), pattern(7, 4)};
    Bytes stream;
    for (const Bytes& p : ps) {
        const Bytes f = encodeFrame(p);
        stream.insert(stream.end(), f.begin(), f.end());
    }
    for (size_t chunk : {size_t{1}, size_t{5}, stream.size()}) {
        FrameReader r;
        feed(r, stream, chunk);
        for (const Bytes& p : ps) {
            Bytes out;
            CHECK(r.next(out));
            CHECK(out == p);
        }
        Bytes out;
        CHECK(!r.next(out));
        CHECK(!r.broken());
    }
}

TEST(netproto_frame_partial_returns_false_until_complete) {
    const Bytes p = pattern(100);
    const Bytes f = encodeFrame(p);
    FrameReader r;
    Bytes out;
    CHECK(!r.next(out));  // 何も無い
    r.append(f.data(), 3);  // 長さの欄の途中
    CHECK(!r.next(out));
    r.append(f.data() + 3, 51);  // 本体の途中
    CHECK(!r.next(out));
    r.append(f.data() + 54, f.size() - 55);  // あと 1 バイト
    CHECK(!r.next(out));
    r.append(f.data() + f.size() - 1, 1);
    CHECK(r.next(out));
    CHECK(out == p);
    CHECK(!r.broken());
}

TEST(netproto_frame_interleaved_append_and_next) {
    // 1 つ取り出したあとに続きが届いても、次のフレームを取れる
    const Bytes f1 = encodeFrame(pattern(10, 1)), f2 = encodeFrame(pattern(20, 2));
    FrameReader r;
    Bytes out;
    r.append(f1.data(), f1.size());
    r.append(f2.data(), 6);
    CHECK(r.next(out));
    CHECK(out == pattern(10, 1));
    CHECK(!r.next(out));
    r.append(f2.data() + 6, f2.size() - 6);
    CHECK(r.next(out));
    CHECK(out == pattern(20, 2));
}

// ---------------- 条件 2: 大きすぎる ----------------

TEST(netproto_frame_encode_too_large_returns_empty) {
    CHECK(encodeFrame(pattern(kMaxFrameBytes + 1)).empty());
    CHECK(!encodeFrame(pattern(kMaxFrameBytes)).empty());
}

TEST(netproto_frame_reader_broken_on_oversize_length) {
    for (uint32_t n : {static_cast<uint32_t>(kMaxFrameBytes + 1), uint32_t{1000000}, uint32_t{0xFFFFFFFFu}}) {
        FrameReader r;
        const Bytes h = lenField(n);
        Bytes out;
        r.append(h.data(), h.size());
        CHECK(r.broken());
        CHECK(!r.next(out));
        // 以後は正しいフレームを足しても取り出せない
        const Bytes f = encodeFrame(pattern(5));
        r.append(f.data(), f.size());
        CHECK(!r.next(out));
        CHECK(r.broken());
    }
}

TEST(netproto_frame_reader_broken_bytewise) {
    FrameReader r;
    const Bytes h = lenField(static_cast<uint32_t>(kMaxFrameBytes + 1));
    for (size_t i = 0; i < h.size(); ++i) r.append(h.data() + i, 1);
    Bytes out;
    CHECK(r.broken());
    CHECK(!r.next(out));
}

TEST(netproto_frame_reader_max_length_is_not_broken) {
    FrameReader r;
    const Bytes h = lenField(static_cast<uint32_t>(kMaxFrameBytes));
    r.append(h.data(), h.size());
    CHECK(!r.broken());
    Bytes out;
    CHECK(!r.next(out));
}

// ---------------- 条件 3: メッセージの往復と拒否 ----------------

TEST(netproto_hello_roundtrip) {
    for (const std::string& id : {std::string(), std::string("0.4.1"), std::string(64, 'x'), std::string("版数-1")}) {
        Hello h{id, StatusAllocation{12, 34, 54}};
        Hello out{"keep", StatusAllocation{1, 2, 3}};
        CHECK(decodeHello(encodeHello(h), out));
        CHECK(out.buildId == id);
        CHECK_EQ(out.allocation.speed, 12);
        CHECK_EQ(out.allocation.defense, 34);
        CHECK_EQ(out.allocation.attack, 54);
    }
}

TEST(netproto_hello_first_byte_is_type) {
    const Bytes b = encodeHello(Hello{"a", StatusAllocation{34, 33, 33}});
    CHECK(!b.empty());
    if (!b.empty()) CHECK_EQ(static_cast<int>(b[0]), static_cast<int>(NetMsgType::Hello));
    const Bytes s = encodeStart(sampleConfig());
    CHECK(!s.empty());
    if (!s.empty()) CHECK_EQ(static_cast<int>(s[0]), static_cast<int>(NetMsgType::Start));
    const Bytes r = encodeReject("x");
    CHECK(!r.empty());
    if (!r.empty()) CHECK_EQ(static_cast<int>(r[0]), static_cast<int>(NetMsgType::Reject));
}

TEST(netproto_hello_rejects_bad_and_keeps_out) {
    const Hello good{"build-1", StatusAllocation{12, 34, 54}};
    const Bytes b = encodeHello(good);
    const Hello sentinel{"keep", StatusAllocation{1, 2, 3}};
    auto rejected = [&](const Bytes& m) {
        Hello out = sentinel;
        const bool ok = decodeHello(m, out);
        return !ok && out.buildId == sentinel.buildId && out.allocation.speed == 1 && out.allocation.defense == 2 &&
               out.allocation.attack == 3;
    };
    CHECK(rejected(Bytes{}));
    for (size_t n = 0; n < b.size(); ++n) CHECK(rejected(Bytes(b.begin(), b.begin() + n)));  // 切り詰め
    Bytes extra = b;
    extra.push_back(0);
    CHECK(rejected(extra));  // 余りバイト
    Bytes wrongType = b;
    wrongType[0] = static_cast<unsigned char>(NetMsgType::Start);
    CHECK(rejected(wrongType));
    wrongType[0] = 1;
    CHECK(rejected(wrongType));
    CHECK(rejected(encodeHello(Hello{std::string(65, 'x'), good.allocation})));
    CHECK(rejected(encodeHello(Hello{std::string(200, 'x'), good.allocation})));
}

TEST(netproto_start_roundtrip_all_fields) {
    const BattleConfig c = sampleConfig();
    BattleConfig out;
    CHECK(decodeStart(encodeStart(c), out));
    CHECK_EQ(out.playersPerTeam, 1);
    for (int i = 0; i < 2; ++i) {
        CHECK_EQ(out.allocation[i].speed, c.allocation[i].speed);
        CHECK_EQ(out.allocation[i].defense, c.allocation[i].defense);
        CHECK_EQ(out.allocation[i].attack, c.allocation[i].attack);
    }
    CHECK_EQ(out.tune.laserMultiplier, 7);
    CHECK_EQ(out.tune.laserRange, 1234);
    CHECK_EQ(out.tune.missileRange, 321);
    CHECK_EQ(out.tune.torpidCount, 5);
    CHECK_EQ(out.tune.missileSpeed, 222);
    CHECK_EQ(out.tune.fleetCircleRadius, 111);
    CHECK_EQ(out.tune.fleetSearchRadius, 333);
    CHECK_EQ(out.tune.squadSearchRadius, 444);
    CHECK_EQ(out.tune.lockSquadMax, 3);
    CHECK_EQ(out.tune.squadSpeed, 8);
    CHECK(out.mapWidth == 5000.5);
    CHECK(out.mapHeight == 10000.25);
    CHECK_EQ(out.startSpeed, 2);
}

TEST(netproto_start_roundtrip_edges) {
    BattleConfig c = sampleConfig();
    c.startSpeed = -1;
    c.mapWidth = 0.0;
    c.mapHeight = 0.0;
    c.tune.laserMultiplier = 0;
    c.tune.squadSpeed = 1000000;
    BattleConfig out;
    CHECK(decodeStart(encodeStart(c), out));
    CHECK_EQ(out.startSpeed, -1);
    CHECK(out.mapWidth == 0.0 && out.mapHeight == 0.0);
    CHECK_EQ(out.tune.laserMultiplier, 0);
    CHECK_EQ(out.tune.squadSpeed, 1000000);
    c.startSpeed = kMaxSpeed;
    CHECK(decodeStart(encodeStart(c), out));
    CHECK_EQ(out.startSpeed, kMaxSpeed);
    // 既定値の設定も往復する
    BattleConfig d;
    CHECK(decodeStart(encodeStart(d), out));
    CHECK(sameConfig(d, out));
}

TEST(netproto_start_rejects_truncated_type_extra_and_keeps_out) {
    const BattleConfig good = sampleConfig();
    const Bytes b = encodeStart(good);
    BattleConfig sentinel = sampleConfig();
    sentinel.tune.laserRange = 999;
    sentinel.mapWidth = 77.0;
    auto rejected = [&](const Bytes& m) {
        BattleConfig out = sentinel;
        const bool ok = decodeStart(m, out);
        return !ok && sameConfig(out, sentinel);
    };
    CHECK(rejected(Bytes{}));
    for (size_t n = 0; n < b.size(); ++n) CHECK(rejected(Bytes(b.begin(), b.begin() + n)));
    Bytes extra = b;
    extra.push_back(0);
    CHECK(rejected(extra));
    Bytes wrongType = b;
    wrongType[0] = static_cast<unsigned char>(NetMsgType::Hello);
    CHECK(rejected(wrongType));
}

TEST(netproto_start_rejects_validation_violations) {
    BattleConfig sentinel = sampleConfig();
    sentinel.tune.laserRange = 999;
    auto rejected = [&](const BattleConfig& bad) {
        BattleConfig out = sentinel;
        const bool ok = decodeStart(encodeStart(bad), out);
        return !ok && sameConfig(out, sentinel);
    };
    {
        BattleConfig out;  // 正常な値は通る（以下の拒否が検証のせいであることの対照）
        CHECK(decodeStart(encodeStart(sampleConfig()), out));
    }
    BattleConfig c = sampleConfig();
    c.playersPerTeam = 3;
    CHECK(rejected(c));
    c.playersPerTeam = 0;
    CHECK(rejected(c));
    c = sampleConfig();
    c.allocation[0] = StatusAllocation{50, 50, 50};
    CHECK(rejected(c));
    c = sampleConfig();
    c.allocation[1] = StatusAllocation{10, 10, 10};
    CHECK(rejected(c));
    c = sampleConfig();
    c.allocation[1] = StatusAllocation{-10, 60, 50};  // 合計は 100 でも負
    CHECK(rejected(c));
    // tune の各 int: 負の値と 1000000 超
    int WeaponTuning::*fields[] = {&WeaponTuning::laserMultiplier, &WeaponTuning::laserRange,       &WeaponTuning::missileRange,
                                   &WeaponTuning::torpidCount,     &WeaponTuning::missileSpeed,     &WeaponTuning::fleetCircleRadius,
                                   &WeaponTuning::fleetSearchRadius, &WeaponTuning::squadSearchRadius, &WeaponTuning::lockSquadMax,
                                   &WeaponTuning::squadSpeed};
    for (auto f : fields) {
        c = sampleConfig();
        c.tune.*f = -1;
        CHECK(rejected(c));
        c = sampleConfig();
        c.tune.*f = 1000001;
        CHECK(rejected(c));
    }
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    c = sampleConfig();
    c.mapWidth = nan;
    CHECK(rejected(c));
    c = sampleConfig();
    c.mapHeight = nan;
    CHECK(rejected(c));
    c = sampleConfig();
    c.mapWidth = inf;
    CHECK(rejected(c));
    c = sampleConfig();
    c.mapHeight = -1.0;
    CHECK(rejected(c));
    c = sampleConfig();
    c.startSpeed = -2;
    CHECK(rejected(c));
    c = sampleConfig();
    c.startSpeed = kMaxSpeed + 1;
    CHECK(rejected(c));
}

TEST(netproto_reject_roundtrip_and_bad) {
    for (const std::string& r : {std::string(), std::string("相手のバージョンが違います"), std::string(200, 'r')}) {
        std::string out = "keep";
        CHECK(decodeReject(encodeReject(r), out));
        CHECK(out == r);
    }
    const Bytes b = encodeReject("abc");
    auto rejected = [&](const Bytes& m) {
        std::string out = "keep";
        return !decodeReject(m, out) && out == "keep";
    };
    CHECK(rejected(Bytes{}));
    for (size_t n = 0; n < b.size(); ++n) CHECK(rejected(Bytes(b.begin(), b.begin() + n)));
    Bytes extra = b;
    extra.push_back(0);
    CHECK(rejected(extra));
    Bytes wrongType = b;
    wrongType[0] = static_cast<unsigned char>(NetMsgType::Hello);
    CHECK(rejected(wrongType));
    CHECK(rejected(encodeReject(std::string(201, 'r'))));
}

// ---------------- 条件 4: 握手の成功 ----------------

TEST(netproto_handshake_success) {
    MemoryLink link;
    WeaponTuning tune;
    tune.laserRange = 1500;
    tune.lockSquadMax = 3;
    OnlineHandshake host(OnlineHandshake::Role::Host, "build-A", kHostAlloc, tune);
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "build-A", kGuestAlloc, WeaponTuning{});
    CHECK_EQ(host.myTeam(), 0);
    CHECK_EQ(guest.myTeam(), 1);
    CHECK(!host.done() && !guest.done());
    pump(host, guest, link);
    CHECK(host.done());
    CHECK(guest.done());
    CHECK(!host.failed() && !guest.failed());
    CHECK(sameConfig(host.config(), guest.config()));
    for (const OnlineHandshake* h : {&host, &guest}) {
        const BattleConfig& c = h->config();
        CHECK_EQ(c.playersPerTeam, 1);
        CHECK_EQ(c.allocation[0].speed, kHostAlloc.speed);
        CHECK_EQ(c.allocation[0].defense, kHostAlloc.defense);
        CHECK_EQ(c.allocation[0].attack, kHostAlloc.attack);
        CHECK_EQ(c.allocation[1].speed, kGuestAlloc.speed);
        CHECK_EQ(c.allocation[1].defense, kGuestAlloc.defense);
        CHECK_EQ(c.allocation[1].attack, kGuestAlloc.attack);
        CHECK_EQ(c.tune.laserRange, 1500);
        CHECK_EQ(c.tune.lockSquadMax, 3);
    }
}

TEST(netproto_handshake_not_done_until_messages_arrive) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "b", kHostAlloc, WeaponTuning{});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "b", kGuestAlloc, WeaponTuning{});
    host.update(link.a());  // guest がまだ何も送っていない
    host.update(link.a());
    CHECK(!host.done() && !host.failed());
    link.hold(true);
    guest.update(link.b());
    host.update(link.a());
    CHECK(!host.done() && !host.failed());
    link.hold(false);
    pump(host, guest, link);
    CHECK(host.done() && guest.done());
}

TEST(netproto_handshake_done_is_stable) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "b", kHostAlloc, WeaponTuning{});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "b", kGuestAlloc, WeaponTuning{});
    pump(host, guest, link);
    CHECK(host.done() && guest.done());
    const Bytes before = encodeStart(host.config());
    pump(host, guest, link, 5);  // done のあとは何もしない（メッセージを送らない）
    Bytes m;
    CHECK(!link.a().receive(m));
    CHECK(!link.b().receive(m));
    CHECK(host.done() && guest.done() && !host.failed() && !guest.failed());
    CHECK(encodeStart(host.config()) == before);
}

// ---------------- 条件 5: 握手の拒否 ----------------

TEST(netproto_handshake_build_mismatch_fails_both) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "build-A", kHostAlloc, WeaponTuning{});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "build-B", kGuestAlloc, WeaponTuning{});
    pump(host, guest, link);
    CHECK(host.failed());
    CHECK(guest.failed());
    CHECK(!host.done() && !guest.done());
    CHECK(host.failReason().find("バージョン") != std::string::npos);
    CHECK(guest.failReason().find("バージョン") != std::string::npos);
    CHECK(guest.failReason() == "相手のバージョンが違います");
}

TEST(netproto_handshake_invalid_guest_allocation_fails_both) {
    for (const StatusAllocation& bad : {StatusAllocation{50, 50, 50}, StatusAllocation{-10, 60, 50}, StatusAllocation{0, 0, 0}}) {
        MemoryLink link;
        OnlineHandshake host(OnlineHandshake::Role::Host, "b", kHostAlloc, WeaponTuning{});
        OnlineHandshake guest(OnlineHandshake::Role::Guest, "b", bad, WeaponTuning{});
        pump(host, guest, link);
        CHECK(host.failed());
        CHECK(guest.failed());
        CHECK(!host.done() && !guest.done());
        CHECK(!host.failReason().empty());
        CHECK(guest.failReason() == "編成が正しくありません");
    }
}

TEST(netproto_handshake_build_id_empty_matches_empty) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "", kHostAlloc, WeaponTuning{});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "", kGuestAlloc, WeaponTuning{});
    pump(host, guest, link);
    CHECK(host.done() && guest.done());
}

// ---------------- 条件 6: 握手のあとにロックステップ ----------------

TEST(netproto_handshake_then_lockstep_300_turns) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "b", kHostAlloc, WeaponTuning{});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "b", kGuestAlloc, WeaponTuning{});
    pump(host, guest, link);
    CHECK(host.done() && guest.done());
    if (!(host.done() && guest.done())) return;
    Battle bh(host.config()), bg(guest.config());
    LockstepSession sh(bh, host.myTeam(), link.a());  // 握手に使った同じ Transport
    LockstepSession sg(bg, guest.myTeam(), link.b());
    for (int i = 0; i < 2000 && (sh.turn() < 300 || sg.turn() < 300); ++i) {
        if (sh.turn() < 300) sh.update();
        if (sg.turn() < 300) sg.update();
    }
    CHECK_EQ(sh.turn(), 300);
    CHECK_EQ(sg.turn(), 300);
    CHECK_EQ(bh.tickCount(), 300 * kTurnTicks);
    CHECK_EQ(bg.tickCount(), 300 * kTurnTicks);
    CHECK(battleChecksum(bh) == battleChecksum(bg));
    CHECK(!sh.desynced() && !sg.desynced() && !sh.failed() && !sg.failed());
}

// ---------------- 条件 7: 壊れた・予期しないメッセージ ----------------

namespace {
// 相手から届いたことにして host / guest に渡す。
void expectFailsOnHost(const Bytes& msg) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "b", kHostAlloc, WeaponTuning{});
    link.b().send(msg);  // host（a）へ届く
    host.update(link.a());
    CHECK(host.failed());
    CHECK(!host.done());
    CHECK(host.failReason() == kBadMsg);
    drain(link.b());  // Reject などが送られていてもよい。ここで空にする
    host.update(link.a());
    host.update(link.a());
    Bytes m;
    CHECK(!link.b().receive(m));  // failed のあとは何も送らない
    CHECK(host.failed());
}

void expectFailsOnGuest(const Bytes& msg) {
    MemoryLink link;
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "b", kGuestAlloc, WeaponTuning{});
    guest.update(link.b());  // Hello を送る
    link.a().send(msg);      // guest（b）へ届く
    guest.update(link.b());
    CHECK(guest.failed());
    CHECK(!guest.done());
    CHECK(guest.failReason() == kBadMsg);
    drain(link.a());
    guest.update(link.b());
    guest.update(link.b());
    Bytes m;
    CHECK(!link.a().receive(m));
    CHECK(guest.failed());
}
}  // namespace

TEST(netproto_handshake_host_fails_on_empty_message) { expectFailsOnHost(Bytes{}); }
TEST(netproto_handshake_host_fails_on_unknown_type) {
    expectFailsOnHost(Bytes{99, 1, 2, 3});
    expectFailsOnHost(Bytes{0});
}
TEST(netproto_handshake_host_fails_on_start) { expectFailsOnHost(encodeStart(sampleConfig())); }
TEST(netproto_handshake_host_fails_on_truncated_hello) {
    Bytes b = encodeHello(Hello{"b", kGuestAlloc});
    b.pop_back();
    expectFailsOnHost(b);
}
TEST(netproto_handshake_guest_fails_on_empty_message) { expectFailsOnGuest(Bytes{}); }
TEST(netproto_handshake_guest_fails_on_unknown_type) { expectFailsOnGuest(Bytes{99, 1, 2, 3}); }
TEST(netproto_handshake_guest_fails_on_hello) { expectFailsOnGuest(encodeHello(Hello{"b", kHostAlloc})); }
TEST(netproto_handshake_guest_fails_on_truncated_start) {
    Bytes b = encodeStart(sampleConfig());
    b.pop_back();
    expectFailsOnGuest(b);
}

TEST(netproto_handshake_failed_after_reject_sends_nothing) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "A", kHostAlloc, WeaponTuning{});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "B", kGuestAlloc, WeaponTuning{});
    pump(host, guest, link);
    CHECK(host.failed() && guest.failed());
    drain(link.a());
    drain(link.b());
    pump(host, guest, link, 3);
    Bytes m;
    CHECK(!link.a().receive(m));
    CHECK(!link.b().receive(m));
    CHECK(host.failed() && guest.failed());
}
