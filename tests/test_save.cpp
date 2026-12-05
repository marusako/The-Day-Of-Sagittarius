// 段階 10: セーブ・ロード（Battle の snapshot/fromSnapshot、serializeSave/parseSave）。
// 仕様は docs/plans/06-revision.md の段階 10。
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "core/save.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

void fail(int line, const std::string& msg) { testing::reportFailure(__FILE__, line, msg); }
#define FAIL_MSG(msg) fail(__LINE__, (msg))

bool fleetEq(const Fleet& a, const Fleet& b) {
    return a.id == b.id && a.team == b.team && a.player == b.player && a.index == b.index &&
           a.ships == b.ships && a.pos.x == b.pos.x && a.pos.y == b.pos.y && a.dest.x == b.dest.x &&
           a.dest.y == b.dest.y && a.hasDest == b.hasDest && a.speedLevel == b.speedLevel &&
           a.missiles == b.missiles && a.alive == b.alive && a.missileCooldown == b.missileCooldown &&
           a.beamCarry == b.beamCarry && a.heading == b.heading && a.gathering == b.gathering && a.ordered == b.ordered &&
           a.beamTarget == b.beamTarget;
}

bool missileEq(const Missile& a, const Missile& b) {
    return a.team == b.team && a.pos.x == b.pos.x && a.pos.y == b.pos.y &&
           a.targetFleetId == b.targetFleetId && a.alive == b.alive && a.heading == b.heading &&
           a.lost == b.lost && a.travelled == b.travelled;
}

bool configEq(const BattleConfig& a, const BattleConfig& b) {
    if (a.playersPerTeam != b.playersPerTeam || a.enemyCheat != b.enemyCheat ||
        a.missileIntervalTicks != b.missileIntervalTicks)
        return false;
    for (int t = 0; t < 2; ++t) {
        if (a.allocation[t].speed != b.allocation[t].speed || a.allocation[t].defense != b.allocation[t].defense ||
            a.allocation[t].attack != b.allocation[t].attack)
            return false;
    }
    return true;
}

bool snapEq(const BattleSnapshot& a, const BattleSnapshot& b) {
    if (!configEq(a.config, b.config) || a.tickCount != b.tickCount || a.winner != b.winner) return false;
    if (a.fleets.size() != b.fleets.size() || a.missiles.size() != b.missiles.size())
        return false;
    for (size_t i = 0; i < a.fleets.size(); ++i)
        if (!fleetEq(a.fleets[i], b.fleets[i])) return false;
    for (size_t i = 0; i < a.missiles.size(); ++i)
        if (!missileEq(a.missiles[i], b.missiles[i])) return false;
    return true;
}

// 公開のアクセサ（fleets/missiles/tickCount/winner）だけで比べる。snapshot() を経由しない。
bool battleEq(const Battle& a, const Battle& b) {
    if (a.tickCount() != b.tickCount() || a.winner() != b.winner()) return false;
    if (a.fleets().size() != b.fleets().size() || a.missiles().size() != b.missiles().size())
        return false;
    for (size_t i = 0; i < a.fleets().size(); ++i)
        if (!fleetEq(a.fleets()[i], b.fleets()[i])) return false;
    for (size_t i = 0; i < a.missiles().size(); ++i)
        if (!missileEq(a.missiles()[i], b.missiles()[i])) return false;
    return true;
}

bool setupEq(const SetupConfig& a, const SetupConfig& b) {
    return a.playersChoice == b.playersChoice && a.nagatoMode == b.nagatoMode && a.allyAi == b.allyAi &&
           a.enemyAi == b.enemyAi && a.allocation.speed == b.allocation.speed &&
           a.allocation.defense == b.allocation.defense && a.allocation.attack == b.allocation.attack;
}

bool saveEq(const SaveData& a, const SaveData& b) {
    return setupEq(a.setup, b.setup) && snapEq(a.battle, b.battle) && a.selectedFleetId == b.selectedFleetId &&
           a.lastSquadronId == b.lastSquadronId && a.cameraCenter.x == b.cameraCenter.x &&
           a.cameraCenter.y == b.cameraCenter.y && a.cameraLocked == b.cameraLocked;
}

// 既定値と違う値を入れた SaveData。
SaveData mkSave(const BattleSnapshot& snap) {
    SaveData d;
    d.setup.playersChoice = 1;
    d.setup.nagatoMode = true;
    d.setup.allyAi = 0;
    d.setup.enemyAi = 0;
    d.setup.allocation = StatusAllocation{20, 30, 50};
    d.battle = snap;
    d.selectedFleetId = 2;
    d.lastSquadronId = 3;
    d.cameraCenter = Vec2{123.456789012345, 1.0 / 3.0 * 3000.0};
    d.cameraLocked = true;
    return d;
}

BattleConfig bloodyConfig() {
    // 毎 tick 撃ち合う状況づくりのため、発射間隔なし（段階 16 の既定は 60 tick）。
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
    c.missileIntervalTicks = 0;
    return c;
}

// ---- 状況づくり（公開 API だけ） ----

