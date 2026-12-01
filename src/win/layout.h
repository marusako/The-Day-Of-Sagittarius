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
    RECT mapFrame;       // MAP の枠（外側）
    RECT map;            // 枠の内側（描画・当たり判定・カメラの領域）
    RECT status;
    RECT condition;
    RECT command;
    RECT location;
    RECT attackHeader;   // COMMAND の見出し ATTACK / SCOUT / MOVE
    RECT scoutHeader;
    RECT moveHeader;
    RECT laserButton;
    RECT torpidButton;
    RECT deployButton;
    RECT changeButton;
    int speedLabelY;     // 「SPEED」の文字の上端（クライアント座標）
    int speedLabelX;     // 同じく左端
    RECT speedButton[5];
    RECT wayLabel;       // 十字パッド左上の空きに出す「WAY」の文字の矩形
    RECT wayButton[4];   // 0 上 1 下 2 左 3 右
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

// 画面の幅・高さ（vpW, vpH）から戦闘画面の矩形を計算する。右列の幅は幅の 34%。
Layout computeLayout(int vpW, int vpH);
// CONDITION 枠の i 番目の行の矩形（枠に収まらない行は空の矩形）。total は表示する艦隊の数。
// 1 列に収まるとき（total が 1 列の行数以下）は全幅の 1 列、超えるときは 2 列。
// 収まらないときは行の高さを詰め（最小 12）、それでも収まらなければ 2 列の最後の行を「…ほか N」用に空ける。
RECT conditionRowRect(const Layout& lay, int i, int total);
// 艦隊として表示する行数（total が収まるなら total。収まらなければ「…ほか N」の行を除いた数）。
// i がこの値と同じ行の矩形が「…ほか N」の位置。
int conditionShownCount(const Layout& lay, int total);

}  // namespace win
}  // namespace tdos
