// 段階 5: 旧型 AI（src/core/ai.h）。runAi と AiRunner を、公開の形だけで確かめる。
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
// (team, player, index) の生きている艦隊の id。なければ -1。
int idOf(const Battle& b, int team, int player, int index) {
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && f.index == index) return f.id;
    return -1;
}

int sumShips(const Battle& b) {
    int n = 0;
    for (const Fleet& f : b.fleets()) n += f.ships;
    return n;
}

bool sameFleet(const Fleet& a, const Fleet& b) {
    return a.id == b.id && a.team == b.team && a.player == b.player && a.index == b.index &&
           a.ships == b.ships && near(a.pos.x, b.pos.x) && near(a.pos.y, b.pos.y) &&
           a.hasDest == b.hasDest && near(a.dest.x, b.dest.x) && near(a.dest.y, b.dest.y) &&
           a.speedLevel == b.speedLevel && a.missiles == b.missiles && a.alive == b.alive;
}

// 味方の生きている艦隊すべてを、敵の射程内（距離 250）の見える位置まで動かす。
void approachEnemy(Battle& b) {
    // 重ならない仕様で押し離されないよう、艦隊ごとに 40 ずつ横にずらす。
    int k = 0;
    for (const Fleet& f : b.fleets())
        if (f.team == 0 && f.alive) CHECK(moveTo(b, f.id, Vec2{mapWidthFor(1) / 2.0 + 40.0 * k++, enemyBaseYFor(1) + 250.0}));
}
}  // namespace

// ---- 定数 ----

TEST(ai_tuning_constants) {
    CHECK_EQ(kAiIntervalTicks, 10);
    CHECK_EQ(kAiScoutCount, 3);
}

// ---- runAi: 偵察分隊の切り出し ----

TEST(ai_runAi_splits_scouts_from_lone_flagship) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    CHECK_EQ(aliveFleets(b, 0, 1), 4);
    CHECK_EQ(F(b, 0).ships, kFleetShips);  // 分隊は親から引かない
    CHECK_EQ(F(b, 0).ships, 15000);
    for (int idx = 2; idx <= 4; ++idx) {
        int id = idOf(b, 0, 1, idx);
        CHECK(id >= 0);
        if (id >= 0) CHECK_EQ(F(b, id).ships, 1);
    }
    CHECK_EQ(aliveFleets(b, 1, 1), 1);  // 敵側は触らない
    CHECK_EQ(F(b, 1).ships, kFleetShips);
}

TEST(ai_runAi_does_not_split_again) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    runAi(b, 0, 1);
    runAi(b, 0, 1);
    CHECK_EQ(aliveFleets(b, 0, 1), 4);
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(ai_runAi_does_not_split_when_squadrons_already_exist) {
    Battle b(BattleConfig{});
    CHECK(b.splitSquadron(0, 1));
    runAi(b, 0, 1);
    CHECK_EQ(aliveFleets(b, 0, 1), 2);
    CHECK_EQ(F(b, 0).ships, kFleetShips);
}

// ---- runAi: 速度と目的地（見えている敵がいない）----

TEST(ai_runAi_speeds_flagship_2_squadron_5) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    CHECK_EQ(F(b, 0).speedLevel, 2);
    for (int idx = 2; idx <= 4; ++idx) {
        int id = idOf(b, 0, 1, idx);
        CHECK(id >= 0);
        if (id >= 0) CHECK_EQ(F(b, id).speedLevel, 5);  // 分隊は tune.squadSpeed（既定 5）
    }
}

TEST(ai_runAi_team0_scouts_head_to_enemy_base_spread_in_x) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    for (int idx = 2; idx <= 4; ++idx) {
        int id = idOf(b, 0, 1, idx);
        CHECK(id >= 0);
        if (id < 0) continue;
        int k = ((idx - 2) % kAiScoutCount) + 1;
        CHECK(F(b, id).hasDest);
        CHECK(near(F(b, id).dest.x, mapWidthFor(1) * k / (kAiScoutCount + 1)));
        CHECK(near(F(b, id).dest.y, enemyBaseYFor(1)));
    }
}

