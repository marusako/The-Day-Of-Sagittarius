// 段階 137: コマンド層（core/command.h）。操作を Command という値にして applyCommand で実行し、バイト列へ往復できる。
// 受け入れ条件 1〜6（docs/plans/68-online.md）を、公開の形（Command・applyCommand・encodeCommand・decodeCommand）だけで確かめる。
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include "core/command.h"
#include "core/sim.h"
#include "core/view.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

// ---- 戦闘の状態を文字列にして比べる（snapshot の全フィールド。実数は 17 桁で書く）----
std::string dump(const Battle& b) {
    const BattleSnapshot s = b.snapshot();
    std::ostringstream o;
    o.precision(17);
    o << "tick=" << s.tickCount << " winner=" << s.winner << "\n";
    for (const Fleet& f : s.fleets) {
        o << f.id << ',' << f.team << ',' << f.player << ',' << f.index << ',' << f.ships << ',' << f.pos.x << ',' << f.pos.y << ','
          << f.dest.x << ',' << f.dest.y << ',' << f.hasDest << ',' << f.speedLevel << ',' << f.alive << ',' << f.torpidLeft << ','
          << f.relaunchAt << ',' << f.heading << ',' << f.gathering << ',' << f.ordered << ',' << f.beamTarget << ',' << f.beamCarry
          << ',' << f.pace << ',' << f.followTarget << ',' << f.followLastSeen.x << ',' << f.followLastSeen.y << ','
          << f.preGatherSaved << ',' << f.preGatherHasDest << ',' << f.preGatherDest.x << ',' << f.preGatherDest.y << ','
          << f.preGatherFollow << ',' << f.preGatherOrdered << "\n";
    }
    for (const Missile& m : s.missiles)
        o << "m" << m.team << ',' << m.pos.x << ',' << m.pos.y << ',' << m.targetFleetId << ',' << m.alive << ',' << m.heading << ','
          << m.lost << ',' << m.travelled << ',' << m.shooterId << "\n";
    return o.str();
}

Battle clone(const Battle& b) {
    Battle r(BattleConfig{});
    Battle::fromSnapshot(b.snapshot(), r);
    return r;
}

// 初期盤面: 味方旗艦 0・敵旗艦 1、味方分隊 2・3、敵分隊 4。旗艦どうしは互いに見える近さ（距離 100）。
Battle scene() {
    Battle b(fastConfig());
    b.splitSquadron(0, 2);
    b.splitSquadron(1, 1);
    b.warpFleet(0, Vec2{2500.0, 3000.0});
    b.warpFleet(1, Vec2{2500.0, 3100.0});
    return b;
}

Command mk(CommandType t, std::vector<int> ids) {
    Command c;
    c.type = t;
    c.ids = std::move(ids);
    return c;
}

bool sameCmd(const Command& a, const Command& b) {
    return a.type == b.type && a.ids == b.ids && a.dest.x == b.dest.x && a.dest.y == b.dest.y && a.value == b.value && a.locked == b.locked;
}

// ---- バイト列を手で組む（直列化の仕様: u8 type / u16 n + i32×n / f64 x, y / i32 value / u16 m + i32×m。リトルエンディアン）----
void putU8(std::vector<unsigned char>& v, unsigned x) { v.push_back(static_cast<unsigned char>(x)); }
void putU16(std::vector<unsigned char>& v, unsigned x) {
    v.push_back(static_cast<unsigned char>(x & 0xFF));
    v.push_back(static_cast<unsigned char>((x >> 8) & 0xFF));
}
void putI32(std::vector<unsigned char>& v, int x) {
    uint32_t u = static_cast<uint32_t>(x);
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<unsigned char>((u >> (8 * i)) & 0xFF));
}
void putF64(std::vector<unsigned char>& v, double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    for (int i = 0; i < 8; ++i) v.push_back(static_cast<unsigned char>((u >> (8 * i)) & 0xFF));
}
std::vector<unsigned char> raw(unsigned type, int nIds, double x, double y, int value, int nLocked) {
    std::vector<unsigned char> v;
    putU8(v, type);
    putU16(v, static_cast<unsigned>(nIds));
    for (int i = 0; i < nIds; ++i) putI32(v, i);
    putF64(v, x);
    putF64(v, y);
    putI32(v, value);
    putU16(v, static_cast<unsigned>(nLocked));
    for (int i = 0; i < nLocked; ++i) putI32(v, i);
    return v;
}

