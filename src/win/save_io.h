#pragma once
#include <string>

namespace tdos {
namespace win {

// 実行ファイルと同じフォルダの tdos_save.dat（1 枠）。
bool saveFileExists();
// 読めたら true（text に中身）。
bool readSaveFile(std::string& text);
// 一時ファイルに書いてから置き換える。成功で true。
bool writeSaveFile(const std::string& text);

}  // namespace win
}  // namespace tdos
