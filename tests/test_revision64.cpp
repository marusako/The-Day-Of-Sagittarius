// 段階 134: TORPID はクールタイムではなく「発動回数（弾数）」。最初は tune.torpidCount（既定 10）回、補充なし。
// 1 回の発動で射程内の敵分隊すべてへ 1 発ずつ撃っても、消費は 1 回。撃てる対象がないときは減らない。
#include <string>

#include "core/save.h"
#include "core/settings.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {
Battle scene64() {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
    c.tune.torpidCount = 10;  // makeConfig は既存テスト向けに多めにしてあるので、既定の 10 に戻す
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 800.0}));
    return b;
}

void addEnemySquads(Battle& b, int n) {
    for (int i = 0; i < n; ++i) {
        CHECK(b.splitSquadron(1, 1));
        CHECK(b.warpFleet(b.fleets().back().id, Vec2{2400.0 + 40.0 * i, 2900.0}));
    }
}
}  // namespace

TEST(rev64_default_torpid_count_is_ten_and_only_flagships_hold_it) {
    CHECK_EQ(WeaponTuning{}.torpidCount, 10);
    CHECK_EQ(gameDefaultTuning().torpidCount, 10);
    CHECK_EQ(defaultSettings().tune.torpidCount, 10);
    Battle b = scene64();
    CHECK_EQ(F(b, 0).torpidLeft, 10);
    CHECK_EQ(F(b, 1).torpidLeft, 10);
    CHECK(b.splitSquadron(0, 1));
    CHECK_EQ(F(b, 2).torpidLeft, 0);  // 分隊は撃たない
}

TEST(rev64_one_activation_costs_one_even_if_it_hits_many_squads) {
    Battle b = scene64();
    addEnemySquads(b, 4);
    const size_t before = b.missiles().size();
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(b.missiles().size(), before + 4);
    CHECK_EQ(F(b, 0).torpidLeft, 9);
}

TEST(rev64_an_activation_with_no_target_costs_nothing) {
    Battle b = scene64();  // 敵分隊なし
    CHECK(!orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(F(b, 0).torpidLeft, 10);
}

TEST(rev64_no_cooldown_two_activations_in_a_row) {
    Battle b = scene64();
    addEnemySquads(b, 2);
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));  // 間の tick なしで、すぐ発動できる
    CHECK_EQ(F(b, 0).torpidLeft, 8);
}

TEST(rev64_ten_activations_then_empty_and_no_refill) {
    Battle b = scene64();
    addEnemySquads(b, 1);
    for (int i = 0; i < 10; ++i) CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(F(b, 0).torpidLeft, 0);
    CHECK(!orderTorpidAt(b, 0, std::vector<int>{}));  // 11 回目は撃てない
    for (int i = 0; i < 600; ++i) b.tick();           // 時間がたっても補充されない
    CHECK_EQ(F(b, 0).torpidLeft, 0);
}

TEST(rev64_torpid_count_follows_the_tune_at_battle_start) {
    BattleConfig c = makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{0, 0, 100});
    c.tune.torpidCount = 3;
    Battle b(c);
    CHECK_EQ(F(b, 0).torpidLeft, 3);
    CHECK_EQ(F(b, 1).torpidLeft, 3);
}

TEST(rev64_torpid_left_survives_the_save_round_trip_and_old_saves_are_rejected) {
    Battle b = scene64();
    addEnemySquads(b, 2);
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    SaveData d;
    d.battle = b.snapshot();
    const std::string text = serializeSave(d);
    SaveData p;
    std::string err;
    CHECK(parseSave(text, p, &err));
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(p.battle, r));
    CHECK_EQ(F(r, 0).torpidLeft, 9);
    std::string old = text;
    old.replace(0, std::string("TDOS-SAVE 18").size(), "TDOS-SAVE 17");
    SaveData q;
    CHECK(!parseSave(old, q, &err));
}

TEST(rev64_settings_torpidCount_is_read_only_from_format_15) {
    CHECK_EQ(parseSettings("format=14\ntune.torpidCount=3\n").tune.torpidCount, 10);
    CHECK_EQ(parseSettings("format=15\ntune.torpidCount=3\n").tune.torpidCount, 3);
    CHECK_EQ(parseSettings("format=15\ntune.torpidCount=999\n").tune.torpidCount, 100);  // 範囲は 0〜100
    CHECK(serializeSettings(defaultSettings()).rfind("format=15\n", 0) == 0);
}
