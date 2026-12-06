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
    RECT speedButton[5];  // 艦隊の速度 0〜4（kMaxSpeed + 1 個）
    RECT wayLabel;       // 十字パッドの上の小見出し「WAY」の矩形
    RECT wayButton[4];   // 0 上 1 下 2 左 3 右
    RECT minimap;
};

// COMMAND の部品の寸法。中身の幅を測る側（app.cpp）と描く側（render.cpp）で共有する。
constexpr int kHeaderHeight = 24;    // 見出しの高さ
constexpr int kHeaderTextLeft = 32;  // 見出しの左の絵の幅（文字はこの右）
constexpr int kButtonInset = 11;     // ボタンの左右の空き
constexpr int kButtonCut = 14;       // ボタンの右上の切り落とし（45°。高さの 2/3 で、下の 1/3 は縦の辺）
constexpr int kTitleBarExtra = 31;   // 題字が入るために中身の幅に足す分（題字の帯の余白と右の飾り − 中身の左右の余白）
constexpr int kDefaultCommandInnerW = 96;  // 文字の幅を測る前の仮の中身の幅
constexpr int kDefaultStatusH = 156;  // STATUS の枠の高さの既定（文字の大きさを測れないとき）

// 画面の幅・高さ（vpW, vpH）から戦闘画面の矩形を計算する。右列の幅は幅の 34%。
// statusH は STATUS の枠の高さ（文字の大きさから決まる）。
// commandInnerW は COMMAND の中身の幅。残りが LOCATION で、ミニマップはその幅に合わせる。
Layout computeLayout(int vpW, int vpH, int commandInnerW = kDefaultCommandInnerW, int statusH = kDefaultStatusH);
// CONDITION 枠の i 番目（0..3）の行の矩形。枠の高さを 4 行で分ける。範囲外は空の矩形。
RECT conditionRowRect(const Layout& lay, int i);

}  // namespace win
}  // namespace tdos
