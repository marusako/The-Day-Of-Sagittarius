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

// 標準ウィンドウのスタイル（サイズ変更枠・最大化ボタンなし）。
constexpr DWORD kWindowedStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;

// ウィンドウを標準ウィンドウの見た目にして、クライアント領域を 800x600 にし、メインのディスプレイの中央に置く。
// メニューバーが付いているかどうか（GetMenu）を見て枠の大きさを決める。
void placeWindowed(HWND hwnd);

// メインのディスプレイの解像度を 800x600 に切り替え、ウィンドウを枠なし・(0,0)・最前面にする。失敗したら false
// （そのときは解像度もウィンドウも変えない）。
bool enterFullscreen(HWND hwnd);

// 解像度を元に戻し、ウィンドウを標準ウィンドウに戻す。hwnd が無効でも解像度は戻す。
void leaveFullscreen(HWND hwnd);

}  // namespace win
}  // namespace tdos