// decode が拒否したとき、pos と out が変わっていないこと。
bool rejects(const std::vector<unsigned char>& bytes, size_t startPos = 0) {
    Command out = mk(CommandType::Gather, {7, 8});
    out.dest = Vec2{1.5, -2.5};
    out.value = 42;
    out.locked = {9};
    const Command before = out;
    size_t pos = startPos;
    bool ok = decodeCommand(bytes, pos, out);
    return !ok && pos == startPos && sameCmd(out, before);
}

}  // namespace

// ================= 条件 1: 往復 =================
TEST(cmd_roundtrip_each_type) {
    std::vector<Command> list;
    {
        Command c = mk(CommandType::Move, {0, 2, 3});
        c.dest = Vec2{1234.5678, -0.125};
        list.push_back(c);
    }
    {
        Command c = mk(CommandType::Speed, {0});
        c.value = 2147483647;  // 大きな value
        list.push_back(c);
    }
    {
        Command c = mk(CommandType::Torpid, {2, 3});
        c.locked = {1, -5, 77};  // 負の id も運ぶ
        list.push_back(c);
    }
    {
        Command c = mk(CommandType::Laser, {-1, 0});
        c.locked = {1};
        c.value = -7;
        list.push_back(c);
    }
    list.push_back(mk(CommandType::StopCannon, {0, 2}));
    list.push_back(mk(CommandType::Gather, {0}));
    list.push_back(mk(CommandType::CancelGather, {2, 3}));
    {
        Command c = mk(CommandType::Split, {0});
        c.value = 5;
        list.push_back(c);
    }
    list.push_back(mk(CommandType::Move, {}));  // 空の ids も往復できる
    for (const Command& c : list) {
        std::vector<unsigned char> bytes = encodeCommand(c);
        Command out;
        size_t pos = 0;
        CHECK(decodeCommand(bytes, pos, out));
        CHECK_EQ(pos, bytes.size());
        CHECK(sameCmd(c, out));
    }
}

TEST(cmd_roundtrip_keeps_fractional_dest_bits_exactly) {
    Command c = mk(CommandType::Move, {0});
    c.dest = Vec2{0.1, 1.0 / 3.0};
    Command out;
    size_t pos = 0;
    CHECK(decodeCommand(encodeCommand(c), pos, out));
    CHECK(out.dest.x == 0.1);
    CHECK(out.dest.y == 1.0 / 3.0);
}

TEST(cmd_two_in_a_row_decode_in_order) {
    Command a = mk(CommandType::Move, {0, 2});
    a.dest = Vec2{10.25, 20.5};
    Command b = mk(CommandType::Speed, {0});
    b.value = 3;
    std::vector<unsigned char> bytes = encodeCommand(a);
    std::vector<unsigned char> second = encodeCommand(b);
    const size_t firstLen = bytes.size();
    bytes.insert(bytes.end(), second.begin(), second.end());
    size_t pos = 0;
    Command x, y;
    CHECK(decodeCommand(bytes, pos, x));
    CHECK_EQ(pos, firstLen);
    CHECK(sameCmd(a, x));
    CHECK(decodeCommand(bytes, pos, y));
    CHECK_EQ(pos, bytes.size());
    CHECK(sameCmd(b, y));
}

TEST(cmd_encoding_is_little_endian_as_specified) {
    Command c = mk(CommandType::Speed, {0x01020304});
    c.value = 0x0A0B0C0D;
    std::vector<unsigned char> bytes = encodeCommand(c);
    std::vector<unsigned char> want;
    putU8(want, static_cast<unsigned>(CommandType::Speed));
    putU16(want, 1);
    putI32(want, 0x01020304);
    putF64(want, 0.0);
    putF64(want, 0.0);
    putI32(want, 0x0A0B0C0D);
    putU16(want, 0);
    CHECK((bytes == want));
}

