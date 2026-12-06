// 段階 49（修正 23）の core: 分隊どうしは重ならない／分隊の速力 tune.squadSpeed／ミサイルは当たれば 1 発で撃破／
// Battle::fireMissileVolley／Battle::isPointVisible／formatTuneLines。仕様は docs/plans/34-revision23.md の「A. core」。
// 実装の中身には触れず、公開の API（位置・隻数・発射数・設定の文字列）だけで確かめる。
#include <cmath>
#include <string>
#include <vector>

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

const double kEps23 = 1e-6;
const double kMinSquadGap = 12.0;  // 2 × 分隊の半径（6）

// 1v1。味方旗艦 id 0 と敵旗艦 id 1 を、分隊を試す場所（2500,2500）から遠くへ離す。
Battle neutralBattle(BattleConfig c = fastConfig()) {
    Battle b(c);
    CHECK(b.warpFleet(0, Vec2{2500.0, 4200.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 800.0}));
    return b;
}

// 艦隊 id の分隊を 1 つ切り出して（味方は旗艦 0、敵は旗艦 1 から）、p に置く。戻り値は分隊の id。
int addSquadAt(Battle& b, int mainId, Vec2 p) {
    CHECK(b.splitSquadron(mainId, 1));
    int id = b.fleets().back().id;
    CHECK(b.warpFleet(id, p));
    return id;
}

bool same(Vec2 a, Vec2 b, double eps = 1e-9) { return near(a.x, b.x, eps) && near(a.y, b.y, eps); }

// ---- 分隊の速力 ----

// 分隊 1 つを (2500,2500) から北（y が減る向き）へ遠い目的地に向けて、1 tick 進めた移動量。
double squadStepWithSpeed(int squadSpeed) {
    BattleConfig c = fastConfig();
    c.tune.squadSpeed = squadSpeed;
    Battle b = neutralBattle(c);
    int sq = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    CHECK(b.setDestination(sq, Vec2{2500.0, 1500.0}));
    b.tick();
    return dist(F(b, sq).pos, Vec2{2500.0, 2500.0});
}

// 旗艦を速度レベル level にして、同じ条件で 1 tick 進めた移動量（旗艦と分隊は同じ速度の配分 100）。
double flagStepAtLevel(int level) {
    Battle b = neutralBattle();
    CHECK(b.warpFleet(0, Vec2{2500.0, 2500.0}));
    CHECK(b.setSpeed(0, level));
    CHECK(b.setDestination(0, Vec2{2500.0, 1500.0}));
    b.tick();
    return dist(F(b, 0).pos, Vec2{2500.0, 2500.0});
}

bool sameTune23(const WeaponTuning& a, const WeaponTuning& b) {
    return a.laserRange == b.laserRange && a.missileRange == b.missileRange && a.laserMultiplier == b.laserMultiplier &&
           a.missileSpeed == b.missileSpeed && a.missilesPerFullFleet == b.missilesPerFullFleet &&
           a.fleetCircleRadius == b.fleetCircleRadius && a.fleetSearchMin == b.fleetSearchMin &&
           a.fleetSearchMax == b.fleetSearchMax && a.squadSearchRadius == b.squadSearchRadius &&
           a.lockSquadMax == b.lockSquadMax && a.squadSpeed == b.squadSpeed;
}

bool hasLine(const std::string& text, const std::string& line) {
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string l = text.substr(pos, eol - pos);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l == line) return true;
        pos = eol + 1;
    }
    return false;
}

int countNonEmptyLines(const std::string& text) {
    int n = 0;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        if (eol > pos) ++n;
        pos = eol + 1;
    }
    return n;
}

// ---- ミサイル・volley の場面 ----
// 味方旗艦 id 0（攻撃 100）(2500,3000)。敵旗艦 id 1 は遠い (2500,1000)。敵分隊（1 隻）:
//   id 2 = A (2500,2750)  距離 250: 見える・射程内
//   id 3 = B (2560,2850)  距離 約 161: 見える・射程内（A より近い）
//   id 4 = C (2000,3000)  距離 500: 旗艦の視界（最大 400）の外 = 見えない・射程内
//   id 5 = D (2500,2000)  距離 1000: 味方分隊（id 6）が近くにいて見える・射程（900）の外
// 味方分隊 id 6 は D の手前 (2500,2100)。
Battle volleyScene(BattleConfig c) {
    Battle b(c);
    CHECK(b.splitSquadron(1, 4));  // 敵分隊 id 2..5
    CHECK(b.splitSquadron(0, 1));  // 味方分隊 id 6
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 2750.0}));
    CHECK(b.warpFleet(3, Vec2{2560.0, 2850.0}));
    CHECK(b.warpFleet(4, Vec2{2000.0, 3000.0}));
    CHECK(b.warpFleet(5, Vec2{2500.0, 2000.0}));
    CHECK(b.warpFleet(6, Vec2{2500.0, 2100.0}));
    CHECK(b.isVisible(0, 2));
    CHECK(b.isVisible(0, 3));
    CHECK(!b.isVisible(0, 4));
    CHECK(b.isVisible(0, 5));
    return b;
}

BattleConfig attackerConfig() {
    return makeConfig(1, StatusAllocation{0, 0, 100}, StatusAllocation{100, 0, 0});
}

