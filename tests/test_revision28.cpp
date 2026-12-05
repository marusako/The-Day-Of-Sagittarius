// 段階 54（修正 28）の core: ズーム（上限は段階 55 で ×2.0）／CPU の初動は前進だけ。
// 仕様は docs/plans/39-revision28.md の 1・2。公開の API だけで確かめる。
#include <cmath>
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

const std::string kTimes = "\xC3\x97";  // "×"

SetupConfig setup28(int choice, int level) {
    SetupConfig sc;
    sc.playersChoice = choice;
    sc.allyAi = level;
    sc.enemyAi = level;
    return sc;
}

void decide28(Battle& b, AiRunner& r) {
    while (b.tickCount() % kAiIntervalTicks != 0) b.tick();
    r.update(b);
}

// team 0 の player 1 は人間。それ以外が CPU。
bool isCpu(const Fleet& f) { return !(f.team == 0 && f.player == 1); }

// team の艦隊 f の行き先が、いまの位置より後ろにある量（前は team 0 が -y、team 1 が +y）。
double backward(const Fleet& f) { return f.team == 0 ? f.dest.y - f.pos.y : f.pos.y - f.dest.y; }

// team の CPU の艦隊のうち、行き先が後ろにあるものの数。checked には調べた行き先の数を足す。
int countBackward(const Battle& b, int team, int& checked) {
    int n = 0;
    for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team != team || !isCpu(f) || !f.hasDest || f.ordered) continue;
        ++checked;
        if (backward(f) > 1e-6) ++n;
    }
    return n;
}

std::vector<int> squads28(const Battle& b, int team, int player) {
    std::vector<int> v;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && f.index >= 2) v.push_back(f.id);
    return v;
}

int flagshipId(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == player && f.index == 1) return f.id;
    return -1;
}

bool seesEnemyFlagship(const Battle& b, int team) {
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team != team && f.index == 1 && b.isVisible(team, f.id)) return true;
    return false;
}

// 1v1。数回判断して分隊を出させたあと、CPU（team 1）の旗艦を flagY、分隊を squadY へ運ぶ。
// 人間の旗艦（team 0）は初期位置のまま。
void placeCpu(Battle& b, AiRunner& r, double flagY, double squadY) {
    for (int i = 0; i < 3; ++i) {
        decide28(b, r);
        b.tick();
    }
    CHECK(b.warpFleet(1, Vec2{2500.0, flagY}));
    int k = 0;
    for (int id : squads28(b, 1, 1)) CHECK(b.warpFleet(id, Vec2{300.0 + 230.0 * (k++), squadY}));
}

void killFleet28(Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    b = r;
}

}  // namespace

// =============================== 1. ズーム ===============================

TEST(rev28_zoom_constants) {
    CHECK_EQ(static_cast<int>(kMapViewWidth), 518);
    CHECK(near(kZoomMin, 518.0 / 5000.0, 1e-12));
    CHECK(near(kZoomStep, kZoomMin / 2.0, 1e-12));
    CHECK(near(kZoomMax, 4.0 * kZoomMin, 1e-12));
    CHECK(near(kDefaultZoom, 2.0 * kZoomMin, 1e-12));
}

TEST(rev28_zoom_min_shows_whole_1v1_width) {
    Camera c{Vec2{100.0, 5000.0}, kZoomMin, kMapViewWidth, 580};
    centerCamera(c, c.center);
    CHECK(near(worldToScreen(c, Vec2{0.0, 5000.0}).x, 0.0, 1e-6));
    CHECK(near(worldToScreen(c, Vec2{mapWidthFor(1), 5000.0}).x, 518.0, 1e-6));
}

TEST(rev28_zoom_label_seven_steps) {
    const char* want[] = {"0.5", "0.75", "1.0", "1.25", "1.5", "1.75", "2.0"};
    for (int i = 0; i < 7; ++i) CHECK_EQ(zoomLabel(kZoomStep * (i + 2)), kTimes + want[i]);
    CHECK_EQ(zoomLabel(kDefaultZoom), kTimes + "1.0");
    CHECK_EQ(zoomLabel(kZoomMin), kTimes + "0.5");
    CHECK_EQ(zoomLabel(kZoomMax), kTimes + "2.0");
}