TEST(ai_runAi_team1_scouts_head_to_enemy_base_spread_in_x) {
    Battle b(BattleConfig{});
    runAi(b, 1, 1);
    CHECK_EQ(aliveFleets(b, 1, 1), 4);
    for (int idx = 2; idx <= 4; ++idx) {
        int id = idOf(b, 1, 1, idx);
        CHECK(id >= 0);
        if (id < 0) continue;
        int k = ((idx - 2) % kAiScoutCount) + 1;
        CHECK(F(b, id).hasDest);
        CHECK(near(F(b, id).dest.x, mapWidthFor(1) * k / (kAiScoutCount + 1)));
        CHECK(near(F(b, id).dest.y, allyBaseYFor(1)));
    }
}

TEST(ai_runAi_flagship_advances_straight_to_enemy_base_when_no_enemy_visible) {
    // 見えている敵がいなければ、旗艦も自分の x のまま敵の本拠 y へ前進する（膠着の防止）
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    CHECK(F(b, 0).hasDest);
    CHECK(near(F(b, 0).dest.x, F(b, 0).pos.x));
    CHECK(near(F(b, 0).dest.y, enemyBaseYFor(1)));
    CHECK_EQ(F(b, 0).speedLevel, 2);
    Battle c(BattleConfig{});
    runAi(c, 1, 1);
    int flag = idOf(c, 1, 1, 1);
    CHECK(flag >= 0);
    if (flag >= 0) {
        CHECK(F(c, flag).hasDest);
        CHECK(near(F(c, flag).dest.x, F(c, flag).pos.x));
        CHECK(near(F(c, flag).dest.y, allyBaseYFor(1)));
    }
}

TEST(ai_runAi_issues_no_missiles_when_nothing_visible) {
    Battle b(BattleConfig{});
    runAi(b, 0, 1);
    CHECK_EQ(aliveMissiles(b), 0);
    for (const Fleet& f : b.fleets())
        if (f.team == 0 && f.index == 1) CHECK_EQ(f.missiles, 20);  // 500 隻の偵察分隊は 0 発なので親の弾は減らない
}

// ---- runAi: 見えている敵 ----

TEST(ai_runAi_heads_to_visible_enemy_position_including_flagship) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, kAiScoutCount));  // runAi に分隊切り出しをさせない
    approachEnemy(b);
    Vec2 enemy = F(b, 1).pos;
    runAi(b, 0, 1);
    for (const Fleet& f : b.fleets()) {
        if (f.team != 0 || !f.alive) continue;
        CHECK(f.hasDest);
        CHECK(near(f.dest.x, enemy.x));
        CHECK(near(f.dest.y, enemy.y));
    }
}

TEST(ai_runAi_fires_one_missile_per_fleet_when_in_range) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, kAiScoutCount));
    int enemySq = squadInPlaceOf(b, 1);  // 段階 41: ミサイルの目標は分隊
    approachEnemy(b);
    int before = F(b, 0).missiles;
    CHECK(before > 0);
    std::vector<int> mBefore;
    for (const Fleet& f : b.fleets()) mBefore.push_back(f.missiles);
    int firedBefore = aliveMissiles(b);
    runAi(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, before - 1);  // 1 回の呼び出しで 1 発まで
    CHECK(aliveMissiles(b) > firedBefore);
    CHECK_EQ(b.missiles().back().targetFleetId, enemySq);
    for (const Fleet& f : b.fleets()) {
        if (f.team != 0) continue;
        int d = mBefore[static_cast<size_t>(f.id)] - f.missiles;
        CHECK(d == 0 || d == 1);
    }
    CHECK_EQ(F(b, 1).missiles, 20);  // 敵は撃っていない
}

TEST(ai_runAi_respects_missile_cooldown) {
    // 段階 16: runAi の発射も fireMissile を使うので、発射間隔（クールダウン）に従う。
    BattleConfig c = fastConfig();
    c.missileIntervalTicks = 60;
    Battle b(c);
    CHECK(b.splitSquadron(0, kAiScoutCount));
    int enemySq = squadInPlaceOf(b, 1);
    Vec2 sp = F(b, enemySq).pos;
    CHECK(b.splitSquadron(1, 1));  // 1 発目で目標が沈むので、次の目標をもう 1 つ用意する
    CHECK(b.warpFleet(b.fleets().back().id, Vec2{sp.x + 40.0, sp.y}));
    approachEnemy(b);
    int before = F(b, 0).missiles;
    runAi(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, before - 1);
    runAi(b, 0, 1);
    runAi(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, before - 1);  // クールダウン中は撃たない
    for (int i = 0; i < 60; ++i) b.tick();
    runAi(b, 0, 1);
    CHECK_EQ(F(b, 0).missiles, before - 2);
}

