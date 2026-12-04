// 段階 51（修正 25）: 軍隊名・名前の 10 文字上限・CONDITION に並べる id。仕様は docs/plans/36-revision25.md。
#include <string>
#include <vector>

#include "core/settings.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

const char* const kWideSpace = "\xE3\x80\x80";    // U+3000
const char* const kFace = "\xF0\x9F\x98\x80";     // U+1F600（4 バイト）

std::string rep(const std::string& s, int n) {
    std::string r;
    for (int i = 0; i < n; ++i) r += s;
    return r;
}

std::string join(const std::vector<int>& v) {
    std::string r = "[";
    for (int x : v) r += std::to_string(x) + ",";
    return r + "]";
}

#define CHECK_IDS(actual, ...) CHECK_EQ(join(actual), join(std::vector<int>{__VA_ARGS__}))
#define CHECK_NONE(actual) CHECK_EQ(join(actual), std::string("[]"))

// 左下（味方の場所の近く）と右上（味方から見えない場所）。
Vec2 nearHome(const Battle& b, double dx) { return Vec2{300.0 + dx, b.mapH() - 300.0}; }
Vec2 farAway(const Battle& b, double dx = 0.0) { return Vec2{b.mapW() - 100.0 - dx, 100.0}; }

// 1v1: 味方旗艦 id 0、敵旗艦 id 1、敵分隊 id 2..(1+squads)。全部、味方の視界内。
Battle duelLocked(int squads) {
    Battle b(makeConfig(1, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.splitSquadron(1, squads));
    CHECK(b.warpFleet(0, Vec2{300.0, b.mapH() - 300.0}));
    CHECK(b.warpFleet(1, nearHome(b, 40.0)));
    for (int i = 0; i < squads; ++i) CHECK(b.warpFleet(2 + i, nearHome(b, 10.0 * i)));
    for (const Fleet& f : b.fleets()) CHECK(b.isPointVisible(0, f.pos));
    return b;
}

Battle killed(const Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    return r;
}

}  // namespace

// ---- 軍隊名 ----

TEST(rev25_army_name_default_empty) {
    CHECK_EQ(defaultSettings().armyName, std::string());
}

TEST(rev25_clampArmyName_empty_and_blank_stay_empty) {
    CHECK_EQ(clampArmyName(""), std::string());
    CHECK_EQ(clampArmyName("   "), std::string());
    CHECK_EQ(clampArmyName(std::string(" ") + kWideSpace + " "), std::string());
    CHECK_EQ(clampArmyName("\r\n"), std::string());
}

TEST(rev25_clampArmyName_removes_newlines_and_trims) {
    CHECK_EQ(clampArmyName("  SOS団宇宙軍  "), std::string("SOS団宇宙軍"));
    CHECK_EQ(clampArmyName("ab\r\ncd\n"), std::string("abcd"));
    CHECK_EQ(clampArmyName(std::string(kWideSpace) + "a b" + kWideSpace), std::string("a b"));
}

TEST(rev25_clampArmyName_cuts_at_10_codepoints) {
    CHECK_EQ(clampArmyName(rep("あ", 10)), rep("あ", 10));
    CHECK_EQ(clampArmyName(rep("あ", 11)), rep("あ", 10));
    CHECK_EQ(clampArmyName(rep(kFace, 11)), rep(kFace, 10));
    // 改行と前の空白は数えない
    CHECK_EQ(clampArmyName("  abcde\nfghijk"), std::string("abcdefghij"));
}

TEST(rev25_clampArmyName_trims_again_after_cut) {
    CHECK_EQ(clampArmyName("abcdefghi jk"), std::string("abcdefghi"));
    CHECK_EQ(clampArmyName(std::string("abcdefghi") + kWideSpace + "jk"), std::string("abcdefghi"));
}

TEST(rev25_clampFleetName_limit_is_10) {
    CHECK_EQ(clampFleetName(rep("艦", 10)), rep("艦", 10));
    CHECK_EQ(clampFleetName(rep("艦", 11)), rep("艦", 10));
    CHECK_EQ(clampFleetName(rep("a", 16)), rep("a", 10));
    CHECK_EQ(clampFleetName(""), std::string("第1艦隊"));
}

TEST(rev25_army_name_serialized_and_parsed) {
    Settings s = defaultSettings();
    CHECK(serializeSettings(s).find("\narmyName=\n") != std::string::npos);
    CHECK_EQ(parseSettings(serializeSettings(s)).armyName, std::string());
    s.armyName = "SOS団宇宙軍";
    CHECK(serializeSettings(s).find("\narmyName=SOS団宇宙軍\n") != std::string::npos);
    Settings r = parseSettings(serializeSettings(s));
    CHECK_EQ(r.armyName, std::string("SOS団宇宙軍"));
    CHECK_EQ(r.fleetName, s.fleetName);
}

TEST(rev25_army_name_parse_goes_through_clamp) {
    CHECK_EQ(parseSettings("format=5\r\narmyName=  " + rep("b", 20) + "\r\n").armyName, rep("b", 10));
    CHECK_EQ(parseSettings("format=5\narmyName=   \n").armyName, std::string());
}

