// リプレイ（計画 74・段階 154）の保存先。実行ファイルと同じ場所の replays フォルダー。
#pragma once
#include <string>
#include <vector>

namespace tdos {
namespace win {

// replays フォルダーを（なければ作って）、baseName（ASCII。拡張子なし）.tdosr へ text を書く。同じ名前があれば _2、_3… にする。
// 一時ファイルに書いてから置き換える。成功で true（name に保存したファイル名。フォルダーなし）。失敗は false（error に理由）。
bool writeReplayFile(const std::string& baseName, const std::string& text, std::wstring& name, std::wstring& error);

// replays フォルダーの .tdosr のファイル名（フォルダーなし）。新しい順（名前の降順）で最大 100 件。フォルダーがなければ空。
std::vector<std::wstring> listReplayFiles();
// replays\name を読む。成功で true。
bool readReplayFile(const std::wstring& name, std::string& text);

}  // namespace win
}  // namespace tdos
