#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace tdos {
namespace win {

// 分隊設定ウィンドウ（モーダル）。「次に発艦する分隊の数」を 1〜limit からプルダウンで選ぶ。
// OK なら true（count に選んだ数）。Esc・閉じるなら false（count は変えない）。count が範囲外なら最初の選択は limit に収める。
bool showSquadWindow(HWND owner, int limit, int& count);

}  // namespace win
}  // namespace tdos