TEST(cmd_decode_accepts_exactly_the_max_count) {
    Command out;
    size_t pos = 0;
    CHECK(decodeCommand(raw(1, static_cast<int>(kMaxCommandIds), 1.0, 2.0, 0, static_cast<int>(kMaxCommandIds)), pos, out));
    CHECK_EQ(out.ids.size(), kMaxCommandIds);
    CHECK_EQ(out.locked.size(), kMaxCommandIds);
}

// ================= 条件 2: 拒否 =================
TEST(cmd_decode_rejects_every_truncation) {
    Command c = mk(CommandType::Torpid, {2, 3});
    c.locked = {1, 4};
    c.dest = Vec2{3.0, 4.0};
    c.value = 9;
    const std::vector<unsigned char> full = encodeCommand(c);
    for (size_t len = 0; len < full.size(); ++len) {
        std::vector<unsigned char> cut(full.begin(), full.begin() + static_cast<long>(len));
        CHECK(rejects(cut));
    }
}

TEST(cmd_decode_rejects_truncation_after_a_valid_first_command) {
    // pos が 0 でないときも、失敗すれば pos はそのまま。
    std::vector<unsigned char> bytes = encodeCommand(mk(CommandType::Gather, {0}));
    const size_t start = bytes.size();
    std::vector<unsigned char> second = encodeCommand(mk(CommandType::Move, {0, 1}));
    second.pop_back();
    bytes.insert(bytes.end(), second.begin(), second.end());
    CHECK(rejects(bytes, start));
}

TEST(cmd_decode_rejects_unknown_type) {
    CHECK(rejects(raw(0, 1, 0.0, 0.0, 0, 0)));
    CHECK(rejects(raw(10, 1, 0.0, 0.0, 0, 0)));
    CHECK(rejects(raw(255, 1, 0.0, 0.0, 0, 0)));
    // 対照: 1〜9（9 は ToggleGather）は受け付ける
    for (unsigned t = 1; t <= 9; ++t) {
        Command out;
        size_t pos = 0;
        CHECK(decodeCommand(raw(t, 1, 0.0, 0.0, 0, 0), pos, out));
    }
}

TEST(cmd_toggleGather_roundtrips_and_is_type_9) {
    CHECK_EQ(static_cast<int>(CommandType::ToggleGather), 9);
    Command c = mk(CommandType::ToggleGather, {0, 2});
    std::vector<unsigned char> bytes = encodeCommand(c);
    CHECK_EQ(static_cast<int>(bytes[0]), 9);
    Command out;
    size_t pos = 0;
    CHECK(decodeCommand(bytes, pos, out));
    CHECK_EQ(pos, bytes.size());
    CHECK(sameCmd(c, out));
}

TEST(cmd_decode_rejects_counts_over_the_limit) {
    const int over = static_cast<int>(kMaxCommandIds) + 1;
    CHECK(rejects(raw(1, over, 0.0, 0.0, 0, 0)));
    CHECK(rejects(raw(1, 0, 0.0, 0.0, 0, over)));
    CHECK(rejects(raw(1, 65535, 0.0, 0.0, 0, 0)));  // 巨大な数でも、足りない分を読みに行かず拒否する
    CHECK(rejects(raw(1, 0, 0.0, 0.0, 0, 65535)));
}

TEST(cmd_decode_rejects_non_finite_dest) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(rejects(raw(1, 1, nan, 0.0, 0, 0)));
    CHECK(rejects(raw(1, 1, 0.0, nan, 0, 0)));
    CHECK(rejects(raw(1, 1, inf, 0.0, 0, 0)));
    CHECK(rejects(raw(1, 1, 0.0, -inf, 0, 0)));
}

