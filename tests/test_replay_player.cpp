// 段階 155: リプレイの再生の core（core/replay_player.h の ReplayPlayer）。
// 受け入れ条件（docs/plans/77-replay-playback.md「受け入れ条件」1〜6）を、公開の形だけで確かめる。
// 条件 7（既存のテスト全部が通る）は、全テストを走らせて確かめる。
#include <set>
#include <string>
#include <vector>
#include "core/ai.h"
#include "core/command.h"
#include "core/lockstep.h"
#include "core/replay.h"
#include "core/replay_player.h"
#include "core/setup.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

constexpr int kCheckTicks = 10 * kTicksPerSec;  // アプリの kReplayCheckTicks（10 秒）と同じ
constexpr int kMaxTicks = 3000;

Command mk(CommandType t, std::vector<int> ids) {
    Command c;
    c.type = t;
    c.ids = std::move(ids);
    return c;
}

int flagshipId(const Battle& b, int team, int minPlayer = 0) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && isFlagship(f.index) && f.player >= minPlayer) return f.id;
    return -1;
}

struct Played {
    ReplayData data;
    unsigned long long finalSum = 0;
    int finalTick = 0;
    int opCount = 0;
};

// アプリの WM_TIMER と同じ順の OFFLINE の対戦（人間は team 0）。withCommands=false なら人間は何も命令しない。
Played playOffline(const SetupConfig& setup, bool withCommands) {
    const BattleConfig cfg = toBattleConfig(setup);
    Battle b(cfg);
    AiRunner ai(setup);
    ReplayRecorder rec;
    rec.begin(cfg, setup, false, 0, "test");
    const int human = flagshipId(b, 0, 2);  // 人間が操作する味方の旗艦（player 2 以上）
    const int enemy = flagshipId(b, 1);
    int next = kCheckTicks;
    int ops = 0;
    auto issue = [&](int tick, const Command& c) {
        rec.addOp(tick, 0, c);  // 適用の直前に記録
        applyCommand(b, 0, c);
        ++ops;
    };
    while (b.winner() == -1 && b.tickCount() < kMaxTicks) {
        const int t = b.tickCount();
        if (withCommands && human >= 0) {
            if (t == 5) {
                Command c = mk(CommandType::Move, {human});
                c.dest = Vec2{cfg.mapWidth * 0.5, cfg.mapHeight * 0.5};
                issue(t, c);
            }
            if (t == 10) {
                Command c = mk(CommandType::Speed, {human});
                c.value = 3;
                issue(t, c);
            }
            if (t == 30) {
                Command c = mk(CommandType::Split, {human});
                c.value = 2;
                issue(t, c);
            }
            if (t == 200) issue(t, mk(CommandType::Gather, {human}));
            if (t == 400 || t == 1200) {
                Command c = mk(CommandType::Laser, {human});
                c.locked = {enemy};
                issue(t, c);
            }
            if (t == 600) {
                Command c = mk(CommandType::Torpid, {human});
                c.locked = {enemy};
                issue(t, c);
            }
            if (t == 800) issue(t, mk(CommandType::StopCannon, {human}));
            if (t == 1000) {
                Command c = mk(CommandType::Move, {human});
                c.dest = Vec2{cfg.mapWidth * 0.3, cfg.mapHeight * 0.7};
                issue(t, c);
            }
        }
        // 操作中のプレイヤー: 60〜899 tick だけ human の player を操作中にする（変化したときだけ記録される）
        std::set<int> controlled;
        if (withCommands && human >= 0 && t >= 60 && t < 900) controlled.insert(b.fleets()[static_cast<size_t>(human)].player);
        rec.setControl(t, std::vector<int>(controlled.begin(), controlled.end()));
        ai.update(b, controlled);
        b.tick();
        b.takeEvents();
        if (b.winner() == -1 && b.tickCount() >= next) {
            rec.addCheck(b.tickCount(), battleChecksum(b));
            next += kCheckTicks;
        }
    }
    rec.finish(b.winner(), b.tickCount());
    Played p;
    p.data = rec.data();
    p.finalSum = battleChecksum(b);
    p.finalTick = b.tickCount();
    p.opCount = ops;
    return p;
}

