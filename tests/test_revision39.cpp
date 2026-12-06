// 段階 88〜90: ミサイル CT・艦隊円は本体どうしの重なり判定・ステルス廃止。仕様は docs/plans/50-revision39.md。
#include <string>
#include <vector>

#include "core/save.h"
#include "core/settings.h"
#include "core/sim.h"
#include "core/sound.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

Battle wideCircle() {
    BattleConfig c = makeConfig(1, StatusAllocation{34, 33, 33}, StatusAllocation{34, 33, 33});
    c.tune.fleetCircleRadius = 150;
    return Battle(c);
}

double gapAfterTick(double apart) {
    Battle b = wideCircle();
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + apart}));
    b.tick();
    return dist(F(b, 0).pos, F(b, 1).pos);
}

}  // namespace

TEST(rev39_flagships_may_enter_circles_but_bodies_do_not_overlap) {
    CHECK(near(gapAfterTick(60.0), 60.0, 0.5));  // 艦隊円の中でも、重ならなければそのまま
    const double touched = gapAfterTick(10.0);
    CHECK(touched >= 2.0 * kFleetRadius - 1e-6);
    CHECK(touched <= 2.0 * kFleetRadius + 1.0);
}

TEST(rev39_enemy_squad_may_enter_the_circle_but_not_the_body) {
    for (double apart : {60.0, 5.0}) {
        Battle b = wideCircle();
        CHECK(b.splitSquadron(0, 1));
        const int squad = b.fleets().back().id;
        const Vec2 p = F(b, 1).pos;
        CHECK(b.warpFleet(squad, Vec2{p.x, p.y + apart}));
        b.tick();
        const double d = dist(F(b, squad).pos, F(b, 1).pos);
        if (apart > kFleetRadius + kSquadRadius)
            CHECK(near(d, apart, 0.5));
        else
            CHECK(near(d, kFleetRadius + kSquadRadius, 0.5));
    }
}

TEST(rev39_stopping_does_not_hide_and_missiles_ignore_flagships) {
    Battle b(BattleConfig{});
    CHECK(b.setSpeed(1, 2));
    CHECK(b.setSpeed(1, 0));
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + 250.0}));
    CHECK(b.isVisible(0, 1));
    CHECK(!orderTorpid(b, 0));
    CHECK(!b.fireMissile(0, 1));
    CHECK(soundForEvent(BattleEvent{BattleEventType::Hit, 1, 1}) == SoundId::None);
}

TEST(rev39_new_defaults) {
    CHECK_EQ(gameDefaultTuning().fleetCircleRadius, 200);
    CHECK_EQ(defaultSettings().tune.fleetCircleRadius, 200);
    CHECK_EQ(defaultSettings().missileInterval, 100);
    CHECK_EQ(parseSettings("format=8\ncombat.missileInterval=999\n").missileInterval, 200);
}

// 前の版が保存した値で、新しい既定値が隠れないこと。ほかの行は読む。
TEST(rev39_old_settings_do_not_override_changed_defaults) {
    const Settings r = parseSettings("format=5\ncombat.missileInterval=100\ntune.fleetCircleRadius=100\ntune.laserRange=900\n");
    CHECK_EQ(r.missileInterval, 100);
    CHECK_EQ(r.tune.fleetCircleRadius, 200);
    CHECK_EQ(r.tune.laserRange, 900);
    Settings s = defaultSettings();
    s.missileInterval = 80;
    s.tune.fleetCircleRadius = 250;
    const Settings back = parseSettings(serializeSettings(s));
    CHECK_EQ(back.missileInterval, 80);
    CHECK_EQ(back.tune.fleetCircleRadius, 250);
}

TEST(rev39_save_is_version_12_and_reads_version_10) {
    SaveData d;
    d.battle = Battle(BattleConfig{}).snapshot();
    std::string text = serializeSave(d);
    CHECK(text.compare(0, 13, "TDOS-SAVE 13\n") == 0);
    // 版 10 は fleet 行に弾数（12 番目の値）があり、末尾に stealth がある
    std::string old = "TDOS-SAVE 10\n";
    size_t pos = 13;
    while (pos < text.size()) {
        const size_t eol = text.find('\n', pos);
        std::string line = text.substr(pos, eol - pos);
        if (line.compare(0, 6, "fleet ") == 0) {
            size_t at = 0;
            for (int k = 0; k < 12; ++k) at = line.find(' ', at) + 1;  // 行名のあとの 11 個の値を飛ばす
            line.insert(at, "20 ");
            line += " 0";
        }
        old += line + "\n";
        if (line.compare(0, 20, "setup.playersChoice ") == 0) old += "setup.nagatoMode 1\n";
        if (line.compare(0, 21, "config.playersPerTeam") == 0) old += "config.enemyCheat 1\n";
        pos = eol + 1;
    }
    SaveData back;
    CHECK(parseSave(old, back, nullptr));
    CHECK_EQ(back.battle.fleets.size(), d.battle.fleets.size());
}