TEST(rev28_zoom_camera_walks_seven_levels_and_clamps) {
    const char* want[] = {"0.5", "0.75", "1.0", "1.25", "1.5", "1.75", "2.0"};
    Camera c{Vec2{2500.0, 5000.0}, kZoomMin, kMapViewWidth, 580};
    for (int i = 0; i < 7; ++i) {
        CHECK(near(c.zoom, kZoomStep * (i + 2), 1e-12));
        CHECK_EQ(zoomLabel(c.zoom), kTimes + want[i]);
        zoomCamera(c, 1, Vec2{259.0, 290.0});
    }
    CHECK(near(c.zoom, kZoomMax, 1e-12));
    for (int i = 5; i >= 0; --i) {
        zoomCamera(c, -1, Vec2{259.0, 290.0});
        CHECK(near(c.zoom, kZoomStep * (i + 2), 1e-12));
    }
    zoomCamera(c, -1, Vec2{259.0, 290.0});
    CHECK(near(c.zoom, kZoomMin, 1e-12));
    zoomCamera(c, 100, Vec2{259.0, 290.0});
    CHECK(near(c.zoom, kZoomMax, 1e-12));
}

// =============================== 2. CPU の初動は前進だけ ===============================

// 段階 60: team の CPU の分隊が敵の本拠の高さに着いたら、扇形の索敵が終わって巡回に移る（後退の禁止の対象外）。
bool reachedEnemyDepth(const Battle& b, int team) {
    const double y = team == 0 ? b.enemyBaseY() : b.allyBaseY();
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && isCpu(f) && f.index >= 2 && std::fabs(f.pos.y - y) <= 6.0 * kGridStep) return true;
    return false;
}

// 普通に戦わせ、敵の旗艦を一度も見ていない間のすべての判断で、後ろ向きの行き先が無い。
TEST(rev28_opening_never_sends_cpu_backward_in_real_battle) {
    for (int choice = 0; choice <= 1; ++choice) {
        for (int lv = 0; lv < kAiCount; ++lv) {
            SetupConfig sc = setup28(choice, lv);
            Battle b(toBattleConfig(sc));
            AiRunner r(sc);
            bool found[2] = {false, false};
            int bad = 0, checked = 0;
            for (int i = 0; i < 240 * kTicksPerSec && b.winner() < 0; ++i) {
                if (b.tickCount() % kAiIntervalTicks == 0) {
                    for (int t = 0; t < 2; ++t) found[t] = found[t] || seesEnemyFlagship(b, t) || reachedEnemyDepth(b, t);
                    r.update(b);
                    for (int t = 0; t < 2; ++t)
                        if (!found[t]) bad += countBackward(b, t, checked);
                    if (found[0] && found[1]) break;
                }
                b.tick();
            }
            CHECK(checked > 0);
            CHECK_EQ(bad, 0);
        }
    }
}

// 分隊も旗艦も前の方にいて、待機位置・格子点・中継点が後ろになる場面。
TEST(rev28_opening_fleets_far_ahead_are_not_called_back) {
    for (int lv = 0; lv < kAiCount; ++lv) {
        SetupConfig sc = setup28(0, lv);
        Battle b(toBattleConfig(sc));
        AiRunner r(sc);
        placeCpu(b, r, 5500.0, 7500.0);
        CHECK(!seesEnemyFlagship(b, 1));
        for (int i = 0; i < 5; ++i) {
            decide28(b, r);
            int checked = 0;
            CHECK_EQ(countBackward(b, 1, checked), 0);
            CHECK(checked > 0);
            b.tick();
        }
    }
}