// 近づいて撃ち合い、ミサイルが飛んでいる途中で止める。
// 段階 41: ミサイルは分隊だけを撃てる。敵旗艦の横に敵分隊（id 2）、味方分隊（id 3）を置いて撃ち合う。
void fightInFlight(Battle& b) {
    CHECK_EQ(squadInPlaceOf(b, 1), 2);                                   // 敵分隊 (1000,400)、敵旗艦は +600
    CHECK(b.splitSquadron(0, 1));                                        // 味方分隊 id 3
    CHECK(moveTo(b, 0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + 100.0}));  // 敵分隊まで 100
    CHECK(b.warpFleet(3, Vec2{mapWidthFor(1) / 2.0 + 400.0, enemyBaseYFor(1) + 100.0}));  // 味方旗艦の円の外
    for (int i = 0; i < 3; ++i) {
        b.fireMissile(0, 2);
        b.fireMissile(1, 3);
        b.tick();
    }
    b.tick();
}

// 決着か打ち切りまで撃ち合う（段階 41: 旗艦を落とせるのはレーザーだけ）。
void fightToEnd(Battle& b) {
    CHECK(moveTo(b, 0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + 100.0}));
    for (int i = 0; i < 60 * kTicksPerSec && b.winner() == -1; ++i) {
        b.fireCannon(0, 1);
        b.fireCannon(1, 0);
        b.tick();
    }
}

// 同じだけ tick して、毎回（ある間隔で）完全一致することを確かめる。
void expectSameFuture(Battle& a, Battle& b, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        a.tick();
        b.tick();
        if (i % 25 == 0 || i == ticks - 1) {
            if (!battleEq(a, b)) {
                FAIL_MSG("tick " + std::to_string(i) + " 回後に状態が食い違った");
                return;
            }
        }
    }
    CHECK(snapEq(a.snapshot(), b.snapshot()));
}

// a の状態を snapshot 経由で b に移し、同じ未来をたどることを確かめる。
void expectRoundTrip(Battle& a, int ticksAfter = 400) {
    BattleSnapshot s = a.snapshot();
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, b));
    CHECK(battleEq(a, b));
    CHECK(snapEq(s, b.snapshot()));
    expectSameFuture(a, b, ticksAfter);
}

// 文字列経由の往復。
void expectSaveRoundTrip(Battle& a, int ticksAfter = 400) {
    SaveData d = mkSave(a.snapshot());
    std::string text = serializeSave(d);
    SaveData parsed;
    std::string err;
    CHECK(parseSave(text, parsed, &err));
    CHECK(saveEq(d, parsed));
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(parsed.battle, b));
    CHECK(battleEq(a, b));
    expectSameFuture(a, b, ticksAfter);
}

Battle makeFresh() { return Battle(fastConfig()); }
Battle makeFought() {
    Battle b(bloodyConfig());
    fightInFlight(b);
    return b;
}
Battle makeSquadrons() {
    Battle b(bloodyConfig());
    CHECK(b.splitSquadron(0, 2));
    CHECK(b.splitSquadron(1, 1));
    CHECK(!b.setSpeed(2, 1));
    CHECK(b.setDestination(3, Vec2{1734.5, 2422.25}));
    runSeconds(b, 2.0);
    CHECK(b.setDestination(0, Vec2{1400.0, 4800.0}));  // 移動途中（hasDest）で止める
    b.tick();
    return b;
}
// 分隊が撃破された状態（試合は続く）。
Battle makeWithDeadFleet() {
    Battle b(bloodyConfig());
    CHECK_EQ(squadInPlaceOf(b, 1), 2);  // 敵の分隊 id 2（敵旗艦の円の外）
    CHECK(moveTo(b, 0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + 100.0}));
    for (int i = 0; i < 20 * kTicksPerSec && F(b, 2).alive; ++i) {
        b.fireMissile(0, 2);
        b.tick();
    }
    CHECK(!F(b, 2).alive);
    CHECK_EQ(b.winner(), -1);
    return b;
}
Battle makeFinished() {
    // 段階 45: レーザーは攻撃の配分値に比例するので、双方とも攻撃を配分する（攻撃 0 では決着しない）。
    Battle b(makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100}));
    fightToEnd(b);
    CHECK(b.winner() != -1);
    return b;
}
// レーザーの線がつながっていて、ミサイルとレーザーのクールダウンが残っている状態。
Battle makeWithBeam() {
    BattleConfig c = fastConfig();
    c.allocation[0] = StatusAllocation{66, 0, 34};  // 段階 45: 攻撃 0 ではレーザーが当たらない。端数が出る配分（毎秒 113）
    c.missileIntervalTicks = 45;
    Battle b(c);
    CHECK_EQ(squadInPlaceOf(b, 1, 150.0), 2);  // 敵分隊 (1000,400)、敵旗艦はその 150 横
    CHECK(b.warpFleet(0, Vec2{mapWidthFor(1) / 2.0, enemyBaseYFor(1) + 200.0}));  // 敵分隊まで 200、敵旗艦まで 250
    CHECK(b.fireMissile(0, 2));
    CHECK(b.fireCannon(0, 1));
    b.tick();
    b.tick();
    CHECK_EQ(F(b, 0).beamTarget, 1);
    CHECK(F(b, 0).missileCooldown > 0);
    CHECK(F(b, 0).beamCarry > 0);  // 線が続いていて、端数が繰り越されている
    return b;
}
Battle makeCheat() {
    BattleConfig c = fastConfig();
    c.enemyCheat = true;
    Battle b(c);
    CHECK(b.setDestination(0, Vec2{1200.0, 2200.0}));
    runSeconds(b, 3.0);
    return b;
}
Battle make5v5() {
    Battle b(makeConfig(5, StatusAllocation{30, 30, 40}, StatusAllocation{50, 20, 30}));
    for (int i = 0; i < 5; ++i) CHECK(b.setDestination(i, Vec2{500.0 + 300.0 * i, 1700.0}));
    CHECK(b.setSpeed(2, 2));
    runSeconds(b, 5.0);
    CHECK(b.splitSquadron(0, 1));
    runSeconds(b, 1.0);
    return b;
}

