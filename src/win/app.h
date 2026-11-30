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

#include <string>
#include <vector>

#include "core/sim.h"
#include "core/view.h"

namespace tdos {
namespace win {

constexpr int kPanelWidth = 320;
constexpr int kMenuExit = 101;
constexpr int kMenuSquadron = 102;

// ウィンドウのクライアント領域を分割した矩形。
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

struct App {
    explicit App(const BattleConfig& c) : config(c), battle(c) {}
    BattleConfig config;
    Battle battle;
    Camera cam = {{kMapWidth / 2.0, kMapHeight / 2.0}, kDefaultZoom, 640, 480};
    int selected = -1;
    HFONT font = nullptr;
    HFONT bigFont = nullptr;
};

Layout computeLayout(int clientW, int clientH);
// CONDITION 枠の i 番目の行の矩形（枠に収まらない行は空の矩形）。
RECT conditionRowRect(const Layout& lay, int i);
// 画面の座標 (x, y) が矩形内なら true。
bool inRect(const RECT& r, int x, int y);

// UTF-8 から UTF-16 へ。
std::wstring widen(const std::string& s);

void renderBattle(HDC dc, const App& app, const Layout& lay, int clientW, int clientH);

// 分隊の設定ダイアログ。OK で true（shipsEach と count に入力値）。
bool showSquadronDialog(HWND owner, int& shipsEach, int& count);

// ウィンドウを作ってメッセージループを回す。
int runApp(HINSTANCE inst, int showCmd);

}  // namespace win
}  // namespace tdos