// 敵の本拠より先にいる旗艦（本拠や自陣への巡回が後ろになる）。何度判断しても下がらない。
TEST(rev28_opening_flagship_past_enemy_base_does_not_patrol_backward) {
    SetupConfig sc = setup28(0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    placeCpu(b, r, 9700.0, 9700.0);
    CHECK(b.warpFleet(0, Vec2{300.0, 300.0}));
    for (int i = 0; i < 40; ++i) {
        CHECK(!seesEnemyFlagship(b, 1));
        decide28(b, r);
        int checked = 0;
        CHECK_EQ(countBackward(b, 1, checked), 0);
        runSeconds(b, 1.0);
        if (seesEnemyFlagship(b, 1)) break;
    }
}

TEST(rev28_opening_team0_cpu_does_not_go_back) {
    SetupConfig sc = setup28(1, 1);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    for (int i = 0; i < 3; ++i) {
        decide28(b, r);
        b.tick();
    }
    // team 0 の前は -y。CPU player 2・3 を前へ運ぶ。
    for (int p = 2; p <= 3; ++p) {
        CHECK(b.warpFleet(flagshipId(b, 0, p), Vec2{1500.0 * p, b.mapH() * 0.45}));
        int k = 0;
        for (int id : squads28(b, 0, p))
            CHECK(b.warpFleet(id, Vec2{200.0 + 3500.0 * (p - 2) + 200.0 * (k++), b.mapH() * 0.3}));
    }
    CHECK(!seesEnemyFlagship(b, 0));
    decide28(b, r);
    int checked = 0;
    CHECK_EQ(countBackward(b, 0, checked), 0);
    CHECK(checked > 0);
}

// 後ろになる中継点は y だけを抑え、x はそのまま。
TEST(rev28_opening_keeps_goal_x_when_clamping_y) {
    SetupConfig sc = setup28(0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    decide28(b, r);
    CHECK(F(b, 1).hasDest);
    const Vec2 waypoint = F(b, 1).dest;  // 開戦時の中継点
    b.tick();
    CHECK(b.warpFleet(1, Vec2{2500.0, waypoint.y + 1500.0}));
    CHECK(!seesEnemyFlagship(b, 1));
    decide28(b, r);
    CHECK(F(b, 1).hasDest);
    CHECK(near(F(b, 1).dest.x, waypoint.x));
    CHECK(F(b, 1).dest.y >= F(b, 1).pos.y - 1e-6);
}

// ⑥ 怪しい地点が後ろでも下がらない。敵の分隊が見えるだけでは初動は終わらない。
TEST(rev28_opening_suspect_point_behind_does_not_pull_squads_back) {
    SetupConfig sc = setup28(0, 0);
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    placeCpu(b, r, 5500.0, 7000.0);
    std::vector<int> s = squads28(b, 1, 1);
    CHECK(!s.empty());
    if (s.empty()) return;
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(b.fleets().back().id, Vec2{4000.0, 7150.0}));
    const int victim = s.back();
    CHECK(b.warpFleet(victim, Vec2{4000.0, 3000.0}));
    decide28(b, r);  // 生きている状態を覚えさせる
    b.tick();
    killFleet28(b, victim);
    for (int i = 0; i < 4; ++i) {
        CHECK(!seesEnemyFlagship(b, 1));
        decide28(b, r);
        int checked = 0;
        CHECK_EQ(countBackward(b, 1, checked), 0);
        b.tick();
    }
}

// 敵の旗艦を見つけたら初動は終わり、後ろの敵旗艦へ向かう。見失っても初動には戻らない。
TEST(rev28_opening_ends_after_enemy_flagship_seen_and_never_returns) {
    for (int lv = 0; lv < kAiCount; ++lv) {
        SetupConfig sc = setup28(0, lv);
        Battle b(toBattleConfig(sc));
        AiRunner r(sc);
        placeCpu(b, r, 5500.0, 7500.0);
        const Vec2 enemy{2500.0, 3500.0};
        CHECK(b.warpFleet(0, enemy));
        std::vector<int> s = squads28(b, 1, 1);
        CHECK(!s.empty());
        if (s.empty()) return;
        CHECK(b.warpFleet(s.back(), Vec2{enemy.x, enemy.y + 200.0}));
        CHECK(b.isVisible(1, 0));
        decide28(b, r);
        CHECK(F(b, 1).hasDest);
        CHECK(F(b, 1).dest.y < F(b, 1).pos.y - 500.0);
        // 見失わせる。旗艦は最後に見えた位置（後ろ）へ向かう。
        b.tick();
        CHECK(b.warpFleet(0, Vec2{300.0, 9800.0}));
        CHECK(b.warpFleet(1, Vec2{2500.0, 5500.0}));
        for (int id : squads28(b, 1, 1)) CHECK(b.warpFleet(id, Vec2{4500.0, 7500.0}));
        CHECK(!seesEnemyFlagship(b, 1));
        decide28(b, r);
        CHECK(F(b, 1).hasDest);
        CHECK(F(b, 1).dest.y < F(b, 1).pos.y - 500.0);
    }
}