// 旗艦 id 0 の弾を n 発にして作り直す（snapshot 経由。config も引き継がれる）。
Battle withMissiles(const Battle& b, int fleetId, int n) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(fleetId)].missiles = n;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

std::vector<int> liveMissileTargets(const Battle& b) {
    std::vector<int> v;
    for (const Missile& m : b.missiles())
        if (m.alive) v.push_back(m.targetFleetId);
    return v;
}

bool eq(const std::vector<int>& a, const std::vector<int>& b) { return a == b; }

// 単発のミサイル場面: rev20 と同じ形。敵分隊 id 3 を味方旗艦から d 離す。見張りの味方分隊 id 2 付き。
Battle singleMissileScene(BattleConfig c, double d) {
    Battle b(c);
    CHECK(b.splitSquadron(0, 1));  // id 2
    CHECK(b.splitSquadron(1, 1));  // id 3
    CHECK(b.warpFleet(3, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    CHECK(b.warpFleet(2, Vec2{2500.0, 3150.0}));
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0 + d}));
    CHECK(b.isVisible(0, 3));
    return b;
}

// 発射してから、ミサイルがなくなるまでの tick 数（命中）。最大 limit。
int ticksUntilNoMissile(Battle& b, int limit = 3000) {
    for (int i = 1; i <= limit; ++i) {
        b.tick();
        if (aliveMissiles(b) == 0) return i;
    }
    return -1;
}

}  // namespace

// =============================== 1. 分隊どうしは重ならない ===============================

TEST(rev23_close_allied_squads_are_pushed_apart_half_each_radially) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    int c = addSquadAt(b, 0, Vec2{2508.0, 2500.0});  // 距離 8 < 12
    b.tick();
    CHECK(dist(F(b, a).pos, F(b, c).pos) >= kMinSquadGap - kEps23);
    CHECK(near(F(b, a).pos.x + F(b, c).pos.x, 2500.0 + 2508.0, kEps23));  // 半分ずつ = 中点は動かない
    CHECK(near(F(b, a).pos.y, 2500.0, kEps23) && near(F(b, c).pos.y, 2500.0, kEps23));  // 放射状（元の線上）
    CHECK(F(b, a).pos.x < F(b, c).pos.x);  // 元の側へ離れる（入れ替わらない）
}

TEST(rev23_close_diagonal_allied_squads_keep_their_line_when_pushed) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    int c = addSquadAt(b, 0, Vec2{2506.0, 2506.0});  // 距離 約 8.49
    b.tick();
    Vec2 pa = F(b, a).pos, pc = F(b, c).pos;
    CHECK(dist(pa, pc) >= kMinSquadGap - kEps23);
    CHECK(near((pa.x + pc.x) / 2.0, 2503.0, kEps23) && near((pa.y + pc.y) / 2.0, 2503.0, kEps23));
    CHECK(near(pc.x - pa.x, pc.y - pa.y, 1e-6));  // 45 度の線のまま
}

TEST(rev23_enemy_squads_are_also_pushed_apart) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 1, Vec2{2500.0, 2500.0});
    int c = addSquadAt(b, 1, Vec2{2500.0, 2505.0});
    b.tick();
    CHECK(dist(F(b, a).pos, F(b, c).pos) >= kMinSquadGap - kEps23);
    CHECK(near(F(b, a).pos.y + F(b, c).pos.y, 2500.0 + 2505.0, kEps23));
}

TEST(rev23_ally_and_enemy_squads_are_pushed_apart) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    int e = addSquadAt(b, 1, Vec2{2507.0, 2500.0});
    b.tick();
    CHECK(dist(F(b, a).pos, F(b, e).pos) >= kMinSquadGap - kEps23);
    CHECK(near(F(b, a).pos.x + F(b, e).pos.x, 2500.0 + 2507.0, kEps23));
}

TEST(rev23_squads_of_different_players_on_the_same_team_are_pushed_apart) {
    Battle b(makeConfig(2, StatusAllocation{100, 0, 0}, StatusAllocation{0, 100, 0}));
    int main1 = -1, main2 = -1;  // 味方の主艦隊（index 1）を player ごとに探す
    for (const Fleet& f : b.fleets())
        if (f.team == 0 && f.index == 1) (f.player == 1 ? main1 : main2) = f.id;
    CHECK(main1 >= 0 && main2 >= 0);
    CHECK(b.splitSquadron(main1, 1));
    int s1 = b.fleets().back().id;
    CHECK(b.splitSquadron(main2, 1));
    int s2 = b.fleets().back().id;
    CHECK(F(b, s1).player != F(b, s2).player);
    CHECK(b.warpFleet(s1, Vec2{2500.0, 2500.0}));
    CHECK(b.warpFleet(s2, Vec2{2503.0, 2500.0}));
    b.tick();
    CHECK(dist(F(b, s1).pos, F(b, s2).pos) >= kMinSquadGap - kEps23);
}