// 手で組んだ大きな snapshot（15000 隻・ミサイル多数）。
BattleSnapshot makeBig(int missileCount) {
    Battle b(makeConfig(5, StatusAllocation{34, 33, 33}, StatusAllocation{20, 40, 40}));
    BattleSnapshot s = b.snapshot();
    for (Fleet& f : s.fleets) f.ships = 15000;
    int enemyId = -1, allyId = -1;
    for (const Fleet& f : s.fleets) {
        if (f.team == 1 && enemyId < 0) enemyId = f.id;
        if (f.team == 0 && allyId < 0) allyId = f.id;
    }
    for (int i = 0; i < missileCount; ++i) {
        Missile m;
        m.team = i % 2;
        m.pos = Vec2{100.0 + i * 0.37, 3000.0 - i * 0.11};
        m.targetFleetId = (m.team == 0) ? enemyId : allyId;
        m.alive = (i % 3 != 0);
        s.missiles.push_back(m);
    }
    s.tickCount = 123456;
    return s;
}

}  // namespace

// ---- snapshot / fromSnapshot の往復 ----

TEST(save_snapshot_roundtrip_fresh) {
    Battle a = makeFresh();
    expectRoundTrip(a);
}

TEST(save_snapshot_roundtrip_after_fighting_with_missiles_in_flight) {
    Battle a = makeFought();
    CHECK(aliveMissiles(a) > 0);
    CHECK(a.tickCount() > 0);
    expectRoundTrip(a);
}

TEST(save_snapshot_roundtrip_with_squadrons) {
    Battle a = makeSquadrons();
    CHECK(a.fleets().size() > 2);
    expectRoundTrip(a);
}

TEST(save_snapshot_roundtrip_with_destroyed_fleet) {
    Battle a = makeWithDeadFleet();
    expectRoundTrip(a);
}

TEST(save_snapshot_roundtrip_after_winner_decided) {
    Battle a = makeFinished();
    BattleSnapshot s = a.snapshot();
    CHECK_EQ(s.winner, a.winner());
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, b));
    CHECK_EQ(b.winner(), a.winner());
    expectSameFuture(a, b, 200);
}

TEST(save_snapshot_roundtrip_with_beam_and_cooldowns) {
    Battle a = makeWithBeam();
    BattleSnapshot s = a.snapshot();
    CHECK_EQ(s.fleets[0].beamTarget, 1);
    CHECK_EQ(s.config.missileIntervalTicks, 45);
    CHECK_EQ(s.fleets[0].missileCooldown, F(a, 0).missileCooldown);
    CHECK_EQ(s.fleets[0].beamCarry, F(a, 0).beamCarry);
    expectRoundTrip(a);
}

TEST(save_snapshot_roundtrip_cheat_on) {
    Battle a = makeCheat();
    BattleSnapshot s = a.snapshot();
    CHECK(s.config.enemyCheat);
    expectRoundTrip(a);
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, b));
    CHECK(b.isVisible(1, 0) == a.isVisible(1, 0));
    CHECK(b.isVisible(0, 1) == a.isVisible(0, 1));
}

TEST(save_snapshot_roundtrip_5v5) {
    Battle a = make5v5();
    CHECK(a.fleets().size() >= 10);
    expectRoundTrip(a);
}

TEST(save_snapshot_preserves_tickCount_and_settings) {
    Battle a = makeFought();
    BattleSnapshot s = a.snapshot();
    CHECK_EQ(s.tickCount, a.tickCount());
    CHECK_EQ(s.config.playersPerTeam, 1);
    CHECK_EQ(s.config.allocation[0].attack, 100);
    CHECK_EQ(s.config.allocation[1].attack, 100);
    CHECK(s.fleets.size() == a.fleets().size());
    CHECK(s.missiles.size() == a.missiles().size());
}

TEST(save_snapshot_is_a_copy_not_a_view) {
    Battle a = makeFought();
    BattleSnapshot before = a.snapshot();
    a.tick();
    a.tick();
    CHECK(!snapEq(before, a.snapshot()));  // 後から進めても、取った snapshot は変わらない
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(before, b));
    b.tick();
    CHECK(snapEq(before, before));
}

// ---- 不正な snapshot ----

namespace {
void expectRejected(const char* label, const std::function<void(BattleSnapshot&)>& mutate) {
    Battle src = makeFought();
    BattleSnapshot s = src.snapshot();
    mutate(s);
    Battle out = makeSquadrons();  // 別の状態を入れておき、触られないことを見る
    BattleSnapshot before = out.snapshot();
    bool ok = Battle::fromSnapshot(s, out);
    if (ok) FAIL_MSG(std::string("不正な snapshot が受け入れられた: ") + label);
    if (!snapEq(before, out.snapshot())) FAIL_MSG(std::string("false なのに out が変わった: ") + label);
}
}  // namespace

