#pragma once
#include <string>

namespace tdos {

// 文字を 1 つずつ受け、末尾が "yuki" + Enter（大小文字不問。Enter は '\r' か '\n'）になったら true を返してバッファを空にする。
class CheatKeyBuffer {
public:
    bool push(char c);
    void clear() { history_.clear(); }

private:
    std::string history_;
};

enum class CheatCommand { Unknown, Scan, Warp };

// 前後の半角スペース・タブ・\r・\n を除き、大小文字を無視して判定する。
CheatCommand parseCheatCommand(const std::string& text);

}  // namespace tdos
