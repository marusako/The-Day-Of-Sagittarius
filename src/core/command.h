#pragma once
// 段階 137: コマンド層。操作を Command という値にして applyCommand で実行し、バイト列へ往復できる。
#include <cstddef>
#include <vector>

#include "core/sim.h"

namespace tdos {

enum class CommandType : unsigned char { Move = 1, Speed, Torpid, Laser, StopCannon, Gather, CancelGather, Split, ToggleGather };

struct Command {
    CommandType type = CommandType::Move;
    std::vector<int> ids;  // 対象の艦隊 id（Split は ids[0] が親）
    Vec2 dest{0.0, 0.0};   // Move の移動先
    int value = 0;         // Speed の段階 / Split の分隊数
    std::vector<int> locked;  // Torpid / Laser のロック済み id
};

constexpr size_t kMaxCommandIds = 40;  // ids・locked それぞれの上限

// team の操作として実行する。team の生きている艦隊以外の id は捨てる。残りが空なら何もせず false。
bool applyCommand(Battle& b, int team, const Command& c);

// 直列化（リトルエンディアン）: u8 type / u16 n + i32 x n / f64 dest.x, dest.y / i32 value / u16 m + i32 x m。
std::vector<unsigned char> encodeCommand(const Command& c);
// bytes の pos から 1 つ復元して pos を進める。不正なら false で out と pos は変えない。
bool decodeCommand(const std::vector<unsigned char>& bytes, size_t& pos, Command& out);

}  // namespace tdos
