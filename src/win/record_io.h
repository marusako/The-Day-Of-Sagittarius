// 戦績（計画 71）の保存先。実行ファイルと同じフォルダの tdos_record.txt（UTF-8）。
#pragma once
#include <string>

namespace tdos {
namespace win {

// 読めたら true（text に中身）。ファイルが無い・読めないときは false。
bool readRecordFile(std::string& text);
// 一時ファイルに書いてから置き換える。成功で true。
bool writeRecordFile(const std::string& text);

}  // namespace win
}  // namespace tdos
