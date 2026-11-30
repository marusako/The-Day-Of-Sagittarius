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

#include "core/view.h"

namespace tdos {
namespace win {

// 戦闘画面の矩形。座標はクライアント座標（ゲーム画面は常にクライアント全体 800x600）。
struct Layout {
    RECT map;
    RECT status;
    RECT condition;
    RECT command;
    RECT location;
    RECT speedButton[5];
    RECT torpidButton;
    RECT minimap;
};

// 出撃準備画面の 2 つの枠。固定の大きさでゲーム画面の中央に置く。
constexpr int kSetupW = 480;
constexpr int kSetupH = 430;
struct SetupFrames {
    RECT prep;    // 「出撃準備」の枠
    RECT status;  // 「ステータス」の枠
};
SetupFrames setupFrames(int vpW, int vpH);

// 画面の幅・高さ（vpW, vpH）から戦闘画面の矩形を計算する。右列の幅は幅の約 27%。
Layout computeLayout(int vpW, int vpH);
// CONDITION 枠の i 番目の行の矩形（枠に収まらない行は空の矩形）。
RECT conditionRowRect(const Layout& lay, int i);

}  // namespace win
}  // namespace tdos