TEST(save_fromSnapshot_rejects_invalid_and_leaves_out_untouched) {
    expectRejected("fleets が空", [](BattleSnapshot& s) { s.fleets.clear(); });
    expectRejected("fleet.id が添字と違う", [](BattleSnapshot& s) { s.fleets[1].id = 7; });
    expectRejected("team が 2", [](BattleSnapshot& s) { s.fleets[0].team = 2; });
    expectRejected("team が -1", [](BattleSnapshot& s) { s.fleets[1].team = -1; });
    expectRejected("player が 0", [](BattleSnapshot& s) { s.fleets[0].player = 0; });
    expectRejected("player が人数超過", [](BattleSnapshot& s) { s.fleets[0].player = 9; });
    expectRejected("index が 0", [](BattleSnapshot& s) { s.fleets[0].index = 0; });
    expectRejected("ships が負", [](BattleSnapshot& s) { s.fleets[0].ships = -1; });
    expectRejected("ships が 15000 超", [](BattleSnapshot& s) { s.fleets[0].ships = kFleetShips + 1; });
    expectRejected("speedLevel が 5", [](BattleSnapshot& s) { s.fleets[0].speedLevel = 5; });
    expectRejected("speedLevel が -1", [](BattleSnapshot& s) { s.fleets[0].speedLevel = -1; });
    expectRejected("fleet.missiles が負", [](BattleSnapshot& s) { s.fleets[0].missiles = -1; });
    expectRejected("生きているのに ships が 0", [](BattleSnapshot& s) {
        s.fleets[0].alive = true;
        s.fleets[0].ships = 0;
    });
    expectRejected("pos が NaN", [](BattleSnapshot& s) {
        s.fleets[0].pos.x = std::numeric_limits<double>::quiet_NaN();
    });
    expectRejected("dest が無限大", [](BattleSnapshot& s) {
        s.fleets[0].dest.y = std::numeric_limits<double>::infinity();
    });
    expectRejected("missile の team が 2", [](BattleSnapshot& s) {
        s.missiles.push_back(Missile{2, Vec2{1, 1}, 0, true});
    });
    expectRejected("missile の目標が範囲外（大）", [](BattleSnapshot& s) {
        s.missiles.push_back(Missile{0, Vec2{1, 1}, 9999, true});
    });
    expectRejected("missile の目標が範囲外（負）", [](BattleSnapshot& s) {
        s.missiles.push_back(Missile{0, Vec2{1, 1}, -1, true});
    });
    expectRejected("missile の位置が NaN", [](BattleSnapshot& s) {
        s.missiles.push_back(Missile{0, Vec2{std::numeric_limits<double>::quiet_NaN(), 1}, 1, true});
    });
    expectRejected("missileCooldown が負", [](BattleSnapshot& s) { s.fleets[0].missileCooldown = -1; });
    expectRejected("beamCarry が負", [](BattleSnapshot& s) { s.fleets[1].beamCarry = -1; });
    expectRejected("beamTarget が -2", [](BattleSnapshot& s) { s.fleets[0].beamTarget = -2; });
    expectRejected("beamTarget が艦隊数と同じ（範囲外）", [](BattleSnapshot& s) {
        s.fleets[0].beamTarget = static_cast<int>(s.fleets.size());
    });
    expectRejected("beamTarget が大きすぎる", [](BattleSnapshot& s) { s.fleets[1].beamTarget = 4242; });
    expectRejected("winner が 2", [](BattleSnapshot& s) { s.winner = 2; });
    expectRejected("winner が -2", [](BattleSnapshot& s) { s.winner = -2; });
    expectRejected("tickCount が負", [](BattleSnapshot& s) { s.tickCount = -1; });
    expectRejected("playersPerTeam が 0", [](BattleSnapshot& s) { s.config.playersPerTeam = 0; });
    expectRejected("playersPerTeam が大きすぎる", [](BattleSnapshot& s) { s.config.playersPerTeam = 100; });
    expectRejected("playersPerTeam が 2", [](BattleSnapshot& s) { s.config.playersPerTeam = 2; });
    expectRejected("playersPerTeam が 4", [](BattleSnapshot& s) { s.config.playersPerTeam = 4; });
    expectRejected("配分の合計が 100 でない", [](BattleSnapshot& s) {
        s.config.allocation[0] = StatusAllocation{50, 50, 50};
    });
    expectRejected("配分に負の値", [](BattleSnapshot& s) {
        s.config.allocation[1] = StatusAllocation{-10, 60, 50};
    });
}

TEST(save_fromSnapshot_accepts_valid_beamTarget_and_zero_cooldowns) {
    Battle src = makeFought();
    BattleSnapshot s = src.snapshot();
    s.fleets[0].beamTarget = 1;
    s.fleets[1].beamTarget = -1;
    s.fleets[0].missileCooldown = 0;
    s.fleets[0].beamCarry = 0;
    Battle out(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, out));
    CHECK_EQ(F(out, 0).beamTarget, 1);
    CHECK_EQ(F(out, 1).beamTarget, -1);
}