TEST(cmd_decode_on_empty_input_is_rejected) {
    CHECK(rejects(std::vector<unsigned char>{}));
    // pos が末尾にあるときも拒否
    std::vector<unsigned char> bytes = encodeCommand(mk(CommandType::Gather, {0}));
    CHECK(rejects(bytes, bytes.size()));
}

// ================= 条件 3: 直接呼びと同じ状態 =================
TEST(cmd_move_equals_orderMoveFor) {
    Battle a = scene(), d = scene();
    Command c = mk(CommandType::Move, {0, 2, 3});
    c.dest = Vec2{2000.0, 4000.0};
    CHECK(applyCommand(a, 0, c));
    orderMoveFor(d, {0, 2, 3}, c.dest);
    CHECK(F(a, 0).hasDest);  // 何かが起きている（比較が空振りでない）
    CHECK_EQ(dump(a), dump(d));
    runSeconds(a, 3);
    runSeconds(d, 3);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_speed_equals_setSpeedFor) {
    Battle a = scene(), d = scene();
    Command c = mk(CommandType::Speed, {0, 2});
    c.value = 3;
    CHECK(applyCommand(a, 0, c));
    setSpeedFor(d, {0, 2}, 3);
    CHECK_EQ(F(a, 0).speedLevel, 3);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_laser_equals_autoFireFor) {
    Battle a = scene(), d = scene();
    Command c = mk(CommandType::Laser, {0});
    c.locked = {1};
    CHECK(applyCommand(a, 0, c));
    autoFireFor(d, {0}, {}, {1});
    CHECK_EQ(F(d, 0).beamTarget, 1);  // 比較の前提: 直接呼びでレーザーがつながる
    CHECK_EQ(dump(a), dump(d));
    runSeconds(a, 2);
    runSeconds(d, 2);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_torpid_equals_autoFireFor) {
    Battle a = scene(), d = scene();
    // ミサイルの標的は敵分隊。旗艦 0 のそばに敵分隊 4 を置き、敵旗艦は遠ざけて迎撃の円の外にする。
    for (Battle* b : {&a, &d}) {
        b->warpFleet(1, Vec2{2500.0, 4200.0});
        b->warpFleet(4, Vec2{2500.0, 3150.0});
    }
    CHECK(d.isVisible(0, 4));
    Command c = mk(CommandType::Torpid, {0});
    c.locked = {4};
    CHECK(applyCommand(a, 0, c));
    autoFireFor(d, {}, {0}, {4});
    CHECK(aliveMissiles(d) > 0);  // 比較の前提: 直接呼びでミサイルが出る
    CHECK_EQ(dump(a), dump(d));
    runSeconds(a, 2);
    runSeconds(d, 2);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_gather_equals_orderGatherFor) {
    Battle a = scene(), d = scene();
    for (Battle* b : {&a, &d}) {
        b->warpFleet(2, Vec2{2500.0, 2800.0});
        b->warpFleet(3, Vec2{2500.0, 2700.0});
    }
    CHECK(applyCommand(a, 0, mk(CommandType::Gather, {0})));
    orderGatherFor(d, {0});
    CHECK(F(d, 2).gathering);
    CHECK_EQ(dump(a), dump(d));
    runSeconds(a, 2);
    runSeconds(d, 2);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_gather_of_a_squad_only_gathers_that_squad) {
    Battle a = scene(), d = scene();
    for (Battle* b : {&a, &d}) {
        b->warpFleet(2, Vec2{2500.0, 2800.0});
        b->warpFleet(3, Vec2{2500.0, 2700.0});
    }
    CHECK(applyCommand(a, 0, mk(CommandType::Gather, {3})));
    orderGatherFor(d, {3});
    CHECK(F(a, 3).gathering);
    CHECK(!F(a, 2).gathering);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_toggleGather_gathers_then_returns_like_toggleGatherFor) {
    Battle a = scene(), d = scene();
    for (Battle* b : {&a, &d}) {
        b->warpFleet(2, Vec2{2500.0, 2800.0});
        b->warpFleet(3, Vec2{2500.0, 2700.0});
    }
    // 1 回目: 集合する
    CHECK(applyCommand(a, 0, mk(CommandType::ToggleGather, {0})));
    CHECK(toggleGatherFor(d, {0}));
    CHECK(F(a, 2).gathering);
    CHECK(F(a, 3).gathering);
    CHECK_EQ(dump(a), dump(d));
    runSeconds(a, 1);
    runSeconds(d, 1);
    CHECK_EQ(dump(a), dump(d));
    // 2 回目: 全員集合中なので戻す（対象は残っているので applyCommand は true）
    CHECK(applyCommand(a, 0, mk(CommandType::ToggleGather, {0})));
    CHECK(!toggleGatherFor(d, {0}));
    CHECK(!F(a, 2).gathering);
    CHECK(!F(a, 3).gathering);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_toggleGather_with_only_some_gathering_gathers_everyone) {
    Battle a = scene(), d = scene();
    for (Battle* b : {&a, &d}) {
        b->warpFleet(2, Vec2{2500.0, 2800.0});
        b->warpFleet(3, Vec2{2500.0, 2700.0});
        orderGatherFor(*b, {2});
        runSeconds(*b, 1);
    }
    CHECK(F(a, 2).gathering);
    CHECK(!F(a, 3).gathering);
    CHECK(applyCommand(a, 0, mk(CommandType::ToggleGather, {2, 3})));
    CHECK(toggleGatherFor(d, {2, 3}));
    CHECK(F(a, 3).gathering);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_toggleGather_ignores_enemy_ids) {
    Battle a = scene(), d = scene();
    CHECK(applyCommand(a, 0, mk(CommandType::ToggleGather, {1, 0, 4})));
    toggleGatherFor(d, {0});
    CHECK_EQ(dump(a), dump(d));
    CHECK(!F(a, 4).gathering);
    // 相手の id だけなら何もしない
    Battle e = scene();
    const std::string before = dump(e);
    CHECK(!applyCommand(e, 0, mk(CommandType::ToggleGather, {1, 4})));
    CHECK_EQ(dump(e), before);
    CHECK(!applyCommand(e, 0, mk(CommandType::ToggleGather, {})));
    CHECK_EQ(dump(e), before);
}