TEST(rev23_squads_at_exactly_the_same_point_are_separated) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    int c = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    b.tick();
    Vec2 pa = F(b, a).pos, pc = F(b, c).pos;
    CHECK(std::isfinite(pa.x) && std::isfinite(pa.y) && std::isfinite(pc.x) && std::isfinite(pc.y));
    CHECK(dist(pa, pc) >= kMinSquadGap - kEps23);
    CHECK(near((pa.x + pc.x) / 2.0, 2500.0, kEps23) && near((pa.y + pc.y) / 2.0, 2500.0, kEps23));
}

TEST(rev23_squads_far_enough_apart_do_not_move) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    int c = addSquadAt(b, 0, Vec2{2520.0, 2500.0});   // 20 ≥ 12
    int d = addSquadAt(b, 1, Vec2{2500.0, 2512.0});   // ちょうど 12（未満ではない）
    Vec2 pa = F(b, a).pos, pc = F(b, c).pos, pd = F(b, d).pos;
    for (int i = 0; i < 5; ++i) b.tick();
    CHECK(same(F(b, a).pos, pa));
    CHECK(same(F(b, c).pos, pc));
    CHECK(same(F(b, d).pos, pd));
}

TEST(rev23_pushing_only_touches_the_close_pair) {
    Battle b = neutralBattle();
    int a = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    int c = addSquadAt(b, 0, Vec2{2506.0, 2500.0});
    int far = addSquadAt(b, 0, Vec2{2800.0, 2500.0});
    b.tick();
    CHECK(same(F(b, far).pos, Vec2{2800.0, 2500.0}));
    CHECK(dist(F(b, a).pos, F(b, c).pos) >= kMinSquadGap - kEps23);
}

TEST(rev23_gathering_squad_entering_the_fleet_circle_still_merges_when_another_squad_is_beside_it) {
    Battle b = neutralBattle();
    Vec2 flag = F(b, 0).pos;
    double r = static_cast<double>(b.tune().fleetCircleRadius);
    int a = addSquadAt(b, 0, Vec2{flag.x + r - 3.0, flag.y});         // 円の内側ぎりぎり
    int other = addSquadAt(b, 0, Vec2{flag.x + r + 3.0, flag.y});     // 並んで止まっている別の分隊（外側）
    CHECK(b.orderGather(a));
    for (int i = 0; i < 20 && F(b, a).alive; ++i) b.tick();
    CHECK(!F(b, a).alive);   // 妨げられず、艦隊に合流して消える
    CHECK_EQ(F(b, a).ships, 0);
    CHECK(F(b, other).alive);
}

TEST(rev23_many_overlapping_squads_all_gather_into_the_fleet) {
    Battle b = neutralBattle();
    Vec2 flag = F(b, 0).pos;
    CHECK(b.splitSquadron(0, 5));
    std::vector<int> ids;
    for (size_t i = 0; i < b.fleets().size(); ++i)
        if (b.fleets()[i].index >= 2 && b.fleets()[i].team == 0) ids.push_back(b.fleets()[i].id);
    CHECK_EQ(ids.size(), 5u);
    for (size_t i = 0; i < ids.size(); ++i) {
        CHECK(b.warpFleet(ids[i], Vec2{flag.x + 400.0 + 3.0 * static_cast<double>(i), flag.y}));  // 重なる並び
        CHECK(b.orderGather(ids[i]));
    }
    for (int i = 0; i < 90 * kTicksPerSec; ++i) b.tick();
    for (int id : ids) CHECK(!F(b, id).alive);
}

// =============================== 2. 分隊の速力 ===============================

TEST(rev23_squadSpeed_default_is_5) {
    CHECK_EQ(defaultWeaponTuning().squadSpeed, 5);
    CHECK_EQ(WeaponTuning{}.squadSpeed, 5);
    CHECK_EQ(defaultSettings().tune.squadSpeed, 5);
    CHECK_EQ(parseSettings("").tune.squadSpeed, 5);
}

TEST(rev23_squadSpeed_is_saved_and_read_back_under_tune_squadSpeed) {
    std::string text = serializeSettings(defaultSettings());
    CHECK(hasLine(text, "tune.squadSpeed=5"));
    Settings s = defaultSettings();
    for (int v : {1, 2, 7, 10}) {
        s.tune.squadSpeed = v;
        std::string t = serializeSettings(s);
        CHECK(hasLine(t, "tune.squadSpeed=" + std::to_string(v)));
        CHECK_EQ(parseSettings(t).tune.squadSpeed, v);
    }
}

TEST(rev23_squadSpeed_is_clamped_to_1_to_10_on_load_and_save) {
    CHECK_EQ(parseSettings("tune.squadSpeed=0\n").tune.squadSpeed, 1);
    CHECK_EQ(parseSettings("tune.squadSpeed=-5\n").tune.squadSpeed, 1);
    CHECK_EQ(parseSettings("tune.squadSpeed=11\n").tune.squadSpeed, 10);
    CHECK_EQ(parseSettings("tune.squadSpeed=999999\n").tune.squadSpeed, 10);
    CHECK_EQ(parseSettings("tune.squadSpeed=1\n").tune.squadSpeed, 1);
    CHECK_EQ(parseSettings("tune.squadSpeed=10\n").tune.squadSpeed, 10);
    CHECK_EQ(parseSettings("tune.squadSpeed=abc\n").tune.squadSpeed, 5);  // 数でなければ既定のまま
    Settings s = defaultSettings();
    s.tune.squadSpeed = 99;
    CHECK(hasLine(serializeSettings(s), "tune.squadSpeed=10"));
    s.tune.squadSpeed = 0;
    CHECK(hasLine(serializeSettings(s), "tune.squadSpeed=1"));
}

