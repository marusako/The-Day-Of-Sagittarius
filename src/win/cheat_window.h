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
// 入力欄だけの小さなウィンドウ。不明なコマンドは入力を全選択して警告音を鳴らし、入力を続けさせる。
bool showCheatWindow(HWND owner, CheatCommand& out);

}  // namespace win
}  // namespace tdos
