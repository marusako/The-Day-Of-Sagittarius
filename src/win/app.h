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
#include "core/cheat.h"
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
constexpr int kMenuSettings = 104;  // 設定ダイアログ（上帯の直接コマンド）
constexpr int kMenuDisplay = 108;   // 「ウィンドウ」ダイアログ（上帯の直接コマンド）
constexpr int kMenuRestart = 107;  // 対戦中のみ有効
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
constexpr int kIdResetAlloc = 325;  // 配分を初期値に戻す

enum class Screen { Title, Setup, Battle };

struct App {
    explicit App(const BattleConfig& c) : config(c), battle(c) {}
    BattleConfig config;
    Battle battle;
    Camera cam = {{kMapWidth / 2.0, kMapHeight / 2.0}, kDefaultZoom, 640, 480};
    std::unique_ptr<AiRunner> ai;  // 出撃中だけ持つ
    int selected = -1;
    std::vector<int> group;      // selected に加えて同時に操作する艦隊の id（死んだ艦隊は毎 tick 取り除く）
    int lastSquadronId = -1;     // 最後に選んだ分隊（SwitchMain で戻る先）
    int squadronCount = 1;       // 同じく分隊の数
    bool lockMain = false;       // 視点を操作中の艦隊に固定
    bool paused = false;         // 一時停止中（offline の対戦のみ）
    bool cheatOpen = false;      // コマンド入力ウィンドウを表示中（進行を止める）
    bool dragMove = false;       // 左ボタンを押している間、移動先を更新し続ける
    bool dragOnMinimap = false;  // dragMove の基準がミニマップ（false ならマップ）
    int pressedButton = -1;      // 押している間くぼむボタン（0 LASER 1 TORPID 2 DEPLOY 3 CHANGE、-1 はなし）
    bool rightGrab = false;      // MAP を右ボタンでつかんで視点を動かしている
    Vec2 grabWorld = {0.0, 0.0};  // つかんだ点のワールド座標
    int wayDir = -1;             // WAY ボタンを押している向き（0 上 1 下 2 左 3 右、-1 は押していない）
    int targetId = -1;           // 攻撃対象に選んだ敵艦隊（-1 は未選択）
    std::vector<char> laserOn;    // 艦隊 id ごとのレーザー攻撃 ON（範囲外の id は OFF。戦闘開始・ロードで全 OFF）
    std::vector<char> missileOn;  // 同じくミサイル攻撃 ON
    bool scan = false;           // チート scan: 敵を常に表示
    bool warpPending = false;    // チート warp: 次のマップ上のクリックで選択中の艦隊を移す
    CheatKeyBuffer cheatBuf;     // 対戦中の入力文字（"yuki" の検出用）
    bool updateOffer = false;    // 新しい版の通知を受けたが、対戦中のため確認を後回しにしている
    bool skipCloseConfirm = false;  // true なら終了確認を出さずに閉じる（更新後の再起動用）
    std::wstring notice;         // 画面に出す短い通知
    int noticeTicks = 0;         // 通知の残り tick
    HFONT font = nullptr;
    HFONT midFont = nullptr;
    HFONT bigFont = nullptr;
    HFONT smallFont = nullptr;   // 艦隊ラベル用の小さい文字
    HFONT panelFont = nullptr;     // 右列の太字（小）
    HFONT panelBigFont = nullptr;  // 右列の太字（見出し用の大きめ）

    // ウィンドウ方式。settings.fullscreen が望むモード、displaySwitched は解像度を実際に切り替えている間 true。
    HMENU mainMenu = nullptr;   // 標準ウィンドウの上帯（フルスクリーン中はウィンドウから外している）
    HWND topbar = nullptr;      // フルスクリーン用の重ね表示メニュー
    bool displaySwitched = false;
    bool switching = false;     // 解像度・ウィンドウを切り替えている最中（WM_ACTIVATEAPP を無視する）

    Screen screen = Screen::Title;
    Settings settings = defaultSettings();
    SetupConfig setup;
    // タイトル・出撃準備の子ウィンドウ（画面を切り替えるときにまとめて壊す）。
    std::vector<HWND> controls;
    HWND trackbar[3] = {nullptr, nullptr, nullptr};
    HWND valueLabel[3] = {nullptr, nullptr, nullptr};
    HWND totalLabel = nullptr;
    HWND warnLabel = nullptr;    // 合計が 100 でないときの赤字
    HWND startButton = nullptr;  // 「出撃」ボタン
};

// 艦隊 id の武装が ON か（範囲外は OFF）。
inline bool weaponOn(const std::vector<char>& on, int id) {
    return id >= 0 && id < static_cast<int>(on.size()) && on[static_cast<size_t>(id)] != 0;
}

// CONDITION に並べる艦隊の id。操作中（selectedId）の艦隊と同じ team・player の生きている艦隊だけ（艦隊 → 分隊の番号順）。
// selectedId が無効なら空。
std::vector<int> conditionFleetIds(const Battle& b, int selectedId);

// 操作中が分隊（index >= 2）か。
bool isSquadronSelected(const App& app);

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
// 出撃準備の 2 つの枠と見出しを描く（vpW, vpH はゲーム画面の大きさ）。
void drawSetupFrames(HDC dc, const App& app, int vpW, int vpH);
// 出撃準備の部品（ラジオ・チェック・コンボ）の通知。src は通知元の部品。
void handleSetupCommand(App& app, int id, int code, HWND src);
// トラックバーの操作。src は通知元のトラックバー。
void handleSetupScroll(App& app, HWND src);

// --- settings_dialog.cpp ---
// 設定ダイアログ。OK / 適用のたびに settings へ書き込んでファイルへ保存する。OK で true。
// initialTab は最初に開くタブ（0:キー配置 1:音量 2:その他 3:クレジット）。
bool showSettingsDialog(HWND owner, Settings& settings, int initialTab = 0);

// 「ウィンドウ」ダイアログ（フルスクリーン / 標準ウィンドウ）。OK で true（fullscreen に選択結果）。
bool showDisplayDialog(HWND owner, bool& fullscreen);

// --- settings_io.cpp ---
// 実行ファイルと同じフォルダの tdos_settings.txt。無い・読めないときは既定値。
Settings loadSettings();
bool saveSettings(const Settings& s);

void renderBattle(HDC dc, const App& app, const Layout& lay, int clientW, int clientH);

// 分隊の設定ダイアログ（数 1〜19）。OK で true（count に入力値）。available は今出せる最大数（説明に出す）。
bool showSquadronDialog(HWND owner, int& count, int available);

// ウィンドウを作ってメッセージループを回す。
int runApp(HINSTANCE inst, int showCmd);

}  // namespace win
}  // namespace tdos