TEST(rev23_legacy_missileHitRadius_and_missileDamageRatio_lines_are_ignored) {
    Settings r = parseSettings(
        "format=5\ntune.missileHitRadius=9\ntune.missileDamageRatio=35\ntune.laserMultiplier=75\ntune.squadSpeed=8\nvolume.bgm=3\n");
    WeaponTuning e = gameDefaultTuning();
    e.laserMultiplier = 75;
    e.squadSpeed = 8;
    CHECK(sameTune23(r.tune, e));  // 旧行は他の項目に影響しない
    CHECK_EQ(r.bgmVolume, 3);
    Settings o = parseSettings("format=5\ntune.missileHitRadius=9\ntune.missileDamageRatio=35\n");
    CHECK(sameTune23(o.tune, gameDefaultTuning()));
    std::string out = serializeSettings(r);
    CHECK(out.find("missileHitRadius") == std::string::npos);
    CHECK(out.find("missileDamageRatio") == std::string::npos);
    std::string def = serializeSettings(defaultSettings());
    CHECK(def.find("missileHitRadius") == std::string::npos);
    CHECK(def.find("missileDamageRatio") == std::string::npos);
}

TEST(rev23_squad_moves_faster_than_the_top_fleet_speed_by_default) {
    double flag4 = flagStepAtLevel(4);
    double squad = squadStepWithSpeed(5);  // 既定の 5
    CHECK(flag4 > 0.0);
    CHECK(squad > flag4 + 1e-9);
    BattleConfig c = fastConfig();         // 何も指定しない既定の調整値でも同じ
    Battle b = neutralBattle(c);
    int sq = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    CHECK(b.setDestination(sq, Vec2{2500.0, 1500.0}));
    b.tick();
    CHECK(near(dist(F(b, sq).pos, Vec2{2500.0, 2500.0}), squad, kEps23));
}

TEST(rev23_squad_step_follows_squadSpeed_and_matches_fleet_conversion_up_to_4) {
    for (int k = 1; k <= 4; ++k)
        CHECK(near(squadStepWithSpeed(k), flagStepAtLevel(k), kEps23));  // 同じ換算
    double prev = squadStepWithSpeed(4);
    for (int k = 5; k <= 10; ++k) {
        double s = squadStepWithSpeed(k);
        CHECK(s > prev + 1e-9);  // 大きいほど速い
        prev = s;
    }
}

TEST(rev23_squad_speedLevel_is_squadSpeed_while_moving_or_gathering_and_0_when_stopped) {
    for (int k : {5, 8, 10}) {
        BattleConfig c = fastConfig();
        c.tune.squadSpeed = k;
        Battle b = neutralBattle(c);
        int sq = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
        CHECK_EQ(F(b, sq).speedLevel, 0);
        CHECK(b.setDestination(sq, Vec2{2500.0, 1500.0}));
        CHECK_EQ(F(b, sq).speedLevel, k);
        b.tick();
        CHECK_EQ(F(b, sq).speedLevel, k);
        for (int i = 0; i < 60 * kTicksPerSec && F(b, sq).hasDest; ++i) b.tick();
        CHECK(!F(b, sq).hasDest);
        CHECK_EQ(F(b, sq).speedLevel, 0);  // 着いたら 0
        CHECK(b.warpFleet(sq, Vec2{2500.0, 2500.0}));
        CHECK(b.orderGather(sq));
        CHECK_EQ(F(b, sq).speedLevel, std::min(k + 1, 10));  // 集合中は 1 速い（段階 99）
        b.tick();
        CHECK_EQ(F(b, sq).speedLevel, std::min(k + 1, 10));
    }
}

TEST(rev23_gathering_squad_step_uses_squadSpeed) {
    BattleConfig c = fastConfig();
    c.tune.squadSpeed = 9;
    Battle b = neutralBattle(c);
    int sq = addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    CHECK(b.orderGather(sq));
    b.tick();
    CHECK(near(dist(F(b, sq).pos, Vec2{2500.0, 2500.0}), squadStepWithSpeed(10), kEps23));
}

TEST(rev23_top_fleet_speed_stays_4) {
    CHECK_EQ(kMaxSpeed, 4);
    Battle b = neutralBattle();
    CHECK_EQ(F(b, 0).speedLevel, 4);
    b.setSpeed(0, 5);  // 戻り値は問わない。4 を超えないことだけを確かめる
    CHECK(F(b, 0).speedLevel <= 4);
    b.setSpeed(0, 10);
    CHECK(F(b, 0).speedLevel <= 4);
    CHECK(b.setSpeed(0, 4));
    CHECK_EQ(F(b, 0).speedLevel, 4);
    CHECK(near(flagStepAtLevel(4), fleetSpeed(4, 100) / kTicksPerSec, kEps23));
}

namespace {
BattleSnapshot snapWithSquad() {
    Battle b = neutralBattle();
    addSquadAt(b, 0, Vec2{2500.0, 2500.0});
    return b.snapshot();
}
bool restores(const BattleSnapshot& s) {
    Battle r(BattleConfig{});
    return Battle::fromSnapshot(s, r);
}
}  // namespace

