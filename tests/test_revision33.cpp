// 段階 64〜66: CPU の Lv は 3 段階／初動はお椀形の内側に散る／旗艦のステルス状態。
// 仕様は docs/plans/44-revision33.md。
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/save.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// 1v1。旗艦 0 は味方、1 は敵。開戦位置は遠く離れていて互いに見えない。
Battle duel() { return Battle(BattleConfig{}); }

void hide(Battle& b, int id) {
    CHECK(b.setSpeed(id, 2));
    CHECK(b.setSpeed(id, 0));
}

}  // namespace

TEST(rev33_three_cpu_levels_with_10_15_20_units) {
    CHECK_EQ(kAiCount, 3);
    CHECK_EQ(std::string(aiName(2)), std::string("CPU Lv3"));
    CHECK_EQ(std::string(aiName(3)), std::string("CPU"));
    CHECK_EQ(cpuUnitLimit(1), 10);
    CHECK_EQ(cpuUnitLimit(2), 15);
    CHECK_EQ(cpuUnitLimit(3), 20);
    CHECK_EQ(cpuUnitLimit(0), 10);
    CHECK_EQ(cpuUnitLimit(4), 20);
}

// 初動の分隊は、旗艦の前方で横にも奥行きにも散る（一列の弧にならない）。
TEST(rev33_opening_fills_a_bowl_in_front) {
    SetupConfig sc;
    sc.enemyAi = 2;
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    for (int i = 0; i < 40 * kTicksPerSec; ++i) {
        r.update(b);
        b.tick();
    }
    const double start = b.enemyBaseY();
    double x0 = 1e9, x1 = -1e9;
    std::vector<double> centerDepth;
    for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team != 1 || f.index < 2) continue;
        x0 = std::min(x0, f.dest.x);
        x1 = std::max(x1, f.dest.x);
        if (std::fabs(f.pos.x - b.mapW() / 2) < b.mapW() * 0.2) centerDepth.push_back(f.dest.y - start);
    }
    CHECK(x1 - x0 > b.mapW() * 0.6);
    CHECK(centerDepth.size() >= 4u);
    if (centerDepth.size() >= 2u) {
        const auto m = std::minmax_element(centerDepth.begin(), centerDepth.end());
        CHECK(*m.second - *m.first > 600.0);  // 中央でも前後にばらける
    }
}

TEST(rev33_stealth_when_speed_set_to_0_out_of_enemy_sight) {
    Battle b = duel();
    CHECK(!F(b, 0).stealth);
    hide(b, 0);
    CHECK(F(b, 0).stealth);
    CHECK(b.isVisible(0, 0));  // 味方には見える
    CHECK(b.warpFleet(1, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 100.0}));
    CHECK(!b.isVisible(1, 0));  // 敵の視界に入っても見えない
    CHECK(!b.fireCannon(1, 0));
    CHECK(b.setSpeed(0, 1));
    CHECK(!F(b, 0).stealth);
    CHECK(b.isVisible(1, 0));
}

TEST(rev33_no_stealth_when_stopping_in_enemy_sight) {
    Battle b = duel();
    CHECK(b.warpFleet(1, Vec2{F(b, 0).pos.x, F(b, 0).pos.y - 100.0}));
    hide(b, 0);
    CHECK(!F(b, 0).stealth);
    CHECK(b.warpFleet(1, Vec2{100.0, 100.0}));
    CHECK(b.setSpeed(0, 0));  // 止めたままの指定し直しでは隠れない
    CHECK(!F(b, 0).stealth);
    hide(b, 0);
    CHECK(F(b, 0).stealth);
}

TEST(rev33_squadrons_never_become_stealth) {
    Battle b = duel();
    CHECK(b.splitSquadron(0, 1));
    for (int i = 0; i < 30; ++i) b.tick();
    CHECK(!b.fleets().back().stealth);
}

TEST(rev33_missile_hits_hidden_flagship_and_reveals_it) {
    Battle b = duel();
    hide(b, 1);
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + 250.0}));
    CHECK(!b.isVisible(0, 1));
    const int ships = F(b, 1).ships, missiles = F(b, 0).missiles;
    CHECK(orderTorpid(b, 0));  // 狙いを指定しなくても、射程内の隠れた旗艦へ撃つ
    CHECK_EQ(F(b, 0).missiles, missiles - 1);
    runSeconds(b, 5.0);
    CHECK_EQ(F(b, 1).ships, ships - 1000);
    CHECK(!F(b, 1).stealth);
    CHECK(b.isVisible(0, 1));
    CHECK(b.setSpeed(1, 0));  // 見つかったあとは、動いて止め直すまで隠れない
    CHECK(!F(b, 1).stealth);
}