SetupConfig setup3v3(int allyAi, int enemyAi) {
    SetupConfig s;
    s.playersChoice = 1;
    s.allyAi = allyAi;
    s.enemyAi = enemyAi;
    s.allocation = {30, 30, 40};
    return s;
}

void runToEnd(ReplayPlayer& p) {
    for (int guard = 0; guard < 1000000 && p.step(); ++guard) {
    }
}

// ---- ONLINE 用（test_replay.cpp と同じ作りの LockstepSession 2 つ）----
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

}  // namespace

// ================= 条件 1: canPlay =================
TEST(replay_player_canPlay_true_for_same_version) {
    ReplayData d;
    d.simVersion = kSimVersion;
    d.config = fastConfig();
    Battle target(d.config);
    ReplayPlayer p(d, target);
    std::string why;
    CHECK(p.canPlay(&why));
    CHECK(p.canPlay(nullptr));
}

TEST(replay_player_canPlay_false_for_other_version_with_reason) {
    ReplayData d;
    d.simVersion = kSimVersion + 1;
    d.config = fastConfig();
    Battle target(d.config);
    ReplayPlayer p(d, target);
    std::string why;
    CHECK(!p.canPlay(&why));
    CHECK(!why.empty());
    CHECK(!p.canPlay(nullptr));  // null でも落ちない
    ReplayData e = d;
    e.simVersion = kSimVersion - 1;
    ReplayPlayer q(e, target);
    why.clear();
    CHECK(!q.canPlay(&why));
    CHECK(!why.empty());
}

TEST(replay_player_does_nothing_when_cannot_play) {
    ReplayData d;
    d.simVersion = kSimVersion + 1;
    d.config = fastConfig();
    d.ticks = 100;
    Battle target(d.config);
    ReplayPlayer p(d, target);
    CHECK(!p.step());
    CHECK_EQ(p.tick(), 0);
    p.seekTo(50);
    CHECK_EQ(p.tick(), 0);
    CHECK_EQ(target.tickCount(), 0);
}

// ================= 条件 2: OFFLINE の再現 =================
TEST(replay_player_reproduces_offline_battle_same_levels) {
    const Played played = playOffline(setup3v3(2, 2), true);
    CHECK(played.opCount >= 6);
    CHECK(played.data.ops.size() >= 6);
    CHECK(!played.data.checks.empty());
    CHECK(!played.data.control.empty());
    CHECK_EQ(played.data.ticks, played.finalTick);
    Battle target(played.data.config);
    ReplayPlayer p(played.data, target);
    CHECK(p.canPlay(nullptr));
    runToEnd(p);
    CHECK(p.atEnd());
    CHECK_EQ(p.tick(), played.data.ticks);
    CHECK_EQ(p.totalTicks(), played.data.ticks);
    CHECK_EQ(p.mismatchTick(), -1);
    CHECK(battleChecksum(target) == played.finalSum);
}

TEST(replay_player_reproduces_offline_battle_different_levels) {
    const Played played = playOffline(setup3v3(0, 4), true);
    CHECK(played.data.ops.size() >= 6);
    Battle target(played.data.config);
    ReplayPlayer p(played.data, target);
    runToEnd(p);
    CHECK_EQ(p.tick(), played.data.ticks);
    CHECK_EQ(p.mismatchTick(), -1);
    CHECK(battleChecksum(target) == played.finalSum);
}

TEST(replay_player_offline_commands_really_matter) {
    // 比べる元が空振りでない: 命令なしの対戦とは、最後の状態が違う
    const Played with = playOffline(setup3v3(2, 2), true);
    const Played without = playOffline(setup3v3(2, 2), false);
    CHECK(with.finalSum != without.finalSum);
    // 命令なしの記録も、そのまま再現できる
    Battle target(without.data.config);
    ReplayPlayer p(without.data, target);
    runToEnd(p);
    CHECK_EQ(p.mismatchTick(), -1);
    CHECK(battleChecksum(target) == without.finalSum);
}