TEST(rev25_army_name_missing_line_is_empty) {
    CHECK_EQ(parseSettings("format=5\nfleetName=Alpha\n").armyName, std::string());
}

// ---- conditionIds: 味方の旗艦がいるとき ----

TEST(rev25_condition_invalid_selected_is_empty) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK_NONE(conditionIds(b, -1, {}));
    CHECK_NONE(conditionIds(b, 999, {}));
    Battle d = duelLocked(1);
    CHECK_NONE(conditionIds(d, -1, {1, 2}));
    CHECK_NONE(conditionIds(d, 999, {1, 2}));
}

TEST(rev25_condition_lists_other_allied_flagships_without_squads) {
    // 3v3: 味方 id 0..2（player 1..3）、敵 id 3..5。
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.splitSquadron(0, 1));
    CHECK(b.splitSquadron(1, 1));
    CHECK_IDS(conditionIds(b, 0, {}), 1, 2);
    CHECK_IDS(conditionIds(b, 1, {}), 0, 2);  // player 1 の旗艦も操作していなければ出る
    CHECK_IDS(conditionIds(b, 3, {}), 4, 5);
}

TEST(rev25_condition_selected_squad_counts_as_parent) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.splitSquadron(1, 1));  // id 6
    CHECK_IDS(conditionIds(b, 6, {}), 0, 2);
}

TEST(rev25_condition_max_four_and_locks_ignored_when_allies_exist) {
    Battle b(makeConfig(5, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    for (int i = 0; i < 10; ++i) CHECK(b.warpFleet(i, Vec2{300.0 + 10.0 * i, 300.0}));
    CHECK_IDS(conditionIds(b, 2, {5, 6}), 0, 1, 3, 4);
}

// 段階 57: 死んだ味方の旗艦も行に残る。
TEST(rev25_condition_keeps_dead_allies) {
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    Battle k = killed(b, 1);
    CHECK_IDS(conditionIds(k, 0, {}), 1, 2);
}

// ---- conditionIds: 味方の他の旗艦がないとき（ロックした敵） ----

TEST(rev25_condition_duel_without_locks_is_empty) {
    Battle b = duelLocked(1);
    CHECK_NONE(conditionIds(b, 0, {}));
}

TEST(rev25_condition_locks_flagship_first_then_lock_order) {
    Battle b = duelLocked(3);  // 敵旗艦 1、敵分隊 2,3,4
    CHECK_IDS(conditionIds(b, 0, {4, 2, 1}), 1, 4, 2);
    CHECK_IDS(conditionIds(b, 0, {3, 2}), 3, 2);
}

// 段階 57: 味方の他の旗艦が全滅した 3v3 でも、ロックした敵ではなく味方の行が出る。
TEST(rev25_condition_wiped_allies_still_listed_instead_of_locks) {
    // 敵旗艦 3,4,5、敵分隊 6。全部、味方の視界内。
    Battle b(makeConfig(3, StatusAllocation{30, 30, 40}, StatusAllocation{30, 30, 40}));
    CHECK(b.splitSquadron(3, 1));
    CHECK(b.warpFleet(0, Vec2{300.0, b.mapH() - 300.0}));
    for (int i = 3; i <= 6; ++i) CHECK(b.warpFleet(i, nearHome(b, 20.0 * (i - 3))));
    Battle k = killed(killed(b, 1), 2);
    CHECK_IDS(conditionIds(k, 0, {6, 5, 3}), 1, 2);
}

TEST(rev25_condition_locks_deduplicated_and_max_four) {
    Battle b = duelLocked(5);  // 敵分隊 2..6
    CHECK_IDS(conditionIds(b, 0, {2, 2, 1, 1, 2}), 1, 2);
    CHECK_IDS(conditionIds(b, 0, {2, 2, 3, 4, 5, 6, 1}), 1, 2, 3, 4);
}

TEST(rev25_condition_locks_exclude_invalid_own_and_dead) {
    Battle b = duelLocked(2);       // 敵分隊 2,3
    CHECK(b.splitSquadron(0, 1));   // 味方分隊 id 4
    Battle k = killed(b, 2);
    CHECK_IDS(conditionIds(k, 0, {-1, 999, 0, 4, 2, 3}), 3);
    CHECK_IDS(conditionIds(k, 4, {3}), 3);  // 分隊の操作中も親と同じ扱い
}

TEST(rev25_condition_locks_require_team_visibility) {
    Battle b = duelLocked(2);
    CHECK(b.warpFleet(1, farAway(b)));
    CHECK(!b.isPointVisible(0, farAway(b)));
    CHECK_IDS(conditionIds(b, 0, {1, 2, 3}), 2, 3);
    // 味方の分隊の視界に入っていれば出る（操作中の艦隊自身の視界に限らない）
    CHECK(b.splitSquadron(0, 1));  // id 4
    CHECK(b.warpFleet(4, farAway(b, 10.0)));
    CHECK(b.isPointVisible(0, b.fleets()[1].pos));
    CHECK_IDS(conditionIds(b, 0, {2, 1, 3}), 1, 2, 3);
}