TEST(ai_runAi_cheating_enemy_sees_far_but_cannot_fire_out_of_range) {
    BattleConfig c = fastConfig();
    c.enemyCheat = true;
    Battle b(c);  // 距離 allyBaseYFor(1) - enemyBaseYFor(1) で、team 1 からは見える
    runAi(b, 1, 1);
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 1).missiles, 40);  // 偵察分隊（500 隻）は 0 発なので親の弾は減らない
    for (const Fleet& f : b.fleets()) {
        if (f.team != 1) continue;
        CHECK(f.hasDest);
        CHECK(near(f.dest.x, mapWidthFor(1) / 2.0));
        CHECK(near(f.dest.y, allyBaseYFor(1)));  // 味方旗艦の現在位置
    }
}

// ---- runAi: 異常系 ----

TEST(ai_runAi_nonexistent_player_or_team_does_nothing) {
    Battle b(BattleConfig{});
    std::vector<Fleet> before = b.fleets();
    runAi(b, 0, 3);
    runAi(b, 1, 0);
    runAi(b, 2, 1);
    runAi(b, -1, 1);
    CHECK_EQ(b.fleets().size(), before.size());
    for (size_t i = 0; i < before.size(); ++i) CHECK(sameFleet(before[i], b.fleets()[i]));
}

TEST(ai_runAi_out_of_missiles_does_not_crash_or_go_negative) {
    Battle b(fastConfig());
    CHECK(b.splitSquadron(0, kAiScoutCount));
    int enemySq = squadInPlaceOf(b, 1);
    approachEnemy(b);
    // 当たると目標が沈むので、tick を進めずに（間隔 0）撃ち切る。目標は生きたまま runAi を呼べる。
    for (int i = 0; i < 100; ++i)
        for (const Fleet& f : b.fleets())
            if (f.team == 0 && f.alive) b.fireMissile(f.id, enemySq);
    for (const Fleet& f : b.fleets())
        if (f.team == 0) CHECK_EQ(f.missiles, 0);
    CHECK(F(b, 1).alive);
    CHECK(F(b, enemySq).alive);
    runAi(b, 0, 1);
    for (const Fleet& f : b.fleets())
        if (f.team == 0) CHECK_EQ(f.missiles, 0);
}

TEST(ai_runAi_ignores_dead_fleets) {
    Battle b(makeConfig(1, StatusAllocation{50, 0, 50}, StatusAllocation{0, 0, 100}));
    CHECK(b.splitSquadron(0, 2));  // 味方 id 0, 2, 3
    CHECK(moveTo(b, 2, Vec2{2500.0, 1300.0}));
    for (int i = 0; i < 40 && F(b, 2).alive; ++i) {
        b.fireMissile(1, 2);
        runSeconds(b, 3.0);
    }
    CHECK(!F(b, 2).alive);
    Fleet dead = F(b, 2);
    runAi(b, 0, 1);
    CHECK(sameFleet(dead, F(b, 2)));  // 死んだ艦隊は触らない
    CHECK_EQ(aliveFleets(b, 0, 1), 2);
}

TEST(ai_runAi_touches_only_given_team_and_player) {
    BattleConfig c;
    c.playersPerTeam = 3;
    Battle b(c);
    std::vector<Fleet> before = b.fleets();
    runAi(b, 0, 2);
    CHECK_EQ(aliveFleets(b, 0, 2), 4);
    for (const Fleet& f : before) {
        if (f.team == 0 && f.player == 2) continue;
        CHECK(sameFleet(f, F(b, f.id)));
    }
    size_t expected = before.size() + 3;
    CHECK_EQ(b.fleets().size(), expected);
}

// ---- AiRunner ----

