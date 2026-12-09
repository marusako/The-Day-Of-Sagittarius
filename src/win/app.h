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

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/battle_log.h"
#include "core/cheat.h"
#include "core/record.h"
#include "core/replay.h"
#include "core/replay_player.h"
#include "core/settings.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "layout.h"
#include "net.h"

namespace tdos {
namespace win {

// 人間が操作するのは味方（team 0）の player 1 だけ。
constexpr int kHumanTeam = 0;  // OFFLINE の人間の team。ONLINE の参加者は 1（App::humanTeam）
constexpr int kHumanPlayer = 1;

constexpr int kMenuTitle = 103;
constexpr int kMenuExit = 101;
constexpr int kMenuSettings = 104;  // 設定ダイアログ（上帯の直接コマンド）
constexpr int kMenuDisplay = 108;   // 「ウィンドウ」ダイアログ（上帯の直接コマンド）
constexpr int kMenuRestart = 107;  // 対戦中のみ有効
constexpr int kMenuSave = 109;
constexpr int kMenuLoad = 110;
constexpr int kMenuAbout = 111;
constexpr int kMenuReplay = 116;    // リプレイの一覧を開く
constexpr int kMenuRecord = 115;    // 戦績の窓を開く
constexpr int kMenuDiscord = 114;   // Discord の招待ページを開く
constexpr int kMenuDev = 112;       // 「開発」ウィンドウ（上帯の直接コマンド。開発版だけ）

// タイトル・出撃準備の部品の ID（出撃ボタンは IDOK）。
constexpr int kIdStart = 301;
constexpr int kIdLoad = 302;
constexpr int kIdExit = 304;
constexpr int kIdPlayers0 = 311;  // 311..313 が 1v1 / 3v3 / 5v5
constexpr int kIdCpuAi = 315;  // 敵味方共通の CPU レベル
constexpr int kIdResetAlloc = 325;  // 配分を初期値に戻す
constexpr int kIdSetupTab = 340;    // 出撃準備のタブ（OFFLINE / ONLINE）
constexpr int kIdOnlineText = 341;  // ONLINE ページの状況の文（ONLINE ページの部品は 341〜349。showSetupPage が出し分ける）
constexpr int kIdOnlineInfo = 342;       // 説明の文
constexpr int kIdOnlineAddr = 343;       // 相手の IP アドレスの入力
constexpr int kIdOnlinePort = 344;       // ポートの入力
constexpr int kIdOnlineHost = 345;       // 「主催する」
constexpr int kIdOnlineJoin = 346;       // 「参加する」
constexpr int kIdOnlineStop = 347;       // 「やめる」
constexpr int kIdOnlineLabelAddr = 348;  // 「相手のIPアドレス」のラベル
constexpr int kIdOnlineLabelPort = 349;  // 「ポート」のラベル
constexpr int kIdOnlineLabelMine = 350;  // このPCのアドレス 1 行目の種類のラベル（「内部（家庭内）」「外部」）。2・3 行目は 352・354
constexpr int kIdOnlineMyIp = 351;       // このPCのアドレス 1 行目（読み取り専用の欄）。2・3 行目は 353・355
constexpr int kIdOnlineModeCode = 356;     // 「かんたん接続」のラジオ（右上の切り替え）
constexpr int kIdOnlineModeIp = 357;       // 「IP直接」のラジオ（右上の切り替え）
constexpr int kIdOnlineLabelMyCode = 358;  // 「あなたのコード」のラベル
constexpr int kIdOnlineMyCode = 359;       // 自分のコード（読み取り専用）
constexpr int kIdOnlineCopy = 360;         // 「コピー」
constexpr int kIdOnlineLabelPeerCode = 361;  // 「相手のコード」のラベル
constexpr int kIdOnlinePeerCode = 362;     // 相手のコードの入力
constexpr int kIdOnlinePaste = 363;        // 「貼り付け」
constexpr int kIdOnlineConnect = 364;      // （欠番。「つなぐ」は「出撃」ボタンが担う）
constexpr int kIdOnlineMakeCode = 365;     // 「コードを作る」（かんたん接続の開始。主催・参加の区別はない）
constexpr int kIdOnlineStopCode = 366;     // かんたん接続の「やめる」
constexpr int kIdOnlineLast = 366;

enum class Screen { Title, Battle };

// 表示中の撃破エフェクト 1 つ。
struct DestroyEffect {
    Vec2 pos;
    int age;
    bool flagship;
    bool tiny = false;  // ミサイルの迎撃（分隊の撃破より一回り小さい。段階 139c）
};

struct App {
    explicit App(const BattleConfig& c) : config(c), battle(c) {}
    BattleConfig config;
    Battle battle;
    Camera cam = {{2500.0, 5000.0}, kDefaultZoom, 640, 480, 5000.0, 10000.0};
    std::unique_ptr<AiRunner> ai;  // 出撃中だけ持つ
    int selected = -1;
    std::vector<int> group;      // selected に加えて同時に操作する艦隊の id（死んだ艦隊は毎 tick 取り除く）
    int lastSquadronId = -1;     // 最後に選んだ分隊（SwitchMain で戻る先）
    int launchedSquadId = -1;    // F で発艦した直後の分隊（移動地点の指定のあと親へ戻す。なければ -1）
    bool lockMain = false;       // 視点を操作中の艦隊に固定
    bool paused = false;         // 一時停止中（offline の対戦のみ）
    bool cheatOpen = false;      // モーダルのウィンドウ（コマンド入力・分隊設定）を表示中（進行を止める）
    int launchCount = 1;         // F（DEPLOY）で一度に発艦する分隊の数（分隊設定で選ぶ。対戦開始で 1 に戻る）
    bool wantSquadWindow = false;  // R・CHANGE が押された（ウィンドウを開く場所が hwnd を持つので、そこで開く）
    bool dragMove = false;       // 左ボタンを押している間、移動先を更新し続ける
    bool dragOnMinimap = false;  // dragMove の基準がミニマップ（false ならマップ）
    int pressedButton = -1;      // 押している間くぼむボタン（0 LASER 1 MISSILE 2 DEPLOY 3 DETACH、-1 はなし）
    int wayHeld = -1;            // 押している WAY ボタン（0 上 1 下 2 左 3 右、-1 はなし）。押している間、視点を動かす
    double lastPanMs = 0.0;      // 前回の視点移動の処理の時刻
    bool showSquadLines = true;  // 自分の分隊の移動線を出す（X で切り替え）
    std::vector<int> lockIds;    // ロックオン中の敵艦隊・分隊の id（左クリックで追加・解除。旗艦と分隊が混ざる。空は未選択）
    std::vector<char> laserSeen;  // 艦隊 id ごと、レーザー ON にしてから敵の旗艦が見えたことがある（見えなくなったら自動で OFF にする）
    std::vector<char> laserOn;    // 艦隊 id ごとのレーザー攻撃の状態（0 = OFF、1 = ON、2 = Shift+右クリックの固定 ON。範囲外の id は OFF。戦闘開始・ロードで全 OFF）
    bool scan = false;           // チート scan: 敵と敵の視界円を常に表示
    bool warpPending = false;    // チート warp: 次のマップ上のクリックで選択中の艦隊を移す
    TeamNames onlineNames;  // ONLINE 対戦の両チームの名前（握手で交換したもの）
    std::unique_ptr<OnlineRuntime> online;  // ONLINE 対戦の通信と同期（OFFLINE の対戦では null）
    std::vector<MatchRecord> records;  // 戦績（起動時に tdos_record.txt から読む）
    std::unique_ptr<BattleLogWatcher> logWatcher;  // 戦闘のログ（開戦・終戦・轟沈・発見）を作る（対戦中だけ持つ）
    LogBoard log;                // MAP 左下に出すログ（チャットも入る）
    bool chatOpen = false;       // チャット入力ウィンドウ（Enter で出るモーダルの窓）を開いている
    ReplayRecorder replay;       // この対戦のリプレイの記録（enterBattle で begin する）
    int replayNextCheck = 0;     // 次にチェックサムを記録する tick（10 秒ごと）
    bool replaySaved = false;    // この対戦のリプレイを保存した
    // リプレイの再生（段階 155。再生中だけ持つ。app.battle を再生に使う）
    ReplayData replayData;
    std::unique_ptr<ReplayPlayer> replayPlayer;
    int replaySpeed = 1;         // 1・2・4・8（1 回のタイマーで進める tick 数）
    int replayView = 0;          // 0 自分 1 相手 2 全体
    bool endDialogOpen = false;  // 終戦のウィンドウを開いている（開いている間は、ONLINE の再戦をタイマーから始めない）
    bool endDialogShown = false;  // 決着したあとの終戦ウィンドウを、この対戦ですでに出した（出すのは 1 回。閉じたあとは画面のクリックで開き直せる）
    bool resultRecorded = false;  // 今の対戦の結果をすでに records へ足した（決着後に 1 回だけ記録する）
    int humanTeam = kHumanTeam;  // 自分が操作する team（OFFLINE は 0。ONLINE は主催 0・参加 1。対戦を始めるときに決める）
    size_t onlineKnownFleets = 0;  // ONLINE: これまでに見た艦隊の数（増えた分から、出た自分の分隊を見つける）
    int onlineTickDebt = 0;      // ONLINE 中、まだ進めていない tick の数（3 たまるごとに 1 ターン進める）
    CheatKeyBuffer cheatBuf;     // 対戦中の入力文字（"yuki" の検出用）
    bool updateOffer = false;    // 新しい版の通知を受けたが、対戦中のため確認を後回しにしている
    bool skipCloseConfirm = false;  // true なら終了確認を出さずに閉じる（更新後の再起動用）
    std::vector<DestroyEffect> effects;  // 撃破エフェクト（対戦中だけ）
    HFONT font = nullptr;
    HFONT midFont = nullptr;
    HFONT bigFont = nullptr;
    HFONT smallFont = nullptr;   // 艦隊ラベル用の小さい文字
    HFONT panelFont = nullptr;     // 右列の太字（小）
    HFONT headerFont = nullptr;    // COMMAND の見出し
    HFONT statusTextFont = nullptr;  // STATUS の中のラベルと値（panelFont より小さい）
    HFONT statusFont = nullptr;    // STATUS の中の見出し（panelFont より一回り大きい）
    int statusTextH = 12;          // STATUS の中身の文字の高さ（完成図の配置でぶつからない最大。フォントを作るときに測る）
    int statusFontH = 15;          // 「STATUS」の見出しの高さ（中身より一回り大きい）
    int statusH = 109;             // STATUS の枠の高さ（幅の 2/5。完成図の比）
    int commandInnerW = kDefaultCommandInnerW;  // COMMAND の中身の幅（panelFont と headerFont を作ったときに測る）

