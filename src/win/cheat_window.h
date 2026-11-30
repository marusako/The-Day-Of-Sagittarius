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

#include "core/cheat.h"

namespace tdos {
namespace win {

// コマンド入力ウィンドウ（モーダル）。Enter で実行、Esc で閉じる。
// 有効なコマンドが入力されたら true（out にそのコマンド）。閉じられたら false。
// 不明なコマンドはウィンドウ内に「不明なコマンド」と出して入力を続けさせる。
bool showCheatWindow(HWND owner, CheatCommand& out);

}  // namespace win
}  // namespace tdos
