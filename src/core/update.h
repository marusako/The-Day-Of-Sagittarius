#pragma once
#include <string>

namespace tdos {

// 新しい版があるか。remote が 40 桁の 16 進数でない・local が空か "dev"（開発ビルド）なら false。
// それ以外は、大小文字を無視して local と remote が異なるとき true。前後の空白は無視する。
bool shouldUpdate(const std::string& localBuildId, const std::string& remoteBuildId);

// sha256sum 形式 "<64 桁の hex>  win.zip" の最初の語を小文字にして返す。不正なら空文字。
std::string parseSha256File(const std::string& text);

}  // namespace tdos