TEST(rev23_save_accepts_squad_speedLevel_5_to_10_and_keeps_it) {
    for (int lv = 0; lv <= 10; ++lv) {
        BattleSnapshot s = snapWithSquad();
        s.fleets[2].speedLevel = lv;
        Battle r(BattleConfig{});
        bool ok = Battle::fromSnapshot(s, r);
        CHECK(ok);
        if (ok) CHECK_EQ(F(r, 2).speedLevel, lv);
    }
}

TEST(rev23_save_rejects_squad_speedLevel_above_10_or_negative) {
    for (int lv : {11, 12, 100, -1, -5}) {
        BattleSnapshot s = snapWithSquad();
        s.fleets[2].speedLevel = lv;
        CHECK(!restores(s));
    }
}

TEST(rev23_save_main_fleet_speedLevel_still_limited_to_4) {
    for (int lv = 0; lv <= 4; ++lv) {
        BattleSnapshot s = snapWithSquad();
        s.fleets[0].speedLevel = lv;
        CHECK(restores(s));
    }
    for (int lv : {5, 9, 11, -1}) {
        BattleSnapshot s = snapWithSquad();
        s.fleets[0].speedLevel = lv;
        CHECK(!restores(s));
        BattleSnapshot e = snapWithSquad();
        e.fleets[1].speedLevel = lv;
        CHECK(!restores(e));  // 敵の主艦隊も同じ
    }
}

TEST(rev23_save_file_parse_uses_the_same_squad_speed_limit) {
    auto parses = [](int squadLevel) {
        SaveData d;
        d.setup.playersChoice = 1;
        d.setup.allocation = StatusAllocation{100, 0, 0};
        d.battle = snapWithSquad();
        d.battle.fleets[2].speedLevel = squadLevel;
        d.selectedFleetId = 0;
        d.lastSquadronId = 2;
        SaveData out;
        std::string err;
        return parseSave(serializeSave(d), out, &err);
    };
    CHECK(parses(4));   // 土台の確認（この場面自体は読める）
    CHECK(parses(5));
    CHECK(parses(10));
    CHECK(!parses(11));
    CHECK(!parses(-1));
}

// =============================== 3. ミサイルは当たれば 1 発で撃破 ===============================

TEST(rev23_missile_destroys_a_squad_in_one_hit) {
    Battle b = singleMissileScene(attackerConfig(), 800.0);
    CHECK_EQ(F(b, 3).ships, 1);
    CHECK(b.fireMissile(0, 3));
    CHECK(ticksUntilNoMissile(b) > 0);
    CHECK_EQ(F(b, 3).ships, 0);
    CHECK(!F(b, 3).alive);
}

TEST(rev23_missile_destroys_a_big_squad_in_one_hit_too) {
    Battle b = singleMissileScene(attackerConfig(), 800.0);
    b = withShips(b, 3, 15000);
    CHECK_EQ(F(b, 3).ships, 15000);
    CHECK(b.fireMissile(0, 3));
    CHECK(ticksUntilNoMissile(b) > 0);
    CHECK_EQ(F(b, 3).ships, 0);  // 隻数に関わらず 1 発で 0
    CHECK(!F(b, 3).alive);
    CHECK_EQ(F(b, 1).ships, 15000);  // 主艦隊は巻き込まない
    CHECK_EQ(F(b, 0).ships, 15000);
}

TEST(rev23_missile_result_does_not_depend_on_laser_multiplier) {
    for (int mul : {1, 5, 10, 50, 100}) {
        BattleConfig c = attackerConfig();
        c.tune.laserMultiplier = mul;
        Battle b = singleMissileScene(c, 800.0);
        b = withShips(b, 3, 15000);
        CHECK(b.fireMissile(0, 3));
        CHECK(ticksUntilNoMissile(b) > 0);
        CHECK_EQ(F(b, 3).ships, 0);
        CHECK(!F(b, 3).alive);
    }
}

TEST(rev23_missile_result_does_not_depend_on_attack_or_defense) {
    // 攻撃が 0 でも、防御が最大でも、1 発で撃破。
    for (int atk : {0, 50}) {
        BattleConfig c = makeConfig(1, StatusAllocation{100 - atk, 0, atk}, StatusAllocation{0, 100, 0});
        Battle b = singleMissileScene(c, 800.0);
        b = withShips(b, 3, 15000);
        CHECK(b.fireMissile(0, 3));
        CHECK(ticksUntilNoMissile(b) > 0);
        CHECK_EQ(F(b, 3).ships, 0);
    }
}

TEST(rev23_missile_hits_when_within_one_tick_of_travel) {
    // 速さ v/tick。距離 D からの命中は、D / v tick 前後（±2 tick）。手前では当たらず、その先でも遠くまで飛ばない。
    Battle b = singleMissileScene(attackerConfig(), 800.0);
    double step = static_cast<double>(b.tune().missileSpeed) / kTicksPerSec;
    double d = dist(F(b, 0).pos, F(b, 3).pos);
    CHECK(b.fireMissile(0, 3));
    int n = ticksUntilNoMissile(b);
    CHECK(n > 0);
    CHECK(static_cast<double>(n) >= d / step - 2.0);
    CHECK(static_cast<double>(n) <= d / step + 2.0);
    CHECK_EQ(F(b, 3).ships, 0);
}