TEST(cmd_split_equals_splitSquadron) {
    Battle a = scene(), d = scene();
    Command c = mk(CommandType::Split, {0});
    c.value = 3;
    const bool want = d.splitSquadron(0, 3);
    CHECK(want);
    CHECK_EQ(applyCommand(a, 0, c), want);
    CHECK_EQ(a.fleets().size(), d.fleets().size());
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_split_uses_only_the_first_id) {
    Battle a = scene(), d = scene();
    Command c = mk(CommandType::Split, {0, 2});  // 2 は分隊。ids[0] だけが使われる
    c.value = 2;
    CHECK(applyCommand(a, 0, c));
    CHECK(d.splitSquadron(0, 2));
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_stopCannon_clears_beamTarget) {
    Battle a = scene();
    Command lc = mk(CommandType::Laser, {0});
    lc.locked = {1};
    CHECK(applyCommand(a, 0, lc));
    CHECK_EQ(F(a, 0).beamTarget, 1);
    CHECK(applyCommand(a, 0, mk(CommandType::StopCannon, {0})));
    CHECK_EQ(F(a, 0).beamTarget, -1);
    // 各 id へ stopCannon を呼んだ戦闘と同じ
    Battle d = scene();
    autoFireFor(d, {0}, {}, {1});
    d.stopCannon(0);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_cancelGather_returns_gathering_squads) {
    Battle a = scene(), d = scene();
    for (Battle* b : {&a, &d}) {
        b->warpFleet(2, Vec2{2500.0, 2800.0});
        b->warpFleet(3, Vec2{2500.0, 2700.0});
        orderGatherFor(*b, {0});
        runSeconds(*b, 1);
        CHECK(F(*b, 2).gathering);
    }
    CHECK(applyCommand(a, 0, mk(CommandType::CancelGather, {2, 3})));
    CHECK(d.cancelGather(2));
    CHECK(d.cancelGather(3));
    CHECK(!F(a, 2).gathering);
    CHECK(!F(a, 3).gathering);
    CHECK_EQ(dump(a), dump(d));
}