// ================= 条件 3: ONLINE の再現 =================
TEST(replay_player_reproduces_online_battle) {
    BattleConfig cfg = fastConfig(1);
    const Battle start(cfg);
    Pair p(start, start);
    const int f0 = flagshipId(p.a, 0);
    const int f1 = flagshipId(p.a, 1);
    CHECK(f0 >= 0 && f1 >= 0);
    auto script = [&](int team, int t) {
        std::vector<Command> v;
        const int me = team == 0 ? f0 : f1;
        const int foe = team == 0 ? f1 : f0;
        if (t == 2) {
            Command c = mk(CommandType::Move, {me});
            c.dest = Vec2{cfg.mapWidth * 0.5, cfg.mapHeight * (team == 0 ? 0.45 : 0.55)};
            v.push_back(c);
        }
        if (t == 4) {
            Command c = mk(CommandType::Speed, {me});
            c.value = 3;
            v.push_back(c);
        }
        if (t == 10) {
            Command c = mk(CommandType::Split, {me});
            c.value = 2;
            v.push_back(c);
        }
        if (t == 100) v.push_back(mk(CommandType::Gather, {me}));
        if (t == 150) {
            Command c = mk(CommandType::Laser, {me});
            c.locked = {foe};
            v.push_back(c);
        }
        if (t == 200) {
            Command c = mk(CommandType::Torpid, {me});
            c.locked = {foe};
            v.push_back(c);
        }
        if (t == 250) v.push_back(mk(CommandType::StopCannon, {me}));
        return v;
    };
    p.run(300, script);
    CHECK_EQ(p.s0.turn(), 300);
    CHECK_EQ(p.s1.turn(), 300);
    CHECK(!p.s0.history().empty());
    ReplayData d;
    d.online = true;
    d.humanTeam = 0;
    d.config = cfg;
    d.ops = p.s0.history();
    d.ticks = p.a.tickCount();
    d.winner = p.a.winner();
    Battle target(cfg);
    ReplayPlayer rp(d, target);
    CHECK(rp.canPlay(nullptr));
    runToEnd(rp);
    CHECK_EQ(rp.tick(), d.ticks);
    CHECK(battleChecksum(target) == battleChecksum(p.a));
    CHECK(battleChecksum(target) == battleChecksum(p.b));
    // 命令なしの対戦とは違う（空振りでない）
    Battle plain(cfg);
    for (int i = 0; i < d.ticks; ++i) plain.tick();
    CHECK(battleChecksum(plain) != battleChecksum(p.a));
}

// ================= 条件 4: seekTo =================
TEST(replay_player_seekTo_goes_back_and_matches_stepping) {
    const Played played = playOffline(setup3v3(2, 3), true);
    const std::vector<int> points = {0, 1, 59, 60, 500, 901, 1500, played.data.ticks};
    // 最初から step で進めたときの各 tick の値
    std::vector<unsigned long long> ref;
    {
        Battle t(played.data.config);
        ReplayPlayer p(played.data, t);
        size_t k = 0;
        while (k < points.size()) {
            if (p.tick() == points[k]) {
                ref.push_back(battleChecksum(t));
                ++k;
                continue;
            }
            if (!p.step()) break;
        }
        CHECK_EQ(ref.size(), points.size());
    }
    if (ref.size() != points.size()) return;
    Battle t(played.data.config);
    ReplayPlayer p(played.data, t);
    p.seekTo(2000);
    CHECK_EQ(p.tick(), 2000);
    for (size_t i : {4u, 2u, 6u, 1u, 3u, 0u, 5u, 7u}) {  // 戻る・進むをまぜる
        p.seekTo(points[i]);
        CHECK_EQ(p.tick(), points[i]);
        CHECK(battleChecksum(t) == ref[i]);
    }
    p.seekTo(1500);
    p.seekTo(500);  // 戻ったあとも、step で続けられる
    CHECK(battleChecksum(t) == ref[4]);
    CHECK(p.step());
    CHECK_EQ(p.tick(), 501);
    CHECK_EQ(p.mismatchTick(), -1);
}