TEST(save_fromSnapshot_accepts_the_valid_snapshot_used_for_rejection_tests) {
    Battle src = makeFought();
    Battle out(BattleConfig{});
    CHECK(Battle::fromSnapshot(src.snapshot(), out));
}

// ---- serializeSave / parseSave ----

TEST(save_text_roundtrip_exact_for_various_states) {
    Battle s0 = makeFresh();
    Battle s1 = makeFought();
    Battle s2 = makeSquadrons();
    Battle s3 = makeWithDeadFleet();
    Battle s4 = makeFinished();
    Battle s5 = makeCheat();
    Battle s6 = make5v5();
    Battle s7 = makeWithBeam();
    expectSaveRoundTrip(s0);
    expectSaveRoundTrip(s1);
    expectSaveRoundTrip(s2);
    expectSaveRoundTrip(s3);
    expectSaveRoundTrip(s4, 100);
    expectSaveRoundTrip(s5);
    expectSaveRoundTrip(s6);
    expectSaveRoundTrip(s7);
}

TEST(save_text_is_deterministic_and_stable) {
    Battle a = makeFought();
    SaveData d = mkSave(a.snapshot());
    std::string t1 = serializeSave(d);
    std::string t2 = serializeSave(d);
    CHECK(t1 == t2);
    CHECK(!t1.empty());
    SaveData p;
    std::string err;
    CHECK(parseSave(t1, p, &err));
    CHECK(serializeSave(p) == t1);  // 読んで書き直しても同じ文字列
}

TEST(save_text_doubles_roundtrip_exactly) {
    Battle a = makeFought();
    BattleSnapshot s = a.snapshot();
    s.fleets[0].pos = Vec2{0.1, 1.0 / 3.0};
    s.fleets[0].dest = Vec2{0.7, 2.0 / 3.0};
    s.fleets[0].hasDest = true;
    s.fleets[1].pos = Vec2{std::nextafter(mapWidthFor(1), 0.0), std::nextafter(mapHeightFor(1), 0.0)};
    s.fleets[1].dest = Vec2{1e-7, 0.1 + 0.2};
    s.fleets[1].hasDest = true;
    s.missiles.push_back(Missile{0, Vec2{1.0e9 + 0.125, 123456789.12345679}, 1, true});
    s.missiles.push_back(Missile{1, Vec2{0.1 * 3, 1.0e-300 * 1e290}, 0, false});
    s.tickCount = 2000000000;
    SaveData d = mkSave(s);
    d.cameraCenter = Vec2{0.1, 1.0e9 + 0.125};
    SaveData p;
    std::string err;
    if (!parseSave(serializeSave(d), p, &err)) {
        FAIL_MSG("parseSave が失敗: " + err);
        return;
    }
    CHECK(saveEq(d, p));
    CHECK(p.battle.fleets[0].pos.x == 0.1);
    CHECK(p.battle.fleets[0].pos.y == 1.0 / 3.0);
    CHECK(p.cameraCenter.y == 1.0e9 + 0.125);
}

TEST(save_text_big_15000_ships_and_many_missiles) {
    BattleSnapshot s = makeBig(3000);
    SaveData d = mkSave(s);
    std::string text = serializeSave(d);
    SaveData p;
    std::string err;
    if (!parseSave(text, p, &err)) {
        FAIL_MSG("parseSave が失敗: " + err);
        return;
    }
    CHECK(saveEq(d, p));
    CHECK_EQ(p.battle.missiles.size(), static_cast<size_t>(3000));
    CHECK_EQ(p.battle.fleets[0].ships, 15000);
    Battle b(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, b));
    CHECK_EQ(b.missiles().size(), static_cast<size_t>(3000));
}

namespace {
std::string withCrlf(const std::string& t) {
    std::string r;
    for (char c : t) {
        if (c == '\n') r += '\r';
        r += c;
    }
    return r;
}
}  // namespace

TEST(save_text_accepts_crlf) {
    Battle a = makeSquadrons();
    SaveData d = mkSave(a.snapshot());
    std::string text = withCrlf(serializeSave(d));
    CHECK(text.find("\r\n") != std::string::npos);
    SaveData p;
    std::string err;
    CHECK(parseSave(text, p, &err));
    CHECK(saveEq(d, p));
}

TEST(save_text_accepts_trailing_blank_lines) {
    Battle a = makeFought();
    SaveData d = mkSave(a.snapshot());
    std::string base = serializeSave(d);
    for (const std::string& tail : {std::string("\n"), std::string("\n\n\n"), std::string("\r\n\r\n")}) {
        SaveData p;
        std::string err;
        CHECK(parseSave(base + tail, p, &err));
        CHECK(saveEq(d, p));
    }
}

namespace {
struct ParseFixture {
    Battle src = makeFought();
    std::string text = serializeSave(mkSave(src.snapshot()));
    // out に別の状態を入れておく。失敗しても変わらないことを見る。
    Battle other = makeSquadrons();
    SaveData out = mkSave(other.snapshot());
    SaveData before = out;
};

void expectParseFails(const char* label, const std::string& text) {
    ParseFixture f;
    std::string err;
    bool ok = parseSave(text, f.out, &err);
    if (ok) FAIL_MSG(std::string("読めてしまった: ") + label);
    if (!saveEq(f.before, f.out)) FAIL_MSG(std::string("false なのに out が変わった: ") + label);
    if (!ok && err.empty()) FAIL_MSG(std::string("error が空: ") + label);
}

std::string firstLine(const std::string& t) { return t.substr(0, t.find('\n')); }
std::string restAfterFirstLine(const std::string& t) {
    size_t p = t.find('\n');
    return p == std::string::npos ? std::string() : t.substr(p);  // 先頭は '\n'
}
}  // namespace