TEST(cmd_team1_commands_work_on_team1_fleets) {
    Battle a = scene(), d = scene();
    Command c = mk(CommandType::Move, {1, 4});
    c.dest = Vec2{2000.0, 2000.0};
    CHECK(applyCommand(a, 1, c));
    orderMoveFor(d, {1, 4}, c.dest);
    CHECK_EQ(dump(a), dump(d));
}

// ================= 条件 4: 自分の艦隊以外は捨てる =================
namespace {
std::vector<Command> allKinds() {
    std::vector<Command> v;
    Command mv = mk(CommandType::Move, {1, 4});
    mv.dest = Vec2{2000.0, 4000.0};
    v.push_back(mv);
    Command sp = mk(CommandType::Speed, {1, 4});
    sp.value = 3;
    v.push_back(sp);
    Command tp = mk(CommandType::Torpid, {1, 4});
    tp.locked = {0};
    v.push_back(tp);
    Command ls = mk(CommandType::Laser, {1, 4});
    ls.locked = {0};
    v.push_back(ls);
    v.push_back(mk(CommandType::StopCannon, {1, 4}));
    v.push_back(mk(CommandType::Gather, {1, 4}));
    v.push_back(mk(CommandType::CancelGather, {1, 4}));
    return v;
}
}  // namespace

TEST(cmd_only_enemy_ids_is_false_and_changes_nothing) {
    for (const Command& c : allKinds()) {
        Battle a = scene();
        const std::string before = dump(a);
        CHECK(!applyCommand(a, 0, c));
        CHECK_EQ(dump(a), before);
    }
}

TEST(cmd_out_of_range_ids_is_false_and_changes_nothing) {
    for (CommandType t : {CommandType::Move, CommandType::Speed, CommandType::Torpid, CommandType::Laser, CommandType::StopCannon,
                          CommandType::Gather, CommandType::CancelGather}) {
        Battle a = scene();
        const std::string before = dump(a);
        Command c = mk(t, {-1, 99, 1000000, -2147483647 - 1});
        c.dest = Vec2{2000.0, 4000.0};
        c.value = 3;
        c.locked = {1};
        CHECK(!applyCommand(a, 0, c));
        CHECK_EQ(dump(a), before);
    }
}

TEST(cmd_dead_ids_are_dropped) {
    Battle a = scene();
    BattleSnapshot s = a.snapshot();
    s.fleets[3].alive = false;
    s.fleets[3].ships = 0;
    Battle dead(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, dead));
    const std::string before = dump(dead);
    Command c = mk(CommandType::Move, {3});
    c.dest = Vec2{2000.0, 4000.0};
    CHECK(!applyCommand(dead, 0, c));
    CHECK_EQ(dump(dead), before);
    // 生きている 2 と混ぜれば、2 の分だけ実行される
    Battle d = clone(dead);
    c.ids = {3, 2};
    CHECK(applyCommand(dead, 0, c));
    orderMoveFor(d, {2}, c.dest);
    CHECK_EQ(dump(dead), dump(d));
}

TEST(cmd_empty_ids_is_false_and_changes_nothing) {
    Battle a = scene();
    const std::string before = dump(a);
    Command c = mk(CommandType::Speed, {});
    c.value = 3;
    CHECK(!applyCommand(a, 0, c));
    CHECK_EQ(dump(a), before);
}