TEST(ai_runner_acts_only_on_interval_ticks) {
    SetupConfig sc;
    sc.playersChoice = 0;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    CHECK_EQ(b.tickCount(), 0);
    runner.update(b);  // tick 0 は 10 の倍数
    CHECK_EQ(aliveFleets(b, 1, 1), 4);
    CHECK_EQ(F(b, 1).speedLevel, 2);

    // 途中の tick では何もしない
    CHECK(b.setSpeed(1, 4));
    b.tick();
    CHECK_EQ(b.tickCount(), 1);
    runner.update(b);
    CHECK_EQ(F(b, 1).speedLevel, 4);
    for (int i = 0; i < 8; ++i) {
        b.tick();
        runner.update(b);
        CHECK_EQ(F(b, 1).speedLevel, 4);
    }
    b.tick();
    CHECK_EQ(b.tickCount(), 10);
    runner.update(b);
    CHECK_EQ(F(b, 1).speedLevel, 2);
}

TEST(ai_runner_1v1_leaves_human_alone_and_drives_enemy) {
    SetupConfig sc;
    sc.playersChoice = 0;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.update(b);
    CHECK_EQ(aliveFleets(b, 0, 1), 1);
    CHECK(sameFleet(F(b, 0), Battle(toBattleConfig(sc)).fleets()[0]));
    CHECK_EQ(aliveFleets(b, 1, 1), 4);
    CHECK_EQ(b.fleets().size(), 5u);
}

TEST(ai_runner_5v5_drives_allies_from_player2_and_all_enemies) {
    SetupConfig sc;
    sc.playersChoice = 2;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    Fleet human = F(b, 0);
    runner.update(b);
    CHECK_EQ(aliveFleets(b, 0, 1), 1);  // 人間
    CHECK(sameFleet(human, F(b, 0)));
    for (int p = 2; p <= 5; ++p) CHECK_EQ(aliveFleets(b, 0, p), 4);
    for (int p = 1; p <= 5; ++p) CHECK_EQ(aliveFleets(b, 1, p), 4);
    CHECK_EQ(b.fleets().size(), 10u + 9u * 3u);
    for (const Fleet& f : b.fleets())
        if (f.alive && f.index == 1 && !(f.team == 0 && f.player == 1)) CHECK_EQ(f.speedLevel, 2);
}

TEST(ai_runner_3v3_player_count_follows_choice) {
    SetupConfig sc;
    sc.playersChoice = 1;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.update(b);
    CHECK_EQ(aliveFleets(b, 0, 1), 1);
    CHECK_EQ(aliveFleets(b, 0, 2), 4);
    CHECK_EQ(aliveFleets(b, 0, 3), 4);
    CHECK_EQ(aliveFleets(b, 1, 3), 4);
    CHECK_EQ(b.fleets().size(), 6u + 5u * 3u);
}

// ---- AI 同士の対戦 ----

namespace {
void aiVsAi(bool cheat) {
    BattleConfig c;
    c.enemyCheat = cheat;
    Battle b(c);
    int total0 = sumShips(b);
    for (int i = 0; i < 300 * kTicksPerSec; ++i) {
        if (b.tickCount() % kAiIntervalTicks == 0) {
            runAi(b, 0, 1);
            runAi(b, 1, 1);
        }
        b.tick();
    }
    CHECK(sumShips(b) < total0);  // どこかで撃ち合いが起きて隻数が減る
}
}  // namespace

TEST(ai_vs_ai_1v1_300s_someone_loses_ships) { aiVsAi(false); }
TEST(ai_vs_ai_1v1_300s_with_enemy_cheat_someone_loses_ships) { aiVsAi(true); }

namespace tdos_ai_regression {
using namespace tdos;
// 膠着の回帰防止: 旧型 AI 同士の対戦は、1v1・3v3・5v5 のどれでも 25 分以内に決着する
TEST(ai_vs_ai_always_reaches_a_winner_within_25_minutes) {
    for (int choice = 0; choice <= 2; ++choice) {
        SetupConfig sc;
        sc.playersChoice = choice;
        Battle b(toBattleConfig(sc));
        AiRunner runner(sc);
        const int limit = 1500 * kTicksPerSec;  // 5v5（12000×18000）は広く、すれ違いの探し直しで 20 分近くかかる
        while (b.tickCount() < limit && b.winner() < 0) {
            runner.update(b);
            if (b.tickCount() % kAiIntervalTicks == 0) runAi(b, 0, 1);
            b.tick();
        }
        CHECK(b.winner() >= 0);
    }
}
}  // namespace tdos_ai_regression