TEST(rev23_missile_does_not_kill_before_it_arrives) {
    Battle b = singleMissileScene(attackerConfig(), 800.0);
    CHECK(b.fireMissile(0, 3));
    for (int i = 0; i < 60; ++i) b.tick();  // 800 ÷ 6.67 ≒ 120 tick かかる
    CHECK_EQ(aliveMissiles(b), 1);
    CHECK_EQ(F(b, 3).ships, 1);
    CHECK(F(b, 3).alive);
}

// =============================== 4. fireMissileVolley ===============================

TEST(rev23_volley_fires_one_missile_per_valid_target_in_the_same_tick) {
    Battle b = volleyScene(attackerConfig());
    int ammo = F(b, 0).missiles;
    int tick = b.tickCount();
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 2);
    CHECK_EQ(b.tickCount(), tick);                 // tick を進めず、その場で 2 発
    CHECK_EQ(aliveMissiles(b), 2);
    CHECK_EQ(F(b, 0).missiles, ammo - 2);
    CHECK(eq(liveMissileTargets(b), std::vector<int>{2, 3}));  // 順番どおり
    for (const Missile& m : b.missiles()) CHECK_EQ(m.team, 0);
}

TEST(rev23_volley_with_one_target_is_one_missile) {
    Battle b = volleyScene(attackerConfig());
    int ammo = F(b, 0).missiles;
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{3}), 1);
    CHECK_EQ(F(b, 0).missiles, ammo - 1);
    CHECK(eq(liveMissileTargets(b), std::vector<int>{3}));
}

TEST(rev23_volley_stops_when_ammo_runs_out_in_the_given_order) {
    Battle base = volleyScene(attackerConfig());
    Battle b = withMissiles(base, 0, 1);
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{3, 2}), 1);
    CHECK_EQ(F(b, 0).missiles, 0);
    CHECK(eq(liveMissileTargets(b), std::vector<int>{3}));  // 先頭から順に。弾が尽きたらそこまで

    Battle c = withMissiles(base, 0, 2);
    CHECK_EQ(c.fireMissileVolley(0, std::vector<int>{2, 3, 5}), 2);  // 5 は射程外だが、そもそも弾が足りない
    CHECK_EQ(F(c, 0).missiles, 0);
    CHECK(eq(liveMissileTargets(c), std::vector<int>{2, 3}));

    Battle d = withMissiles(base, 0, 0);
    CHECK_EQ(d.fireMissileVolley(0, std::vector<int>{2}), 0);
    CHECK_EQ(aliveMissiles(d), 0);
}

TEST(rev23_volley_excludes_invalid_targets_and_keeps_the_valid_ones) {
    Battle b = volleyScene(attackerConfig());
    int ammo = F(b, 0).missiles;
    // 敵の主艦隊 1・見えない C(4)・射程外の D(5)・味方分隊 6・自分 0・範囲外 99・-1 は除外。A(2), B(3) だけ撃つ。
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{1, 4, 5, 6, 0, 2, -1, 99, 3}), 2);
    CHECK_EQ(F(b, 0).missiles, ammo - 2);
    CHECK(eq(liveMissileTargets(b), std::vector<int>{2, 3}));
}

TEST(rev23_volley_with_only_invalid_targets_fires_nothing) {
    Battle b = volleyScene(attackerConfig());
    int ammo = F(b, 0).missiles;
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{1}), 0);         // 敵の主艦隊
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{4}), 0);         // 見えない
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{5}), 0);         // 射程外
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{6}), 0);         // 味方の分隊
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{}), 0);          // 空
    CHECK_EQ(aliveMissiles(b), 0);
    CHECK_EQ(F(b, 0).missiles, ammo);
}

TEST(rev23_volley_respects_cooldown_and_sets_it_once_after_all_shots) {
    BattleConfig c = attackerConfig();
    c.missileIntervalTicks = 60;
    Battle b = volleyScene(c);
    int ammo = F(b, 0).missiles;
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 2);
    CHECK_EQ(F(b, 0).missileCooldown, 60);   // 2 発撃っても 1 回分（120 ではない）
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 0);   // クールダウン中
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2}), 0);
    CHECK_EQ(aliveMissiles(b), 2);
    CHECK_EQ(F(b, 0).missiles, ammo - 2);
    CHECK_EQ(F(b, 0).missileCooldown, 60);
    for (int i = 0; i < 10; ++i) b.tick();
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 0);   // まだ
}

TEST(rev23_volley_cooldown_is_not_set_when_nothing_was_fired) {
    BattleConfig c = attackerConfig();
    c.missileIntervalTicks = 60;
    Battle b = volleyScene(c);
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{1, 4, 5}), 0);
    CHECK_EQ(F(b, 0).missileCooldown, 0);
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2}), 1);       // 無効だけの試みが次の発射を邪魔しない
}

TEST(rev23_volley_without_interval_can_be_repeated_at_once) {
    Battle b = volleyScene(attackerConfig());  // 間隔 0
    int ammo = F(b, 0).missiles;
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 2);
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 2);
    CHECK_EQ(aliveMissiles(b), 4);
    CHECK_EQ(F(b, 0).missiles, ammo - 4);
}