TEST(cmd_mixed_ids_run_only_the_own_ones) {
    {
        Battle a = scene(), d = scene();
        Command c = mk(CommandType::Move, {0, 1, 4, 2});
        c.dest = Vec2{2000.0, 4000.0};
        CHECK(applyCommand(a, 0, c));
        orderMoveFor(d, {0, 2}, c.dest);
        CHECK(!F(a, 1).hasDest);
        CHECK(!F(a, 4).hasDest);
        CHECK_EQ(dump(a), dump(d));
    }
    {
        Battle a = scene(), d = scene();
        Command c = mk(CommandType::Speed, {1, 0});
        c.value = 4;
        CHECK(applyCommand(a, 0, c));
        setSpeedFor(d, {0}, 4);
        CHECK_EQ(dump(a), dump(d));
    }
    {
        Battle a = scene(), d = scene();
        Command c = mk(CommandType::Laser, {1, 0, 99});
        c.locked = {1};
        CHECK(applyCommand(a, 0, c));
        autoFireFor(d, {0}, {}, {1});
        CHECK_EQ(dump(a), dump(d));
    }
}

// ================= 条件 5: Split の拒否 =================
TEST(cmd_split_with_empty_ids_is_false) {
    Battle a = scene();
    const std::string before = dump(a);
    Command c = mk(CommandType::Split, {});
    c.value = 1;
    CHECK(!applyCommand(a, 0, c));
    CHECK_EQ(dump(a), before);
}

TEST(cmd_split_parent_must_be_own_flagship) {
    for (int parent : {2, 3, 1, 4}) {  // 自分の分隊・相手の旗艦・相手の分隊
        Battle a = scene();
        const std::string before = dump(a);
        Command c = mk(CommandType::Split, {parent});
        c.value = 1;
        CHECK(!applyCommand(a, 0, c));
        CHECK_EQ(dump(a), before);
    }
}

TEST(cmd_split_when_no_slot_is_left_is_false) {
    Battle a(fastConfig());
    CHECK(a.splitSquadron(0, kMaxFleets - 1));  // 旗艦と合わせて枠がちょうど埋まる
    CHECK_EQ(a.fleets().size(), static_cast<size_t>(kMaxFleets + 1));  // 敵旗艦も含む
    Battle d = clone(a);
    const bool direct = d.splitSquadron(0, 1);
    CHECK(!direct);  // 前提: 直接呼びでも出せない
    const std::string before = dump(a);
    Command c = mk(CommandType::Split, {0});
    c.value = 1;
    CHECK(!applyCommand(a, 0, c));
    CHECK_EQ(dump(a), before);
}

TEST(cmd_split_with_more_than_free_slots_is_false) {
    Battle a(fastConfig());
    CHECK(a.splitSquadron(0, kMaxFleets - 2));  // 空きは 1
    Battle d = clone(a);
    CHECK(!d.splitSquadron(0, 2));
    const std::string before = dump(a);
    Command c = mk(CommandType::Split, {0});
    c.value = 2;
    CHECK(!applyCommand(a, 0, c));
    CHECK_EQ(dump(a), before);
}

// ================= 条件 6: 決定性 =================
TEST(cmd_same_input_gives_same_result_twice) {
    auto run = [] {
        Battle b = scene();
        Command mv = mk(CommandType::Move, {0, 2});
        mv.dest = Vec2{2300.5, 3500.25};
        applyCommand(b, 0, mv);
        Command sp = mk(CommandType::Speed, {0});
        sp.value = 4;
        applyCommand(b, 0, sp);
        Command ls = mk(CommandType::Laser, {0});
        ls.locked = {1};
        applyCommand(b, 0, ls);
        Command tp = mk(CommandType::Torpid, {2});
        tp.locked = {4};
        applyCommand(b, 0, tp);
        Command sl = mk(CommandType::Split, {0});
        sl.value = 2;
        applyCommand(b, 0, sl);
        applyCommand(b, 0, mk(CommandType::Gather, {0}));
        applyCommand(b, 0, mk(CommandType::CancelGather, {2}));
        applyCommand(b, 0, mk(CommandType::StopCannon, {0}));
        applyCommand(b, 1, mk(CommandType::Gather, {1}));
        runSeconds(b, 5);
        return dump(b);
    };
    CHECK_EQ(run(), run());
}
