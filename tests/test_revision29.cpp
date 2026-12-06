// 段階 55（修正 29）の core: ズーム ×2.0／CPU の迎撃を狭める／撃たれたレーザーの方向を知る。
// 仕様は docs/plans/40-revision29.md の 1・5。公開の API だけで確かめる。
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

const std::string kTimes29 = "\xC3\x97";  // "×"

// =============================== ミサイルの場面 ===============================

// team の旗艦（id = team）の視界の ratio 倍の距離に、相手の分隊を 1 つ置く。もう一方の旗艦は初期位置。
Battle interceptScene(int team, int speed, double ratio, int& target) {
    SetupConfig sc;
    Battle b(toBattleConfig(sc));
    const Vec2 me{2500.0, 5000.0};
    CHECK(b.warpFleet(team, me));
    CHECK(b.setSpeed(team, speed));
    CHECK(b.splitSquadron(1 - team, 1));
    target = b.fleets().back().id;
    const double d = b.searchRadiusOf(team) * ratio;
    CHECK(b.warpFleet(target, Vec2{me.x, team == 1 ? me.y + d : me.y - d}));
    CHECK(b.isVisible(team, target));
    Battle probe = b;
    CHECK(probe.fireMissile(team, target));  // 撃とうと思えば撃てる
    return b;
}

// =============================== レーザーで撃たれる場面 ===============================

const Vec2 kHit{2500.0, 4000.0};  // CPU（team 1）の旗艦が撃たれる位置。team 1 の前は +y
const double kRange = kLaserRange;

struct Shot {
    Battle b;
    AiRunner r;
    std::vector<int> squads;  // CPU の分隊
    int spotter;              // 撃つ側（team 0）の目になる分隊
};

Vec2 along(Vec2 dir, double len) { return Vec2{kHit.x + dir.x * len, kHit.y + dir.y * len}; }

double angleDeg(Vec2 from, Vec2 to, Vec2 dir) {
    const double x = to.x - from.x, y = to.y - from.y, len = std::hypot(x, y);
    if (len < 1e-9) return 180.0;
    double c = (x * dir.x + y * dir.y) / len;
    c = c > 1.0 ? 1.0 : c < -1.0 ? -1.0 : c;
    return std::acos(c) * 180.0 / std::acos(-1.0);
}

void decide29(Battle& b, AiRunner& r) {
    while (b.tickCount() % kAiIntervalTicks != 0) b.tick();
    r.update(b);
}

// CPU の艦隊を決まった位置へ戻す（行き先も消える）。分隊は敵の旗艦が見えない後方の端へ。
void park(Shot& s) {
    CHECK(s.b.warpFleet(1, kHit));
    int k = 0;
    for (int id : s.squads) CHECK(s.b.warpFleet(id, Vec2{300.0 + 250.0 * (k++), 1200.0}));
}

// 1v1。CPU に分隊を出させたあと、旗艦を kHit に置く。team 0 の旗艦は dir の向き shooterDist の位置。
// 撃つ側は分隊（spotter）で CPU の旗艦を見る。CPU からは team 0 の旗艦は見えない。まだ撃たない。
Shot shotScene(Vec2 dir, double shooterDist = 700.0) {
    SetupConfig sc;
    Shot s{Battle(toBattleConfig(sc)), AiRunner(sc), {}, -1};
    for (int i = 0; i < 3; ++i) {
        decide29(s.b, s.r);
        s.b.tick();
    }
    for (const Fleet& f : s.b.fleets())
        if (f.alive && f.team == 1 && f.index >= 2) s.squads.push_back(f.id);
    CHECK(!s.squads.empty());
    while (s.b.tickCount() % kAiIntervalTicks != 0) s.b.tick();
    park(s);
    CHECK(s.b.warpFleet(0, along(dir, shooterDist)));
    CHECK(s.b.splitSquadron(0, 1));
    s.spotter = s.b.fleets().back().id;
    CHECK(s.b.warpFleet(s.spotter, along(Vec2{-dir.y, dir.x}, 260.0)));
    CHECK(!s.b.isVisible(1, 0));
    CHECK(s.b.isVisible(0, 1));
    return s;
}

void shoot(Shot& s) {
    CHECK(s.b.fireCannon(0, 1));
    CHECK_EQ(F(s.b, 0).beamTarget, 1);
    CHECK(!s.b.isVisible(1, 0));
}

// 撃つのをやめ、team 0 を CPU から遠い隅へ下げる。
void withdraw(Shot& s) {
    s.b.stopCannon(0);
    CHECK(s.b.warpFleet(0, Vec2{300.0, 9800.0}));
    CHECK(s.b.warpFleet(s.spotter, Vec2{600.0, 9800.0}));
}

bool flagHeadsTo(const Battle& b, Vec2 dir) {
    return F(b, 1).hasDest && dist(F(b, 1).dest, along(dir, kRange * 0.5)) <= 60.0;
}

// 撃たれた位置から dir の向き（ずれ 25° 以内）の、射程の 0.6 倍の点の近くへ向かう分隊の数。
int squadsHeadingTo(const Shot& s, Vec2 dir) {
    int n = 0;
    for (int id : s.squads) {
        const Fleet& f = F(s.b, id);
        if (f.alive && f.hasDest && angleDeg(kHit, f.dest, dir) <= 25.0 && dist(f.dest, along(dir, kRange * 0.6)) <= 60.0) ++n;
    }
    return n;
}

const double kDiag = 0.70710678118654757;
const Vec2 kDirs[] = {{0.0, -1.0}, {1.0, 0.0}, {-1.0, 0.0}, {-kDiag, -kDiag}, {0.8, 0.6}};

}  // namespace