TEST(rev23_volley_missiles_destroy_each_locked_squad) {
    Battle b = volleyScene(attackerConfig());
    CHECK_EQ(b.fireMissileVolley(0, std::vector<int>{2, 3}), 2);
    CHECK(ticksUntilNoMissile(b) > 0);
    CHECK(!F(b, 2).alive && F(b, 2).ships == 0);
    CHECK(!F(b, 3).alive && F(b, 3).ships == 0);
    CHECK(F(b, 4).alive && F(b, 5).alive && F(b, 1).alive);  // ロックしなかった敵は無事
}

// ---- orderTorpidAt（view.cpp）----

TEST(rev23_orderTorpidAt_fires_at_every_valid_locked_squad) {
    Battle b = volleyScene(attackerConfig());
    int ammo = F(b, 0).missiles;
    CHECK(orderTorpidAt(b, 0, std::vector<int>{2, 3}));
    CHECK_EQ(F(b, 0).missiles, ammo - 2);
    CHECK(eq(liveMissileTargets(b), std::vector<int>{2, 3}));
}

TEST(rev23_orderTorpidAt_single_valid_lock_fires_only_at_it_even_if_not_nearest) {
    Battle b = volleyScene(attackerConfig());
    CHECK_EQ(b.nearestVisibleEnemy(0), 3);  // 前提: 最寄りは B
    CHECK(orderTorpidAt(b, 0, std::vector<int>{2}));
    CHECK(eq(liveMissileTargets(b), std::vector<int>{2}));
}

TEST(rev23_orderTorpidAt_ignores_invalid_ones_in_the_lock_list) {
    Battle b = volleyScene(attackerConfig());
    CHECK(orderTorpidAt(b, 0, std::vector<int>{1, 2, 4}));  // 敵旗艦・見えない分隊は除いて A だけ
    CHECK(eq(liveMissileTargets(b), std::vector<int>{2}));
}

TEST(rev23_orderTorpidAt_without_valid_lock_fires_one_at_the_nearest) {
    Battle b = volleyScene(attackerConfig());
    int ammo = F(b, 0).missiles;
    CHECK(orderTorpidAt(b, 0, std::vector<int>{}));
    CHECK_EQ(F(b, 0).missiles, ammo - 1);
    CHECK(eq(liveMissileTargets(b), std::vector<int>{3}));  // 最寄り 1 発

    Battle c = volleyScene(attackerConfig());
    CHECK(orderTorpidAt(c, 0, std::vector<int>{1, 4, 5}));  // ロックはあるが有効な分隊が 1 つも無い
    CHECK_EQ(F(c, 0).missiles, ammo - 1);
    CHECK(eq(liveMissileTargets(c), std::vector<int>{3}));
}

// =============================== 5. isPointVisible ===============================

namespace {
Battle visibilityScene() {
    Battle b(fastConfig());
    CHECK(b.warpFleet(0, Vec2{2500.0, 3000.0}));
    CHECK(b.warpFleet(1, Vec2{2500.0, 1000.0}));
    return b;
}
}  // namespace

TEST(rev23_isPointVisible_is_inside_the_search_circle_of_a_living_fleet) {
    Battle b = visibilityScene();
    double r = b.searchRadiusOf(0);
    CHECK(r > 0.0);
    CHECK(b.isPointVisible(0, Vec2{2500.0, 3000.0}));
    CHECK(b.isPointVisible(0, Vec2{2500.0 + r - 1.0, 3000.0}));
    CHECK(b.isPointVisible(0, Vec2{2500.0, 3000.0 - r + 1.0}));
    CHECK(!b.isPointVisible(0, Vec2{2500.0 + r + 1.0, 3000.0}));
    CHECK(!b.isPointVisible(0, Vec2{2500.0, 3000.0 - r - 1.0}));
    CHECK(!b.isPointVisible(0, Vec2{100.0, 100.0}));
}

TEST(rev23_isPointVisible_is_per_team) {
    Battle b = visibilityScene();
    CHECK(b.isPointVisible(0, Vec2{2500.0, 3000.0}));
    CHECK(!b.isPointVisible(1, Vec2{2500.0, 3000.0}));
    CHECK(b.isPointVisible(1, Vec2{2500.0, 1000.0}));
    CHECK(!b.isPointVisible(0, Vec2{2500.0, 1000.0}));
    double r1 = b.searchRadiusOf(1);
    CHECK(b.isPointVisible(1, Vec2{2500.0, 1000.0 + r1 - 1.0}));
    CHECK(!b.isPointVisible(1, Vec2{2500.0, 1000.0 + r1 + 1.0}));
}

TEST(rev23_isPointVisible_is_the_union_over_all_fleets_with_their_own_radius) {
    Battle b = visibilityScene();
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{4000.0, 3000.0}));
    double rs = b.searchRadiusOf(2);
    CHECK(near(rs, static_cast<double>(b.tune().squadSearchRadius)));
    CHECK(b.isPointVisible(0, Vec2{4000.0 + rs - 1.0, 3000.0}));   // 分隊の円
    CHECK(!b.isPointVisible(0, Vec2{4000.0 + rs + 1.0, 3000.0}));
    CHECK(b.isPointVisible(0, Vec2{2500.0, 3000.0}));               // 旗艦の円
    CHECK(!b.isPointVisible(0, Vec2{3250.0, 3000.0}));              // どちらの円にも入らない中間
}