TEST(save_parse_rejects_empty_and_blank_input) {
    expectParseFails("空文字", "");
    expectParseFails("改行だけ", "\n");
    expectParseFails("空白行だけ", "\n\n\n");
}

TEST(save_parse_rejects_wrong_first_line) {
    ParseFixture f;
    expectParseFails("先頭行が別物", "TDOS-LOAD 1" + restAfterFirstLine(f.text));
    expectParseFails("先頭行が空", restAfterFirstLine(f.text));
    expectParseFails("先頭行を削った", restAfterFirstLine(f.text).substr(1));
    expectParseFails("設定ファイルの内容", "format=2\nvolume.master=5\n");
    CHECK(firstLine(f.text) == "TDOS-SAVE 10" || firstLine(f.text) == "TDOS-SAVE 10\r");
}

TEST(save_parse_rejects_other_version) {
    ParseFixture f;
    std::string first = firstLine(f.text);
    // 前提: 先頭行に版数（数字）が含まれる。最後の数字の並びを別の版数に置き換える。
    size_t end = first.find_last_of("0123456789");
    if (end == std::string::npos) {
        FAIL_MSG("先頭行に版数（数字）が無い: " + first);
        return;
    }
    size_t begin = end;
    while (begin > 0 && std::isdigit(static_cast<unsigned char>(first[begin - 1]))) --begin;
    for (const char* v : {"0", "99", "999999"}) {
        std::string changed = first.substr(0, begin) + v + first.substr(end + 1);
        if (changed == first) continue;
        expectParseFails((std::string("版数 ") + v).c_str(), changed + restAfterFirstLine(f.text));
    }
}

TEST(save_parse_rejects_truncated_input) {
    ParseFixture f;
    const std::string& t = f.text;
    CHECK(t.size() > 100);
    expectParseFails("先頭行だけ", firstLine(t));
    expectParseFails("先頭行と改行だけ", firstLine(t) + "\n");
    for (int tenth = 1; tenth <= 9; ++tenth) {
        size_t cut = t.size() * static_cast<size_t>(tenth) / 10;
        expectParseFails(("途中で切れた " + std::to_string(tenth) + "/10").c_str(), t.substr(0, cut));
    }
    // 行の区切りで切る（最後の何行かが無い）。
    std::string trimmed = t;
    while (!trimmed.empty() && trimmed.back() == '\n') trimmed.pop_back();
    for (int lines = 1; lines <= 3; ++lines) {
        size_t p = trimmed.find_last_of('\n');
        if (p == std::string::npos) break;
        trimmed = trimmed.substr(0, p);
        expectParseFails(("最後の " + std::to_string(lines) + " 行が無い").c_str(), trimmed + "\n");
    }
}

TEST(save_parse_rejects_non_numeric_values) {
    ParseFixture f;
    const std::string& t = f.text;
    // 各行の最後の区切り（空白・'='・','）以降が数値なら、それを "abc" にして読めないことを見る。
    size_t pos = t.find('\n') + 1;  // 先頭行は版数の検査で見る
    int tested = 0;
    while (pos < t.size()) {
        size_t eol = t.find('\n', pos);
        if (eol == std::string::npos) eol = t.size();
        std::string line = t.substr(pos, eol - pos);
        while (!line.empty() && line.back() == '\r') line.pop_back();
        size_t sep = line.find_last_of(" \t=,");
        std::string tok = sep == std::string::npos ? line : line.substr(sep + 1);
        bool numeric = !tok.empty() && tok.find_first_not_of("+-.0123456789eE") == std::string::npos;
        if (numeric) {
            std::string mutated = t.substr(0, pos) +
                                  (sep == std::string::npos ? std::string() : line.substr(0, sep + 1)) + "abc" +
                                  t.substr(eol);
            expectParseFails(("数値でない値（行 " + line + "）").c_str(), mutated);
            ++tested;
        }
        pos = eol + 1;
    }
    CHECK(tested > 5);
}