TEST(replay_player_seekTo_clamps_to_total_and_zero_is_initial) {
    const Played played = playOffline(setup3v3(2, 2), true);
    Battle t(played.data.config);
    ReplayPlayer p(played.data, t);
    const unsigned long long initial = battleChecksum(t);
    p.seekTo(played.data.ticks + 100000);
    CHECK(p.atEnd());
    CHECK(p.tick() <= p.totalTicks());
    CHECK_EQ(p.tick(), played.data.ticks);
    CHECK(battleChecksum(t) == played.finalSum);
    p.seekTo(-5);  // 負でも落ちない（0 として扱う）
    CHECK_EQ(p.tick(), 0);
    p.seekTo(0);
    CHECK_EQ(p.tick(), 0);
    CHECK(battleChecksum(t) == initial);
    CHECK(!p.atEnd());
    CHECK_EQ(p.mismatchTick(), -1);
}

// ================= 条件 5: 不一致の検出 =================
TEST(replay_player_detects_first_mismatch_and_keeps_playing) {
    Played played = playOffline(setup3v3(2, 2), true);
    CHECK(played.data.checks.size() >= 3);
    if (played.data.checks.size() < 3) return;
    const int badTick = played.data.checks[1].tick;
    played.data.checks[1].sum ^= 1ull;
    played.data.checks[2].sum ^= 1ull;  // 2 件目も違うが、覚えるのは最初の tick
    Battle t(played.data.config);
    ReplayPlayer p(played.data, t);
    CHECK_EQ(p.mismatchTick(), -1);
    while (p.tick() < badTick - 1) CHECK(p.step());
    CHECK_EQ(p.mismatchTick(), -1);
    CHECK(p.step());
    CHECK_EQ(p.tick(), badTick);
    CHECK_EQ(p.mismatchTick(), badTick);
    runToEnd(p);
    CHECK(p.atEnd());
    CHECK_EQ(p.tick(), played.data.ticks);
    CHECK_EQ(p.mismatchTick(), badTick);
    CHECK(battleChecksum(t) == played.finalSum);  // 記録を書き換えても、再生そのものは変わらない
    p.reset();
    CHECK_EQ(p.mismatchTick(), -1);
}

TEST(replay_player_seekTo_before_the_bad_check_keeps_minus_one) {
    Played played = playOffline(setup3v3(2, 2), true);
    CHECK(played.data.checks.size() >= 2);
    if (played.data.checks.size() < 2) return;
    const int badTick = played.data.checks[1].tick;
    played.data.checks[1].sum ^= 1ull;
    Battle t(played.data.config);
    ReplayPlayer p(played.data, t);
    p.seekTo(badTick - 1);
    CHECK_EQ(p.mismatchTick(), -1);
    p.seekTo(badTick + 50);
    CHECK_EQ(p.mismatchTick(), badTick);
    p.seekTo(badTick - 1);  // 戻ると、まだ通っていない扱いになる
    CHECK_EQ(p.mismatchTick(), -1);
}

// ================= 条件 6: 終わりと reset =================
TEST(replay_player_step_returns_false_at_end_and_reset_repeats) {
    const Played played = playOffline(setup3v3(2, 2), true);
    Battle t(played.data.config);
    ReplayPlayer p(played.data, t);
    CHECK_EQ(p.tick(), 0);
    CHECK(!p.atEnd());
    int steps = 0;
    while (p.step()) ++steps;
    CHECK_EQ(steps, played.data.ticks);
    CHECK(p.atEnd());
    const int endTick = p.tick();
    const unsigned long long sum1 = battleChecksum(t);
    CHECK(!p.step());
    CHECK(!p.step());
    CHECK_EQ(p.tick(), endTick);
    CHECK(battleChecksum(t) == sum1);
    CHECK(sum1 == played.finalSum);
    p.reset();
    CHECK_EQ(p.tick(), 0);
    CHECK_EQ(p.mismatchTick(), -1);
    CHECK(!p.atEnd());
    runToEnd(p);
    CHECK_EQ(p.tick(), endTick);
    CHECK(battleChecksum(t) == sum1);
    CHECK_EQ(p.mismatchTick(), -1);
}
