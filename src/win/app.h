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

#include <commctrl.h>

#include <memory>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/settings.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "layout.h"

namespace tdos {
namespace win {

// 人間が操作するのは味方（team 0）の player 1 だけ。
constexpr int kHumanTeam = 0;
constexpr int kHumanPlayer = 1;

constexpr int kMenuTitle = 103;
constexpr int kMenuExit = 101;
constexpr int kMenuKeys = 104;  // 設定: キー配置 / 音量 / その他 / クレジット（設定ダイアログのタブ 0..3）
constexpr int kMenuVolume = 105;
constexpr int kMenuOther = 106;
constexpr int kMenuCredits = 107;
constexpr int kMenuDisplay = 108;
constexpr int kMenuSave = 109;
constexpr int kMenuLoad = 110;
constexpr int kMenuAbout = 111;

// タイトル・出撃準備の部品の ID。
constexpr int kIdOffline = 301;
constexpr int kIdOnline = 302;
constexpr int kIdExit = 304;
constexpr int kIdPlayers0 = 311;  // 311..313 が 1v1 / 3v3 / 5v5
constexpr int kIdCheatOn = 314;
constexpr int kIdCheatOff = 320;
constexpr int kIdAllyAi = 315;
constexpr int kIdEnemyAi = 316;
constexpr int kIdStart = 324;

// ウィンドウのサイズのプリセット（クライアント領域）。
constexpr int kDisplayPresetCount = 4;
constexpr int kDisplayPresets[kDisplayPresetCount][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}};

enum class Screen { Title, Setup, Battle };

struct App {
    explicit App(const BattleConfig& c) : config(c), battle(c) {}
    BattleConfig config;
    Battle battle;
    Camera cam = {{kMapWidth / 2.0, kMapHeight / 2.0}, kDefaultZoom, 640, 480};
    std::unique_ptr<AiRunner> ai;  // 出撃中だけ持つ
    int selected = -1;
    int lastSquadronId = -1;     // 最後に選んだ分艦隊（SwitchMain で戻る先）
    int squadronShips = 700;     // 分隊設定で決めた 1 分隊の隻数
    int squadronCount = 1;       // 同じく分隊の数
    bool lockMain = false;       // 視点を旗艦に固定
    std::wstring notice;         // 画面に出す短い通知
    int noticeTicks = 0;         // 通知の残り tick
    HFONT font = nullptr;
    HFONT midFont = nullptr;
    HFONT bigFont = nullptr;

    Screen screen = Screen::Title;
    Settings settings = defaultSettings();
    SetupConfig setup;
    // タイトル・出撃準備の子ウィンドウ（画面を切り替えるときにまとめて壊す）。
    std::vector<HWND> controls;
    HWND trackbar[3] = {nullptr, nullptr, nullptr};
    HWND valueLabel[3] = {nullptr, nullptr, nullptr};
    HWND totalLabel = nullptr;
};

// 画面の座標 (x, y) が矩形内なら true。
bool inRect(const RECT& r, int x, int y);

// UTF-8 から UTF-16 へ。
std::wstring widen(const std::string& s);
// UTF-16 から UTF-8 へ。
std::string narrow(const std::wstring& s);

// --- screens.cpp: タイトル・出撃準備 ---
void destroyScreenControls(App& app);
void createTitleControls(HWND hwnd, App& app);
void createSetupControls(HWND hwnd, App& app);
void drawTitle(HDC dc, const App& app, int clientW, int clientH);
// 出撃準備の 2 つの枠と見出しを描く（vpW, vpH は Viewport の大きさ。dc の原点は Viewport の左上）。
void drawSetupFrames(HDC dc, const App& app, int vpW, int vpH);
// 出撃準備の部品（ラジオ・チェック・コンボ）の通知。src は通知元の部品。
void handleSetupCommand(App& app, int id, int code, HWND src);
// トラックバーの操作。src は通知元のトラックバー。
void handleSetupScroll(App& app, HWND src);

// --- settings_dialog.cpp ---
// 設定ダイアログ。OK / 適用のたびに settings へ書き込んでファイルへ保存する。OK で true。
// initialTab は最初に開くタブ（0:キー配置 1:音量 2:その他 3:クレジット）。
bool showSettingsDialog(HWND owner, Settings& settings, int initialTab = 0);

// ディスプレイ設定ダイアログ。OK で true。lockAspect と、サイズのプリセット番号
// （kDisplayPresets の添字。-1 は「変えない」）を入出力する。
bool showDisplayDialog(HWND owner, bool& lockAspect, int& presetIndex);

// --- settings_io.cpp ---
// 実行ファイルと同じフォルダの tdos_settings.txt。無い・読めないときは既定値。
Settings loadSettings();
bool saveSettings(const Settings& s);

void renderBattle(HDC dc, const App& app, const Layout& lay, int clientW, int clientH);

// 分隊の設定ダイアログ。OK で true（shipsEach と count に入力値）。
bool showSquadronDialog(HWND owner, int& shipsEach, int& count);

// ウィンドウを作ってメッセージループを回す。
int runApp(HINSTANCE inst, int showCmd);

}  // namespace win
}  // namespace tdos