TEST(save_parse_rejects_contradictory_content) {
    // serializeSave は書式だけを担当し、検証は読む側（parseSave）が fromSnapshot と同じ基準で行う。
    auto bad = [](const char* label, const std::function<void(BattleSnapshot&)>& mutate) {
        Battle src = makeFought();
        BattleSnapshot s = src.snapshot();
        mutate(s);
        expectParseFails(label, serializeSave(mkSave(s)));
    };
    bad("fleet.id が添字と違う", [](BattleSnapshot& s) { s.fleets[1].id = 7; });
    bad("team が 2", [](BattleSnapshot& s) { s.fleets[0].team = 2; });
    bad("ships が負", [](BattleSnapshot& s) { s.fleets[0].ships = -5; });
    bad("ships が 15000 超", [](BattleSnapshot& s) { s.fleets[0].ships = kFleetShips + 1; });
    bad("speedLevel が範囲外", [](BattleSnapshot& s) { s.fleets[0].speedLevel = 9; });
    bad("missile の目標が存在しない", [](BattleSnapshot& s) {
        s.missiles.push_back(Missile{0, Vec2{1, 1}, 4242, true});
    });
    bad("missileCooldown が負", [](BattleSnapshot& s) { s.fleets[0].missileCooldown = -1; });
    bad("beamTarget が範囲外", [](BattleSnapshot& s) { s.fleets[0].beamTarget = 4242; });
    bad("winner が範囲外", [](BattleSnapshot& s) { s.winner = 5; });
    bad("tickCount が負", [](BattleSnapshot& s) { s.tickCount = -3; });
    bad("playersPerTeam が 2", [](BattleSnapshot& s) { s.config.playersPerTeam = 2; });
    bad("playersPerTeam が 0", [](BattleSnapshot& s) { s.config.playersPerTeam = 0; });
    bad("配分の合計が 100 でない", [](BattleSnapshot& s) {
        s.config.allocation[0] = StatusAllocation{1, 1, 1};
    });
    bad("fleets が空", [](BattleSnapshot& s) { s.fleets.clear(); });
}

TEST(save_parse_error_is_filled_on_failure_and_out_unchanged) {
    Battle other = makeSquadrons();
    SaveData out = mkSave(other.snapshot());
    SaveData before = out;
    std::string err = "";
    CHECK(!parseSave("", out, &err));
    CHECK(!err.empty());
    CHECK(saveEq(before, out));
    std::string err2;
    CHECK(!parseSave("garbage\nline2\n", out, &err2));
    CHECK(!err2.empty());
    CHECK(saveEq(before, out));
}

TEST(save_parse_accepts_null_error_pointer) {
    Battle other = makeSquadrons();
    SaveData out = mkSave(other.snapshot());
    SaveData before = out;
    CHECK(!parseSave("", out, nullptr));
    CHECK(saveEq(before, out));
    SaveData good = mkSave(makeFought().snapshot());
    SaveData p;
    CHECK(parseSave(serializeSave(good), p, nullptr));
    CHECK(saveEq(good, p));
}

TEST(save_parse_ends_with_END_line_and_missing_END_is_rejected) {
    ParseFixture f;
    std::string t = f.text;
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
    size_t p = t.find_last_of('\n');
    CHECK(p != std::string::npos);
    CHECK(t.substr(p + 1) == "END");
    expectParseFails("END 行が無い", t.substr(0, p + 1));
}

TEST(save_extra_fields_roundtrip_each_value) {
    Battle a = makeFought();
    for (int locked = 0; locked < 2; ++locked) {
        for (int sel : {-1, 0, 5}) {
            SaveData d = mkSave(a.snapshot());
            d.cameraLocked = locked != 0;
            d.selectedFleetId = sel;
            d.lastSquadronId = -1;
            d.setup.nagatoMode = locked != 0;
            d.setup.playersChoice = locked ? 0 : 2;
            d.cameraCenter = Vec2{-0.5, 3999.9999999999995};
            SaveData p;
            std::string err;
            CHECK(parseSave(serializeSave(d), p, &err));
            CHECK(saveEq(d, p));
        }
    }
}

TEST(save_parse_failure_then_success_overwrites_out) {
    Battle src = makeFought();
    SaveData d = mkSave(src.snapshot());
    Battle other = makeSquadrons();
    SaveData out = mkSave(other.snapshot());
    out.selectedFleetId = 99;
    std::string err;
    CHECK(parseSave(serializeSave(d), out, &err));
    CHECK(saveEq(d, out));
}

// ---- 段階 16: 版 2 → 段階 20: 版 3 ----

TEST(save_first_line_is_version_8) {
    Battle a = makeFought();
    std::string t = serializeSave(mkSave(a.snapshot()));
    CHECK(t.rfind("TDOS-SAVE 10\n", 0) == 0);
}

TEST(save_version7_is_rejected_with_old_format_message) {
    ParseFixture f;
    std::string text = "TDOS-SAVE 7" + restAfterFirstLine(f.text);
    std::string err;
    CHECK(!parseSave(text, f.out, &err));
    CHECK(err.find("旧形式") != std::string::npos);
    CHECK(saveEq(f.before, f.out));
}

TEST(save_beamCarry_roundtrips_through_snapshot_and_text) {
    Battle a = makeWithBeam();
    BattleSnapshot s = a.snapshot();
    CHECK(s.fleets[0].beamCarry > 0);
    CHECK_EQ(s.fleets[0].beamCarry, F(a, 0).beamCarry);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK_EQ(F(r, 0).beamCarry, F(a, 0).beamCarry);
    SaveData p;
    std::string err;
    CHECK(parseSave(serializeSave(mkSave(s)), p, &err));
    CHECK_EQ(p.battle.fleets[0].beamCarry, s.fleets[0].beamCarry);
    // 往復したあとも同じ未来（繰り越しが保たれている）
    for (int i = 0; i < 60; ++i) {
        a.tick();
        r.tick();
        CHECK_EQ(F(r, 1).ships, F(a, 1).ships);
        CHECK_EQ(F(r, 0).beamCarry, F(a, 0).beamCarry);
    }
}