    // ウィンドウ方式。settings.fullscreen が望むモード、displaySwitched は解像度を実際に切り替えている間 true。
    HMENU mainMenu = nullptr;   // 標準ウィンドウの上帯（フルスクリーン中はウィンドウから外している）
    HWND topbar = nullptr;      // フルスクリーン用の重ね表示メニュー
    bool displaySwitched = false;
    bool switching = false;     // 解像度・ウィンドウを切り替えている最中（WM_ACTIVATEAPP を無視する）

    Screen screen = Screen::Title;
    Settings settings = defaultSettings();
    SetupConfig setup;
    // タイトルの子ウィンドウ（画面を切り替えるときにまとめて壊す）。
    std::vector<HWND> controls;
    int hotButton = 0;  // マウスが乗っているタイトルのボタンの ID（なければ 0）
};

// 艦隊 id の武装が ON か（固定を含む。範囲外は OFF）。
inline bool weaponOn(const std::vector<char>& on, int id) {
    return id >= 0 && id < static_cast<int>(on.size()) && on[static_cast<size_t>(id)] != 0;
}

// 艦隊 id のレーザーが固定 ON（Shift+右クリック）か。
inline bool laserLocked(const std::vector<char>& on, int id) {
    return id >= 0 && id < static_cast<int>(on.size()) && on[static_cast<size_t>(id)] == 2;
}

// 画面の座標 (x, y) が矩形内なら true。
bool inRect(const RECT& r, int x, int y);

// UTF-8 から UTF-16 へ。
std::wstring widen(const std::string& s);
// UTF-16 から UTF-8 へ。
std::string narrow(const std::wstring& s);

// --- screens.cpp: タイトル・出撃準備 ---
void destroyScreenControls(App& app);
void createTitleControls(HWND hwnd, App& app);
void drawTitle(HDC dc, const App& app, int clientW, int clientH);
// タイトルのオーナードローのボタンを描く（WM_DRAWITEM から）。
void drawTitleButton(const DRAWITEMSTRUCT& di, const App& app);
// マウスが乗っているタイトルのボタンを調べ、変わったら描き直す（タイマーから）。
void updateTitleHover(HWND hwnd, App& app);
// 出撃準備のダイアログ（モーダル）。app.setup を直接書き換える。OFFLINE の「出撃」で Offline、ONLINE の握手が終わったら Online（app.online に通信と config が入る）、閉じる・Esc・右クリックで Cancel。
enum class SetupResult { Cancel, Offline, Online };
SetupResult showSetupDialog(HWND owner, App& app);

// --- settings_dialog.cpp ---
// 設定ダイアログ。OK で settings へ書き込んでファイルへ保存する。OK で true。
// initialTab は最初に開くタブ（0:キー配置 1:音量 2:その他 3:クレジット）。
bool showSettingsDialog(HWND owner, Settings& settings, int initialTab = 0);

#ifdef TDOS_DEV_FEATURES
// --- dev_dialog.cpp ---
// 「開発」ウィンドウ（フィルター・武装の調整）。OK で settings の該当項目へ書き込んでファイルへ保存する。OK で true。
// live は武装タブの調整のたびに呼ぶ（開発モードの対戦へ即反映する用）。
// キャンセル時は開く前の値で呼んで戻す。
bool showDevDialog(HWND owner, Settings& settings,
                   std::function<void(const WeaponTuning&)> live);
#endif

// 終戦のウィンドウ（結果・タイトルへ・再戦・リプレイ保存）。
enum class EndChoice { Close, Title, Rematch };
struct EndDialogInfo {
    int winner = -1;        // Battle::winner()（kDrawWinner は引き分け）
    int humanTeam = 0;
    int seconds = 0;        // 対戦時間
    int players = 1;        // 1 / 3 / 5
    bool online = false;
    bool canRematch = true;  // 「再戦」を押せるか
    std::wstring status;     // 状況の行（最初の表示。ONLINE では poll が更新する）
    HFONT bigFont = nullptr;  // 結果の文字用
    bool canSave = true;     // 「リプレイを保存」を押せるか
    // ONLINE の再戦: 「再戦」を押したとき（再戦の希望を相手へ送る）。空なら、押したらすぐ Rematch で閉じる（OFFLINE）。
    std::function<void()> onRematchClick;
    // 200ms ごと（空なら呼ばない）。状況の文と、「再戦」を押せるか、両者が揃って再戦を始めるか（ready）を返す。
    struct Live {
        std::wstring status;
        bool canRematch = true;
        bool ready = false;
    };
    std::function<Live()> poll;
    // 「リプレイを保存」を押したとき。状況の文を返し、成功したら ok を true にする。
    std::function<std::wstring(bool& ok)> onSave;
};
EndChoice showEndDialog(HWND owner, const EndDialogInfo& info);

// リプレイの一覧（replays フォルダー）。再生するものを選んだら true（out に読んだ記録）。
bool showReplayListDialog(HWND owner, ReplayData& out);

// 再生中に MAP の下端へ出す進行バーの矩形（MAP の左上を原点にした座標。w・h は MAP の幅・高さ）。
inline RECT replayBarRect(int w, int h) { return RECT{8, h - 32, w - 8, h - 22}; }

// 「戦績」の窓（通算と、新しい順の一覧。読み取り専用）。
void showRecordDialog(HWND owner, const std::vector<MatchRecord>& records);

// 「ウィンドウ」ダイアログ（フルスクリーン / 標準ウィンドウ）。OK で true（fullscreen に選択結果）。
bool showDisplayDialog(HWND owner, bool& fullscreen);

// --- settings_io.cpp ---
// 実行ファイルと同じフォルダの tdos_settings.txt。無い・読めないときは既定値。
Settings loadSettings();
bool saveSettings(const Settings& s);

void renderBattle(HDC dc, const App& app, const Layout& lay, int clientW, int clientH);

// ウィンドウを作ってメッセージループを回す。
int runApp(HINSTANCE inst, int showCmd);

}  // namespace win
}  // namespace tdos
