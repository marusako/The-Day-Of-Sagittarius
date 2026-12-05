// 段階 75〜77: ステルスは攻撃が当たった時点で解けて速度 1 ／ CPU の初動の長さ ／ 効果音の案と調整。
// 仕様は docs/plans/46-revision35.md。
#include <cmath>
#include <string>

#include "core/ai.h"
#include "core/settings.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/sound.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

void hide35(Battle& b, int id) {
    CHECK(b.setSpeed(id, 2));
    CHECK(b.setSpeed(id, 0));
}

}  // namespace

TEST(rev35_missile_reveals_shooter_only_on_hit) {
    Battle b(BattleConfig{});
    CHECK(b.splitSquadron(1, 1));
    const int squad = b.fleets().back().id;
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(squad, Vec2{p.x, p.y - 400.0}));  // 自分は敵の視界の外
    CHECK(b.warpFleet(1, Vec2{100.0, 100.0}));
    CHECK(b.setSpeed(0, 2));
    CHECK(b.splitSquadron(0, 1));  // 目の分隊（旗艦より敵の分隊に近い）
    CHECK(b.warpFleet(b.fleets().back().id, Vec2{p.x + 200.0, p.y - 400.0}));
    CHECK(b.setSpeed(0, 0));
    CHECK(F(b, 0).stealth);
    CHECK(b.fireMissile(0, squad));
    CHECK(F(b, 0).stealth);  // 撃っただけでは解けない
    runSeconds(b, 4.0);
    CHECK(!F(b, squad).alive);
    CHECK(!F(b, 0).stealth);
    CHECK_EQ(F(b, 0).speedLevel, 1);
}

TEST(rev35_laser_reveals_shooter_when_damage_lands) {
    Battle b(BattleConfig{});
    hide35(b, 0);
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(1, Vec2{p.x, p.y - 250.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK(F(b, 0).stealth);  // つないだだけでは解けない
    b.tick();
    CHECK(!F(b, 0).stealth);
    CHECK_EQ(F(b, 0).speedLevel, 1);
}

TEST(rev35_hidden_flagship_hit_by_missile_goes_to_speed_1) {
    Battle b(BattleConfig{});
    hide35(b, 1);
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + 250.0}));
    CHECK(orderTorpid(b, 0));
    runSeconds(b, 4.0);
    CHECK(!F(b, 1).stealth);
    CHECK_EQ(F(b, 1).speedLevel, 1);
}

// 初動の長さ = CPU の旗艦（速度 2）が開始位置からマップ中央の線に着くおおよその時間。
TEST(rev35_cpu_opening_lasts_until_flagship_reaches_middle) {
    for (int choice = 0; choice <= 2; ++choice) {
        SetupConfig sc;
        sc.playersChoice = choice;
        Battle b(toBattleConfig(sc));
        const double sec = (b.allyBaseY() - b.mapH() / 2) / fleetSpeed(2, b.speedStat(1));
        CHECK_EQ(cpuOpeningTicks(b, 1), static_cast<int>(sec * kTicksPerSec));
    }
}

TEST(rev35_every_sound_variant_is_audible_and_adjustable) {
    const SoundId ids[4] = {SoundId::MissileFired, SoundId::CannonFired, SoundId::Hit, SoundId::Destroyed};
    for (SoundId id : ids) {
        std::vector<float> previous;
        for (int v = 0; v < kSoundVariants; ++v) {
            SoundTune t;
            t.variant = v;
            const std::vector<float> base = synthesizeSound(id, 22050, t);
            double peak = 0.0;
            for (float x : base) peak = std::fmax(peak, std::fabs(x));
            CHECK(peak >= 0.1 && peak <= 1.0);
            CHECK(base == synthesizeSound(id, 22050, t));
            CHECK(base != previous);
            previous = base;
            for (int SoundTune::*field : {&SoundTune::pitch, &SoundTune::length, &SoundTune::noise, &SoundTune::rate,
                                          &SoundTune::volume}) {
                SoundTune u = t;
                u.*field = 60;
                CHECK(synthesizeSound(id, 22050, u) != base);
            }
        }
    }
}

TEST(rev35_sound_settings_roundtrip_and_clamp) {
    Settings s = defaultSettings();
    s.sound[1].variant = 2;
    s.sound[1].pitch = 150;
    s.sound[3].volume = 40;
    const Settings r = parseSettings(serializeSettings(s));
    CHECK_EQ(r.sound[1].variant, 2);
    CHECK_EQ(r.sound[1].pitch, 150);
    CHECK_EQ(r.sound[3].volume, 40);
    const Settings c = parseSettings("se.hit.variant=9\nse.hit.pitch=1\nse.hit.noise=999\n");
    CHECK_EQ(c.sound[2].variant, 2);
    CHECK_EQ(c.sound[2].pitch, 50);
    CHECK_EQ(c.sound[2].noise, 200);
    CHECK(formatSoundLines(s.sound).find("se.laser.pitch=150\n") != std::string::npos);
}