TEST(rev33_missile_still_cannot_target_a_normal_flagship) {
    Battle b = duel();
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + 200.0}));
    CHECK(!b.fireMissile(0, 1));
    CHECK(!orderTorpid(b, 0));
}

TEST(rev33_stealth_survives_save_and_load) {
    SaveData d;
    Battle b = duel();
    hide(b, 0);
    d.battle = b.snapshot();
    SaveData out;
    std::string err;
    const std::string text = serializeSave(d);
    CHECK(text.rfind("TDOS-SAVE 9\n", 0) == 0);
    CHECK(parseSave(text, out, &err));
    CHECK(out.battle.fleets.size() == 2u && out.battle.fleets[0].stealth && !out.battle.fleets[1].stealth);
}

TEST(rev33_old_level_4_is_loaded_as_level_3) {
    SaveData d;
    d.battle = duel().snapshot();
    d.setup.allyAi = 3;
    d.setup.enemyAi = 3;
    SaveData out;
    CHECK(parseSave(serializeSave(d), out, nullptr));
    CHECK_EQ(out.setup.allyAi, 2);
    CHECK_EQ(out.setup.enemyAi, 2);
}

// 段階 68・69: 撃破エフェクトは「＋」→ 8 本の短い線 → 小さな点 → 消える。旗艦は 15 tick、分隊は 8 tick。
TEST(rev33_destroy_effect_phases) {
    CHECK_EQ(destroyEffectTicks(true), 15);
    CHECK_EQ(destroyEffectTicks(false), 8);
    CHECK(destroyEffectPhase(0, true) == DestroyPhase::Cross);
    CHECK(destroyEffectPhase(4, true) == DestroyPhase::Cross);
    CHECK(destroyEffectPhase(5, true) == DestroyPhase::Rays);
    CHECK(destroyEffectPhase(11, true) == DestroyPhase::Rays);
    CHECK(destroyEffectPhase(12, true) == DestroyPhase::Dots);
    CHECK(destroyEffectPhase(14, true) == DestroyPhase::Dots);
    CHECK(destroyEffectPhase(15, true) == DestroyPhase::None);
    CHECK(destroyEffectPhase(2, false) == DestroyPhase::Cross);
    CHECK(destroyEffectPhase(3, false) == DestroyPhase::Rays);
    CHECK(destroyEffectPhase(6, false) == DestroyPhase::Dots);
    CHECK(destroyEffectPhase(8, false) == DestroyPhase::None);
    CHECK(destroyEffectPhase(-1, false) == DestroyPhase::None);
}

// 段階 70: 攻撃するとステルスが解ける。
TEST(rev34_firing_laser_breaks_stealth) {
    Battle b = duel();
    hide(b, 0);
    const Vec2 p = F(b, 0).pos;
    CHECK(b.warpFleet(1, Vec2{p.x, p.y - 250.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK(!F(b, 0).stealth);
}

TEST(rev34_firing_missile_breaks_stealth) {
    Battle b = duel();
    hide(b, 0);
    hide(b, 1);
    const Vec2 p = F(b, 1).pos;
    CHECK(b.warpFleet(0, Vec2{p.x, p.y + 250.0}));
    CHECK(orderTorpid(b, 0));
    CHECK(!F(b, 0).stealth);
}

TEST(rev34_no_stealth_while_laser_is_connected) {
    Battle b = duel();
    CHECK(b.setSpeed(0, 2));
    const Vec2 p = F(b, 0).pos;
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(b.fleets().back().id, Vec2{p.x, p.y - 600.0}));  // 目の分隊
    CHECK(b.warpFleet(1, Vec2{p.x, p.y - 700.0}));
    CHECK(b.fireCannon(0, 1));
    CHECK(b.setSpeed(0, 0));
    CHECK(!F(b, 0).stealth);
}

// 段階 72: 持ち場を追う CPU の分隊は、動く・止まるを繰り返さない。
TEST(rev34_cpu_squads_move_without_stop_and_go) {
    SetupConfig sc;
    sc.enemyAi = 2;
    Battle b(toBattleConfig(sc));
    AiRunner r(sc);
    int samples = 0, still = 0;
    for (int i = 0; i < 60 * kTicksPerSec; ++i) {
        r.update(b);
        std::vector<Vec2> before;
        for (const Fleet& f : b.fleets()) before.push_back(f.pos);
        b.tick();
        if (i < 30 * kTicksPerSec) continue;
        for (size_t k = 0; k < before.size(); ++k) {
            const Fleet& f = b.fleets()[k];
            if (!f.alive || f.team != 1 || f.index < 2) continue;
            ++samples;
            if (dist(before[k], f.pos) < 0.05) ++still;
        }
    }
    CHECK(samples > 0);
    CHECK(still * 20 < samples);  // 止まっている tick は 5% 未満
}