// =============================== 1. ズーム ===============================

TEST(rev29_zoom_max_is_six_steps) {  // 段階 107: 最小 1 段・最大 6 段
    CHECK(near(kZoomMax, 6.0 * kZoomStep, 1e-12));
    CHECK(near(kZoomMin, kMapViewWidth / mapWidthFor(1), 1e-12));
    CHECK(near(kDefaultZoom, 4.0 * kZoomStep, 1e-12));
}

TEST(rev29_zoom_has_six_levels_up_to_1_5) {
    const char* want[] = {"0.29", "0.5", "0.75", "1.0", "1.25", "1.5"};
    Camera c{Vec2{2500.0, 5000.0}, kZoomMin, kMapViewWidth, 580};
    for (int i = 0; i < 6; ++i) {
        CHECK(near(c.zoom, i == 0 ? kZoomMin : kZoomStep * (i + 1), 1e-12));
        CHECK_EQ(zoomLabel(c.zoom), kTimes29 + want[i]);
        zoomCamera(c, 1, Vec2{259.0, 290.0});
    }
    CHECK(near(c.zoom, 6.0 * kZoomStep, 1e-12));  // 7 段目は無い
}

// =============================== 5-1. 迎撃は視界の 6 割より内側 ===============================

TEST(rev29_cpu_missile_only_inside_six_tenths_of_flagship_view) {
    for (double ratio : {0.65, 0.8, 0.95, 0.5, 0.55}) {
        int target = -1;
        Battle b = interceptScene(1, 2, ratio, target);
        AiRunner r{SetupConfig{}};
        r.update(b);
        CHECK_EQ(aliveMissiles(b), ratio < 0.6 ? 1 : 0);
        if (ratio < 0.6 && !b.missiles().empty()) CHECK_EQ(b.missiles().back().targetFleetId, target);
    }
}

// 人間側の自動ミサイルも同じ判断。基準は旗艦のいまの視界（速度で変わる）。
TEST(rev29_autofire_uses_six_tenths_of_current_view) {
    for (int speed : {0, 4}) {
        for (double ratio : {0.65, 0.9, 0.55}) {
            int target = -1;
            Battle b = interceptScene(0, speed, ratio, target);
            runAutoFire(b, 0, 1);
            CHECK_EQ(aliveMissiles(b), ratio < 0.6 ? 1 : 0);
        }
    }
}

// =============================== 5-3. 撃たれた向き（原理 ⑨） ===============================

TEST(rev29_squad_is_sent_toward_unseen_laser_shooter) {
    for (Vec2 dir : kDirs) {
        Shot s = shotScene(dir);
        Shot control = s;  // 撃たれなければ、その点へは向かわない
        decide29(control.b, control.r);
        CHECK_EQ(squadsHeadingTo(control, dir), 0);
        shoot(s);
        decide29(s.b, s.r);
        CHECK(squadsHeadingTo(s, dir) >= 1);
    }
}

TEST(rev29_flagship_approaches_toward_unseen_laser_shooter) {
    for (Vec2 dir : kDirs) {
        Shot s = shotScene(dir);
        Shot control = s;
        decide29(control.b, control.r);
        CHECK(!flagHeadsTo(control.b, dir));
        shoot(s);
        decide29(s.b, s.r);
        CHECK(flagHeadsTo(s.b, dir));
        CHECK(angleDeg(kHit, F(s.b, 1).dest, dir) <= 25.0);
    }
}

// 覚えるのは向きだけ。撃った側までの距離が違っても、行き先は同じ。
TEST(rev29_remembers_direction_not_distance) {
    const Vec2 dir{1.0, 0.0};
    for (double d : {500.0, 850.0}) {
        Shot s = shotScene(dir, d);
        shoot(s);
        decide29(s.b, s.r);
        CHECK(flagHeadsTo(s.b, dir));
        CHECK(squadsHeadingTo(s, dir) >= 1);
    }
}

// 向きを覚えると初動が終わり、後ろ（team 1 は -y）への行き先を出せる。
TEST(rev29_being_shot_ends_opening_and_allows_going_back) {
    const Vec2 behind{0.0, -1.0};
    Shot s = shotScene(behind);
    shoot(s);
    decide29(s.b, s.r);
    CHECK(F(s.b, 1).hasDest);
    CHECK(F(s.b, 1).dest.y < kHit.y - 300.0);
}

// 撃ち終わって見えなくても 10 秒は覚えていて、行き先の基準は撃たれた位置。10 秒たつと忘れる。
TEST(rev29_direction_is_kept_for_ten_seconds_then_forgotten) {
    for (Vec2 dir : {Vec2{0.0, -1.0}, Vec2{1.0, 0.0}}) {
        Shot s = shotScene(dir);
        shoot(s);
        const int t0 = s.b.tickCount();
        decide29(s.b, s.r);
        CHECK(flagHeadsTo(s.b, dir));
        withdraw(s);

        while (s.b.tickCount() < t0 + 9 * kTicksPerSec) s.b.tick();
        park(s);
        CHECK(!s.b.isVisible(1, 0));
        decide29(s.b, s.r);
        CHECK(flagHeadsTo(s.b, dir));
        CHECK(squadsHeadingTo(s, dir) >= 1);

        while (s.b.tickCount() < t0 + 11 * kTicksPerSec) s.b.tick();
        park(s);
        CHECK(!s.b.isVisible(1, 0));
        decide29(s.b, s.r);
        CHECK(!flagHeadsTo(s.b, dir));
        CHECK_EQ(squadsHeadingTo(s, dir), 0);
    }
}