TEST(save_version6_is_rejected_with_old_format_message) {
    ParseFixture f;
    std::string text = "TDOS-SAVE 6" + restAfterFirstLine(f.text);
    std::string err;
    CHECK(!parseSave(text, f.out, &err));
    CHECK(err.find("旧形式のセーブデータです（この版では読めません）") != std::string::npos);
    CHECK(saveEq(f.before, f.out));
}

TEST(save_version1_is_rejected_with_old_format_message) {
    ParseFixture f;
    std::string text = "TDOS-SAVE 1" + restAfterFirstLine(f.text);
    std::string err;
    CHECK(!parseSave(text, f.out, &err));
    CHECK(err.find("旧形式") != std::string::npos);
    CHECK(saveEq(f.before, f.out));
    // 先頭行だけでも同じ
    std::string err2;
    CHECK(!parseSave("TDOS-SAVE 1\n", f.out, &err2));
    CHECK(err2.find("旧形式") != std::string::npos);
    CHECK(saveEq(f.before, f.out));
}

TEST(save_version2_is_rejected_with_old_format_message) {
    ParseFixture f;
    std::string text = "TDOS-SAVE 2" + restAfterFirstLine(f.text);
    std::string err;
    CHECK(!parseSave(text, f.out, &err));
    CHECK(err.find("旧形式") != std::string::npos);
    CHECK(saveEq(f.before, f.out));
}

TEST(save_version3_is_rejected_with_old_format_message) {
    ParseFixture f;
    std::string text = "TDOS-SAVE 3" + restAfterFirstLine(f.text);
    std::string err;
    CHECK(!parseSave(text, f.out, &err));
    CHECK(err.find("旧形式のセーブデータです（この版では読めません）") != std::string::npos);
    CHECK(saveEq(f.before, f.out));
    std::string err2;
    CHECK(!parseSave("TDOS-SAVE 3\n", f.out, &err2));
    CHECK(err2.find("旧形式") != std::string::npos);
}

TEST(save_heading_and_gathering_roundtrip_via_snapshot_and_text) {
    Battle b(makeConfig(1, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.warpFleet(2, Vec2{1500.0, 2200.0}));
    CHECK(b.setDestination(0, Vec2{mapWidthFor(1) / 2.0 + 500.0, allyBaseYFor(1) - 600.0}));
    CHECK(b.orderGather(2));
    runSeconds(b, 1.0);
    CHECK(F(b, 0).heading != -std::acos(-1.0) / 2);  // 動いて向きが変わっている
    CHECK(F(b, 2).gathering);
    BattleSnapshot s = b.snapshot();
    CHECK(near(s.fleets[0].heading, F(b, 0).heading, 0.0));
    CHECK(s.fleets[2].gathering);
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(F(r, 0).heading == F(b, 0).heading);
    CHECK(F(r, 2).gathering);
    SaveData d = mkSave(s);
    std::string t = serializeSave(d);
    SaveData p;
    std::string err;
    CHECK(parseSave(t, p, &err));
    CHECK(p.battle.fleets[0].heading == s.fleets[0].heading);
    CHECK(p.battle.fleets[2].heading == s.fleets[2].heading);
    CHECK(p.battle.fleets[2].gathering);
    CHECK(!p.battle.fleets[0].gathering);
    CHECK(serializeSave(p) == t);
}

TEST(save_fromSnapshot_rejects_non_finite_heading) {
    expectRejected("heading が NaN", [](BattleSnapshot& s) {
        s.fleets[0].heading = std::numeric_limits<double>::quiet_NaN();
    });
    expectRejected("heading が無限大", [](BattleSnapshot& s) {
        s.fleets[1].heading = std::numeric_limits<double>::infinity();
    });
}

TEST(save_text_roundtrip_with_beam_cooldowns_and_interval_is_identical_string) {
    Battle a = makeWithBeam();
    SaveData d = mkSave(a.snapshot());
    std::string t1 = serializeSave(d);
    SaveData p;
    std::string err;
    CHECK(parseSave(t1, p, &err));
    CHECK(saveEq(d, p));
    CHECK_EQ(p.battle.fleets[0].beamTarget, 1);
    CHECK_EQ(p.battle.config.missileIntervalTicks, 45);
    CHECK_EQ(serializeSave(p), t1);
}

TEST(save_text_beamTarget_roundtrip_exactly) {
    Battle a = makeFought();
    BattleSnapshot s = a.snapshot();
    s.fleets[0].beamTarget = 1;
    s.fleets[1].beamTarget = 0;
    s.fleets[0].missileCooldown = 17;
    s.fleets[0].beamCarry = 9;
    SaveData d = mkSave(s);
    SaveData p;
    std::string err;
    CHECK(parseSave(serializeSave(d), p, &err));
    CHECK(saveEq(d, p));
    CHECK_EQ(p.battle.fleets[0].beamTarget, 1);
    CHECK_EQ(p.battle.fleets[1].beamTarget, 0);
    CHECK_EQ(p.battle.fleets[0].beamCarry, 9);
}

TEST(save_text_has_no_shell_lines) {
    Battle a = makeWithBeam();
    std::string t = serializeSave(mkSave(a.snapshot()));
    CHECK(t.find("shell") == std::string::npos);
    CHECK(t.find("Shell") == std::string::npos);
}