TEST(rev23_isPointVisible_ignores_dead_fleets) {
    Battle b = visibilityScene();
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.warpFleet(2, Vec2{4000.0, 3000.0}));
    CHECK(b.isPointVisible(0, Vec2{4000.0, 3000.0}));
    BattleSnapshot s = b.snapshot();
    s.fleets[2].alive = false;
    s.fleets[2].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    CHECK(!r.isPointVisible(0, Vec2{4000.0, 3000.0}));
    CHECK(r.isPointVisible(0, Vec2{2500.0, 3000.0}));  // 生きている旗艦は有効
}

TEST(rev23_isPointVisible_uses_the_same_radius_as_isVisible) {
    Battle b = visibilityScene();
    double r = b.searchRadiusOf(0);
    for (double off : {-50.0, -5.0, 5.0, 50.0}) {
        CHECK(b.warpFleet(1, Vec2{2500.0, 3000.0 - r - off}));  // 敵旗艦を視界円の縁の少し内/外へ
        CHECK_EQ(b.isVisible(0, 1), b.isPointVisible(0, F(b, 1).pos));
        CHECK_EQ(b.isVisible(0, 1), off < 0.0);
    }
}

TEST(rev23_isPointVisible_follows_a_changed_search_radius) {
    Battle b = visibilityScene();
    WeaponTuning t = defaultWeaponTuning();
    t.fleetSearchMin = 600;
    t.fleetSearchMax = 600;
    b.setTune(t);
    CHECK(b.isPointVisible(0, Vec2{2500.0, 3000.0 - 590.0}));
    CHECK(!b.isPointVisible(0, Vec2{2500.0, 3000.0 - 610.0}));
}

// =============================== 6. formatTuneLines ===============================

TEST(rev23_formatTuneLines_has_every_item_as_tune_name_equals_value) {
    WeaponTuning t = defaultWeaponTuning();
    t.laserRange = 1000;
    t.missileRange = 2000;
    t.laserMultiplier = 75;
    t.missileSpeed = 300;
    t.missilesPerFullFleet = 30;
    t.fleetCircleRadius = 150;
    t.fleetSearchMin = 250;
    t.fleetSearchMax = 700;
    t.squadSearchRadius = 450;
    t.lockSquadMax = 3;
    t.squadSpeed = 8;
    std::string s = formatTuneLines(t, 25);
    CHECK(hasLine(s, "tune.laserRange=1000"));
    CHECK(hasLine(s, "tune.missileRange=2000"));
    CHECK(hasLine(s, "tune.laserMultiplier=75"));
    CHECK(hasLine(s, "tune.missileSpeed=300"));
    CHECK(hasLine(s, "tune.missilesPerFullFleet=30"));
    CHECK(hasLine(s, "tune.fleetCircleRadius=150"));
    CHECK(hasLine(s, "tune.fleetSearchMin=250"));
    CHECK(hasLine(s, "tune.fleetSearchMax=700"));
    CHECK(hasLine(s, "tune.squadSearchRadius=450"));
    CHECK(hasLine(s, "tune.lockSquadMax=3"));
    CHECK(hasLine(s, "tune.squadSpeed=8"));
    CHECK(hasLine(s, "tune.missileInterval=25"));  // ミサイル間隔（10 分の 1 秒）
    CHECK_EQ(countNonEmptyLines(s), 12);           // 武装 11 + 間隔 1。余計な行は無い
    CHECK(s.find("missileHitRadius") == std::string::npos);
    CHECK(s.find("missileDamageRatio") == std::string::npos);
}

TEST(rev23_formatTuneLines_default_values) {
    std::string s = formatTuneLines(defaultWeaponTuning(), 0);
    CHECK(hasLine(s, "tune.laserRange=900"));
    CHECK(hasLine(s, "tune.squadSpeed=5"));
    CHECK(hasLine(s, "tune.missileInterval=0"));
    CHECK(s.find("missileHitRadius") == std::string::npos);
    CHECK(s.find("missileDamageRatio") == std::string::npos);
    CHECK(s.find("\r") == std::string::npos);
}

TEST(rev23_formatTuneLines_every_line_is_tune_prefixed_and_parses_back_as_settings) {
    WeaponTuning t = defaultWeaponTuning();
    t.laserMultiplier = 33;
    t.squadSpeed = 9;
    t.fleetSearchMin = 320;
    t.fleetSearchMax = 420;
    std::string s = formatTuneLines(t, 40);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t eol = s.find('\n', pos);
        if (eol == std::string::npos) eol = s.size();
        if (eol > pos) {
            std::string line = s.substr(pos, eol - pos);
            CHECK(line.rfind("tune.", 0) == 0);
            CHECK(line.find('=') != std::string::npos);
        }
        pos = eol + 1;
    }
    Settings r = parseSettings(s);  // 設定ファイルの形式そのもの
    CHECK(sameTune23(r.tune, t));
}
