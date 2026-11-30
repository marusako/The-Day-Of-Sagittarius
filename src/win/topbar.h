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

// フルスクリーン用の重ね表示メニューバー。parent の上に重なる最前面の小さなウィンドウ（高さ約 24px）。
// 項目は menu（メインのメニューバー）の最上位の項目をそのまま使い、選ばれたコマンドは parent へ
// WM_COMMAND で送る。作った直後は無効（出ない）。失敗したら nullptr。
HWND createTopbar(HINSTANCE inst, HWND parent, HMENU menu);

// 有効にすると、カーソルが画面上端（y 0〜2）に来たときに表示し、バーから離れたら隠す。無効にすると隠す。
void setTopbarEnabled(HWND bar, bool enabled);

}  // namespace win
}  // namespace tdos
