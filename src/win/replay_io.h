// リプレイ（計画 74・段階 154）の保存先。実行ファイルと同じ場所の replays フォルダー。
#pragma once
#include <string>

namespace tdos {
namespace win {

// replays フォルダーを（なければ作って）、baseName（ASCII。拡張子なし）.tdosr へ text を書く。同じ名前があれば _2、_3… にする。
// 一時ファイルに書いてから置き換える。成功で true（name に保存したファイル名。フォルダーなし）。失敗は false（error に理由）。
bool writeReplayFile(const std::string& baseName, const std::string& text, std::wstring& name, std::wstring& error);

}  // namespace win
}  // namespace tdos
