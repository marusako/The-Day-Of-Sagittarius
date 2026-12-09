#include "app.h"
#include "filter.h"

#include <windowsx.h>
#include <mmsystem.h>
#include <shellapi.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <set>

#include "bgm.h"
#include "se.h"
#include "chat_window.h"
#include "cheat_window.h"
#include "squad_window.h"
#include "core/chat_filter.h"
#include "core/command.h"
#include "core/rules.h"
#include "core/save.h"
#include "core/version.h"
#include "display_mode.h"
#include "header_art.h"
#include "record_io.h"
#include "replay_io.h"
#include "save_io.h"
#include "topbar.h"
#include "updater.h"

namespace tdos {
namespace win {

namespace {

const wchar_t kClassName[] = L"TdosMainWindow";
const wchar_t* const kTitle = kGameTitleW;  // 版のチャンネルごとの名前（α版 / β版）
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 33;
constexpr UINT_PTR kPanTimerId = 2;           // 視点移動だけの短い周期（戦闘の進行より細かく動かして滑らかにする）
constexpr UINT kPanTimerMs = 15;
constexpr double kPanPixelsPerSec = 600.0;    // 視点移動の速さ（画面上のピクセル。ズームによらず一定）
constexpr double kMaxPanStepSec = 0.05;       // 処理が遅れても一度に飛ばない上限
constexpr int kToggleLinesKey = 'X';          // 分隊の移動線の表示切り替え（固定キー）
constexpr int kAppIconId = 1;                 // app.rc のアイコン

HMENU createMainMenu() {
    HMENU bar = CreateMenu();
    HMENU menu = CreatePopupMenu();
    HMENU play = CreatePopupMenu();
    HMENU save = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuTitle, L"タイトル");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"終了");
    AppendMenuW(play, MF_STRING | MF_GRAYED, kMenuRestart, L"リスタート");  // 対戦中だけ有効
    AppendMenuW(play, MF_STRING, kMenuReplay, L"リプレイ...");
    AppendMenuW(play, MF_STRING, kMenuRecord, L"戦績...");
    AppendMenuW(save, MF_STRING, kMenuSave, L"セーブ");
    AppendMenuW(save, MF_STRING, kMenuLoad, L"ロード");
    AppendMenuW(help, MF_STRING, kMenuAbout, L"バージョン情報...");
    AppendMenuW(help, MF_STRING, kMenuDiscord, L"Discord に参加...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(menu), L"メニュー");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(play), L"プレイ");
    AppendMenuW(bar, MF_STRING, kMenuSettings, L"設定");     // 直接ダイアログを開く
    AppendMenuW(bar, MF_STRING, kMenuDisplay, L"ウィンドウ");  // 直接ダイアログを開く
#ifdef TDOS_DEV_FEATURES
    AppendMenuW(bar, MF_STRING, kMenuDev, L"開発");  // 直接ダイアログを開く
#endif
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(save), L"保存");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"ヘルプ");
    return bar;
}

App* appOf(HWND hwnd) { return reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)); }

// 戦闘画面の矩形（COMMAND の幅は測った値）。
Layout battleLayout(const App& app) {
    return computeLayout(kGameScreenWidth, kGameScreenHeight, app.commandInnerW, app.statusH);
}

// COMMAND の中身の幅。題字・見出し・ボタンの、それぞれ最長の文字が入る幅のうちいちばん大きいもの。
int measureCommandInnerW(HWND hwnd, HFONT font, HFONT headerFont) {
    HDC dc = GetDC(hwnd);
    if (!dc) return kDefaultCommandInnerW;
    HGDIOBJ old = SelectObject(dc, font);
    auto widest = [dc](std::initializer_list<const wchar_t*> labels) {
        int w = 0;
        for (const wchar_t* s : labels) {
            SIZE size = {};
            GetTextExtentPoint32W(dc, s, lstrlenW(s), &size);
            w = std::max(w, static_cast<int>(size.cx));
        }
        return w;
    };
    const int button = 2 * kButtonInset + widest({L"LASER", L"TORPID", L"DEPLOY", L"CHANGE"}) + kButtonCut;
    const int title = widest({L"COMMAND"}) + kTitleBarExtra;
    SelectObject(dc, headerFont);
    const int header = kHeaderTextLeft + widest({L"ATTACK", L"SCOUT", L"MOVE"}) + headerart::kRightEdge;
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return std::max({header, button, title, headerart::kWidth});
}

HFONT makeHeavyFont(int height) {
    return CreateFontW(height, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Black");
}

// STATUS の文字の大きさを、完成図（横 5 : 縦 2）の配置で文字がぶつからない最大にする。
// 見出し「STATUS」は中身より一回り（3px）大きい。枠の高さ statusH は幅の 2/5。
void makeStatusFonts(HWND hwnd, App& app) {
    const int W = kGameScreenWidth * 34 / 100;  // 右列の幅
    int chosen = 10;
    if (HDC dc = GetDC(hwnd)) {
        for (int h = 18; h >= 10; --h) {
            HFONT f = makeHeavyFont(h);
            HGDIOBJ old = SelectObject(dc, f);
            auto width = [&](const wchar_t* s) {
                SIZE size = {};
                GetTextExtentPoint32W(dc, s, lstrlenW(s), &size);
                return static_cast<int>(size.cx);
            };
            // 完成図の高さは文字 18px 相当。幅が足りなければ、行の文字が数字や右の列にぶつからない最大まで下げる
            const bool fits = width(L"OFFENSIVE") + width(L"000") / 2 <= W * (0.379 - 0.051) &&
                              width(L"DEFENSIVE") <= W * (0.82 - 0.504) &&
                              width(L"SHIPS LEFT") <= W * (0.35 - 0.051) &&
                              width(L"SPEED") <= W * (0.25 - 0.051);
            SelectObject(dc, old);
            DeleteObject(f);
            if (fits) {
                chosen = h;
                break;
            }
        }
        ReleaseDC(hwnd, dc);
    }
    app.statusTextH = chosen;
    app.statusFontH = chosen + 3;
    app.statusTextFont = makeHeavyFont(app.statusTextH);
    app.statusFont = makeHeavyFont(app.statusFontH);
    app.statusH = (W * 2 + 2) / 5;  // 完成図は横 5 : 縦 2
}

void syncCamera(App& app) {
    const Layout lay = battleLayout(app);
    app.cam.viewW = std::max(1, static_cast<int>(lay.map.right - lay.map.left));
    app.cam.viewH = std::max(1, static_cast<int>(lay.map.bottom - lay.map.top));
}

// フルスクリーンへ（on）または標準ウィンドウへ（!on）。成功したら true。
// フルスクリーンにできなかったときは、メッセージを出して標準ウィンドウのままにする。
bool setFullscreen(HWND hwnd, App& app, bool on) {
    app.switching = true;
    bool ok = true;
    if (on) {
        SetMenu(hwnd, nullptr);  // フルスクリーン中は上帯を付けない
        if (enterFullscreen(hwnd)) {
            app.displaySwitched = true;
            setTopbarEnabled(app.topbar, true);
        } else {
            SetMenu(hwnd, app.mainMenu);
            placeWindowed(hwnd);
            ok = false;
        }
    } else {
        setTopbarEnabled(app.topbar, false);
        SetMenu(hwnd, app.mainMenu);
        leaveFullscreen(hwnd);
        app.displaySwitched = false;
    }
    app.switching = false;
    if (!ok) {
        MessageBoxW(hwnd, L"フルスクリーンに切り替えられませんでした。標準ウィンドウのまま続けます。", kTitle,
                    MB_OK | MB_ICONWARNING);
    }
    return ok;
}

// 「ウィンドウ」ダイアログ。OK なら方式を切り替えて保存する。
void windowSettings(HWND hwnd, App& app) {
    bool fullscreen = app.settings.fullscreen;
    if (!showDisplayDialog(hwnd, fullscreen)) return;
    if (fullscreen != app.settings.fullscreen) {
        app.settings.fullscreen = fullscreen && setFullscreen(hwnd, app, true);
        if (!fullscreen) setFullscreen(hwnd, app, false);
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    saveSettings(app.settings);
}

// フルスクリーン中は、別のアプリへ切り替わっても解像度を 800x600 のまま保つ。
// 非アクティブでは最前面を外して最小化し、戻ってきたら元に戻して最前面にするだけ。
void onActivateApp(HWND hwnd, App& app, bool active) {
    if (app.switching || !app.settings.fullscreen || !app.displaySwitched) return;
    if (!active) {
        setTopbarEnabled(app.topbar, false);
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        ShowWindow(hwnd, SW_SHOWMINNOACTIVE);
    } else {
        ShowWindow(hwnd, SW_RESTORE);
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        setTopbarEnabled(app.topbar, true);
    }
}

// 押している最中のマウス操作をすべて取り消す。
void clearMouseState(App& app) {
    app.dragMove = false;
    app.dragOnMinimap = false;
    app.pressedButton = -1;
    app.wayHeld = -1;
}

// 艦隊を選ぶ。分隊なら SwitchMain の戻り先として覚える。
void selectFleet(App& app, int id) {
    if (id != app.launchedSquadId) app.launchedSquadId = -1;  // 手で別の艦隊・分隊を選んだら、発艦直後の扱いは終わり
    app.selected = id;
    app.group.clear();  // 選択を変えたらグループは解除
    if (id >= 0 && id < static_cast<int>(app.battle.fleets().size()) &&
        !isFlagship(app.battle.fleets()[static_cast<size_t>(id)].index))
        app.lastSquadronId = id;
}

// ユーザーが今操作している味方 CPU（player 2 以降）の番号。操作中の艦隊とグループ。その艦隊に CPU は判断を出さない。
std::set<int> humanControlledPlayers(const App& app) {
    std::set<int> players;
    const std::vector<Fleet>& fs = app.battle.fleets();
    auto add = [&](int id) {
        if (id < 0 || id >= static_cast<int>(fs.size())) return;
        const Fleet& f = fs[static_cast<size_t>(id)];
        if (f.team == app.humanTeam && f.player >= 2) players.insert(f.player);
    };
    add(app.selected);
    for (int id : app.group) add(id);
    return players;
}

// 選択中の艦隊が死んでいたら次の艦隊へ。
void fixSelection(App& app) {
    int s = app.selected;
    bool ok = s >= 0 && s < static_cast<int>(app.battle.fleets().size()) &&
              app.battle.fleets()[static_cast<size_t>(s)].alive;
    if (!ok) selectFleet(app, nextPlayerFleetId(app.battle, app.humanTeam, kHumanPlayer, -1));
}

// 命令の適用先（主選択 + グループ）。
std::vector<int> targetsOf(const App& app) {
    std::vector<int> t;
    if (app.selected >= 0) t.push_back(app.selected);
    t.insert(t.end(), app.group.begin(), app.group.end());
    return t;
}

// 艦隊用の命令（速度・攻撃・発艦）の適用先。選んだ艦隊・分隊それぞれの親の艦隊（重複は 1 回）。
std::vector<int> fleetTargetsOf(const App& app) {
    std::vector<int> t;
    for (int id : targetsOf(app)) {
        const int p = parentFleetId(app.battle, id);
        if (p >= 0 && std::find(t.begin(), t.end(), p) == t.end()) t.push_back(p);
    }
    return t;
}

// 死んだ艦隊と主選択を group から取り除く。
void pruneGroup(App& app) {
    const std::vector<Fleet>& fs = app.battle.fleets();
    const int n = static_cast<int>(fs.size());
    const int sel = app.selected;
    app.group.erase(std::remove_if(app.group.begin(), app.group.end(),
                                   [&](int id) { return id < 0 || id >= n || id == sel || !fs[static_cast<size_t>(id)].alive; }),
                    app.group.end());
}

void centerOnSelected(App& app) {
    if (app.selected < 0) return;
    centerCamera(app.cam, app.battle.fleets()[static_cast<size_t>(app.selected)].pos);
}

// 人間の操作は、すべてコマンドとして実行する（段階 137。ONLINE ではこのコマンドを相手へ送る）。
bool issue(App& app, CommandType type, std::vector<int> ids, int value = 0, Vec2 dest = {0.0, 0.0},
           std::vector<int> locked = {}) {
    Command c;
    c.type = type;
    c.ids = std::move(ids);
    c.value = value;
    c.dest = dest;
    c.locked = std::move(locked);
    if (app.online && app.online->session) {  // ONLINE: 相手へ送り、2 ターン先に両者で実行する（段階 139）
        app.online->session->queue(c);
        return true;
    }
    app.replay.addOp(app.battle.tickCount(), app.humanTeam, c);  // リプレイ（OFFLINE。ONLINE は LockstepSession の履歴を使う）
    return applyCommand(app.battle, app.humanTeam, c);
}

void setSpeed(App& app, int level) { issue(app, CommandType::Speed, fleetTargetsOf(app), level); }

// 武装の操作対象の艦隊 id。操作中の艦隊（分隊なら親）。味方 CPU の艦隊でも、操作中は自分の艦隊として操作できる（CPU は撃たない）。
std::vector<int> weaponTargetsOf(const App& app) { return fleetTargetsOf(app); }

// レーザーの操作。通常（右クリック。キーの G でも）は、全員 ON（固定を含む）なら OFF に、そうでなければ ON に。
// lock（Shift + 右クリック）は全員を固定 ON にする（ON 状態でも固定にする。固定の解除は通常の操作）。
void cannon(App& app, bool lock) {
    const std::vector<int> ids = weaponTargetsOf(app);
    if (ids.empty()) return;
    std::vector<char>& on = app.laserOn;
    bool allOn = true;
    for (int id : ids) allOn = allOn && weaponOn(on, id);
    if (on.size() < app.battle.fleets().size()) on.resize(app.battle.fleets().size(), 0);
    for (int id : ids)
        if (id >= 0 && id < static_cast<int>(on.size())) {
            const int next = lock ? toggledLaserState(0, true) : toggledLaserState(allOn ? 1 : 0, false);
            on[static_cast<size_t>(id)] = static_cast<char>(next);
            if (static_cast<size_t>(id) < app.laserSeen.size()) app.laserSeen[static_cast<size_t>(id)] = 0;  // ON にし直したら見えた記録は付け直す
            if (next == 0) issue(app, CommandType::StopCannon, {id});  // OFF にしたらレーザーも止める
        }
}

bool shiftHeld() { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }

// TORPID ボタンが無効（操作対象、分隊なら親の艦隊の発動回数が尽きた）か。
bool missileButtonDisabled(const App& app) {
    const int parentId = parentFleetId(app.battle, app.selected);
    return parentId >= 0 && app.battle.fleets()[static_cast<size_t>(parentId)].torpidLeft <= 0;
}

// 押すたびに、射程内の見える敵分隊すべてへ 1 発ずつ撃つ（敵分隊はロックオンできない）。発動 1 回で、残りの回数が 1 減る。
void torpid(App& app) {
    const std::vector<int> ids = weaponTargetsOf(app);
    if (ids.empty()) return;
    issue(app, CommandType::Torpid, ids, 0, {0.0, 0.0}, app.lockIds);  // 撃てないとき（回数切れ・射程内に分隊なし）は何も出さない（画面の文字は左上の情報だけ。段階 135）
}

// レーザー ON の味方艦隊に撃たせる（毎 tick）。
void autoFireHuman(App& app) {
    std::vector<int> lasers;
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive || f.team != app.humanTeam) continue;  // 味方 CPU の艦隊も、操作中にレーザーを ON にしたら撃つ
        if (!isFlagship(f.index)) continue;  // 武装を持つのは艦隊だけ
        if (weaponOn(app.laserOn, f.id)) lasers.push_back(f.id);
    }
    // ON にしたあと敵の旗艦が見えていて、1 つも見えなくなったら OFF にする（見えたことが無いうちは ON のまま待つ）
    if (app.laserSeen.size() < app.battle.fleets().size()) app.laserSeen.resize(app.battle.fleets().size(), 0);
    for (auto it = lasers.begin(); it != lasers.end();) {
        const size_t id = static_cast<size_t>(*it);
        if (hasVisibleEnemyFlagship(app.battle, *it)) {
            app.laserSeen[id] = 1;
            ++it;
        } else if (app.laserSeen[id] && laserAutoOffAllowed(app.laserOn[id])) {  // 固定（Shift+右クリック）は見えなくなっても OFF にしない
            app.laserOn[id] = 0;
            app.laserSeen[id] = 0;
            issue(app, CommandType::StopCannon, {*it});
            it = lasers.erase(it);
        } else {
            ++it;
        }
    }
    if (lasers.empty()) return;
    // ロックした旗艦が見えているときは、ロック外へ向いているレーザーを止めてロック側へつなぎ替える
    bool lockedFlagship = false;
    for (int id : app.lockIds) {
        const std::vector<Fleet>& fs = app.battle.fleets();
        if (id >= 0 && id < static_cast<int>(fs.size()) && fs[static_cast<size_t>(id)].alive &&
            isFlagship(fs[static_cast<size_t>(id)].index))
            lockedFlagship = true;
    }
    if (lockedFlagship) {
        for (int id : lasers) {
            const int cur = app.battle.fleets()[static_cast<size_t>(id)].beamTarget;
            if (cur != -1 && std::find(app.lockIds.begin(), app.lockIds.end(), cur) == app.lockIds.end())
                issue(app, CommandType::StopCannon, {id});
        }
    }
    issue(app, CommandType::Laser, lasers, 0, {0.0, 0.0}, app.lockIds);
}

// 戦闘に使う武装の調整値。開発版なら設定の値（開発モードかどうかは問わない）、それ以外は既定値に固定する。
WeaponTuning activeTune(const App& app) {
#ifdef TDOS_DEV_FEATURES
    return app.settings.tune;
#else
    (void)app;
    return gameDefaultTuning();
#endif
}

// 対戦中なら、保存した調整値を開発モードに関係なく戦闘へ反映する。
void applyBattleSettings(App& app) {
    if (app.screen != Screen::Battle || app.online) return;  // ONLINE 中は調整値を変えない（両者の戦闘がずれるため）
    app.config.tune = activeTune(app);
    app.battle.setTune(app.config.tune);
}

// ロックが死亡・不可視になったら外す。
void fixTarget(App& app) {
    app.lockIds.erase(std::remove_if(app.lockIds.begin(), app.lockIds.end(),
                                     [&](int id) { return !app.battle.isVisible(app.humanTeam, id); }),  // 死亡・範囲外の id も不可視として扱われる
                      app.lockIds.end());
}

// 敵艦隊のロックオンの切り替え（常に 1 つまで。敵の分隊はロックオンできない。判断は core の toggledLockIds）。
void toggleLock(App& app, int enemyId) { app.lockIds = toggledLockIds(app.battle, app.lockIds, enemyId); }

// 選択中の艦隊から、分隊設定で選んだ数の分隊を出す（分隊を操作中は、その親の艦隊から出す。段階 131）。残りの枠が足りなければ入る数だけ。
// 出したら分隊設定は 1 に戻る。出した分隊が複数なら、すべてを同時操作（最新が主選択、残りがグループ）にする。発艦直後の分隊として覚える。
void squadronLaunch(App& app) {
    const int parentId = parentFleetId(app.battle, app.selected);  // 分隊の操作中は親の艦隊から出す（分隊からは出せない。段階 130・132）
    if (parentId < 0) return;
    const Fleet parent = app.battle.fleets()[static_cast<size_t>(parentId)];
    const int n = std::min(std::max(1, app.launchCount), launchLimit(app.battle, parentId));
    if (n < 1 || !splitFailureReason(app.battle, parentId, std::max(1, n)).empty()) return;  // 出せないときは何も出さない
    if (app.online) {  // ONLINE: 分隊は 2 ターンあとに出る。出たら stepOnline が選択する（selectNewOnlineSquads）
        issue(app, CommandType::Split, {parentId}, n);
        app.launchCount = 1;
        return;
    }
    const size_t before = app.battle.fleets().size();
    if (!issue(app, CommandType::Split, {parentId}, n)) return;
    app.launchCount = 1;  // 分隊設定は「次の 1 回」だけ。出したら 1 に戻る
    std::vector<int> launched;
    for (size_t i = before; i < app.battle.fleets().size(); ++i) launched.push_back(static_cast<int>(i));
    const int main = launched.back();  // 最新
    selectFleet(app, main);  // group は解除され、lastSquadronId も更新される
    for (int id : launched)
        if (id != main) app.group.push_back(id);  // 同時操作
    app.launchedSquadId = main;
}

// 複数操作（分隊を 2 隻以上選んでいる）か、発艦直後の分隊を操作中なら、命令を 1 つ出したあとに親の艦隊の単体操作へ戻す。
// ふつうに 1 隻だけ選んだ分隊は戻さない（単体操作と同じ操作感）。
void releaseAfterOrder(App& app) {
    const bool multi = !app.group.empty();
    const bool launched = app.launchedSquadId >= 0 && app.selected == app.launchedSquadId;
    if (!multi && !launched) return;
    const int parentId = releaseTarget(app.battle, app.selected);
    if (parentId < 0 || parentId == app.selected) {
        app.launchedSquadId = -1;
        return;
    }
    selectFleet(app, parentId);  // group・launchedSquadId も空になる
}

// 操作中の艦隊（主選択 + グループ）の移動先を決める。
void orderMove(App& app, Vec2 dest) { issue(app, CommandType::Move, targetsOf(app), 0, dest); }

// マップ上のクライアント座標 (x, y) をマップ内の座標へ。
Vec2 mapPoint(const Layout& lay, int x, int y) {
    return Vec2{static_cast<double>(x - lay.map.left), static_cast<double>(y - lay.map.top)};
}

// クライアント座標 (x, y) をミニマップ矩形に対する位置としてマップ座標へ（範囲外はクランプ）。
Vec2 minimapPoint(const App& app, const Layout& lay, int x, int y) {
    int mw = static_cast<int>(lay.minimap.right - lay.minimap.left);
    int mh = static_cast<int>(lay.minimap.bottom - lay.minimap.top);
    return minimapToWorld(Vec2{static_cast<double>(x - lay.minimap.left), static_cast<double>(y - lay.minimap.top)}, mw, mh,
                         Vec2{app.cam.mapW, app.cam.mapH}, app.cam.flipped);
}

// ボタンを押している間、現在のカーソル位置へ移動先を更新し続ける。
void dragMoveToCursor(HWND hwnd, App& app) {
    POINT pt;
    if (!GetCursorPos(&pt)) return;
    ScreenToClient(hwnd, &pt);
    const Layout lay = battleLayout(app);
    if (app.dragOnMinimap)
        orderMove(app, minimapPoint(app, lay, pt.x, pt.y));
    else
        orderMove(app, screenToWorld(app.cam, mapPoint(lay, pt.x, pt.y)));
}

// CONDITION の行 (x, y) にある味方の艦隊の id。なければ（轟沈した行も）-1。
int conditionFleetAt(const App& app, const Layout& lay, int x, int y) {
    if (!hasAllyFlagships(app.battle, app.selected)) return -1;  // 敵の情報の行は押しても何もしない
    const std::vector<int> ids = conditionIds(app.battle, app.selected, app.lockIds);
    for (int row = 0; row < static_cast<int>(ids.size()); ++row) {
        if (!inRect(conditionRowRect(lay, row), x, y)) continue;
        const int id = ids[static_cast<size_t>(row)];
        const Fleet& f = app.battle.fleets()[static_cast<size_t>(id)];
        return f.alive && f.team == app.humanTeam ? id : -1;
    }
    return -1;
}

// 複数操作への追加・解除（MAP 上の Shift + 左クリック）。対象は分隊だけで、艦隊とは同時に操作しない（艦隊を選んでいるときは艦隊を外す）。
void shiftSelect(App& app, int id) {
    const Selection next = shiftClickSelect(app.battle, Selection{app.selected, app.group}, id);
    if (next.main == app.selected && next.group == app.group) return;
    const int keepLaunched = app.launchedSquadId;
    selectFleet(app, next.main);  // 主選択が変わるなら lastSquadronId なども更新（group は空になる）
    app.group = next.group;
    if (next.main == keepLaunched) app.launchedSquadId = keepLaunched;  // 発艦直後の分隊のまま追加・解除しても扱いは続く
}

// チートのコマンド入力ウィンドウを開き、入力されたコマンドを実行する。開いている間は進行が止まる。
void openCheatWindow(HWND hwnd, App& app) {
    if (app.online) return;  // ONLINE 中はチートを使えない（scan・warp は両者の戦闘がずれるため）
    app.replay.markTainted();  // コマンド窓を開いた対戦は、リプレイを保存できない（warp・scan などで、操作の記録と結果が合わなくなるため）
    app.cheatOpen = true;
    clearMouseState(app);
    if (GetCapture() == hwnd) ReleaseCapture();
    CheatCommand cmd = CheatCommand::Unknown;
    const bool ok = showCheatWindow(hwnd, cmd);
    app.cheatOpen = false;
    app.cheatBuf.clear();
    if (ok) {
        switch (cmd) {
            case CheatCommand::Scan:
                app.scan = !app.scan;
                app.battle.setScanCheat(app.scan);
                break;
            case CheatCommand::Warp:
                if (app.selected >= 0) app.warpPending = true;
                break;
            case CheatCommand::Unknown:
                break;
        }
    }
    SetFocus(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 分隊設定ウィンドウを開き、選んだ数を launchCount に入れる。開いている間は進行が止まる。
void openSquadWindow(HWND hwnd, App& app) {
    app.wantSquadWindow = false;
    if (app.selected < 0) return;
    const int limit = launchLimit(app.battle, app.selected);
    if (limit < 1) return;
    app.cheatOpen = true;
    clearMouseState(app);
    if (GetCapture() == hwnd) ReleaseCapture();
    int count = app.launchCount;
    if (showSquadWindow(hwnd, limit, count)) app.launchCount = count;
    app.cheatOpen = false;
    SetFocus(hwnd);
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 左クリックの処理。空き地で移動を指定したとき（ドラッグで移動地点を更新してよいとき）だけ true。
bool onLeftClick(App& app, const Layout& lay, int x, int y) {
    // WAY は視点を動かすだけなので、一時停止中も使える
    for (int i = 0; i < 4; ++i) {
        if (inRect(lay.wayButton[i], x, y)) {
            app.wayHeld = i;
            return false;
        }
    }
    if (app.warpPending) {
        if (inRect(lay.map, x, y) && app.selected >= 0) {
            app.battle.warpFleet(app.selected, screenToWorld(app.cam, mapPoint(lay, x, y)));
            app.warpPending = false;
        }
        return false;
    }
    if (app.paused) return false;
    if (inRect(lay.map, x, y)) {
        Vec2 p = mapPoint(lay, x, y);
        const MapClick click = resolveMapClick(app.battle, app.humanTeam, app.cam, p);  // 判断は core（敵の分隊は無視・近いほうを選ぶ）
        if (click.kind == MapClickKind::LockEnemy) {
            toggleLock(app, click.id);  // 敵艦隊の上の左クリックはロックオンの切り替え（移動命令にはしない）
            return false;
        }
        if (click.kind == MapClickKind::SelectAlly) {
            const int id = click.id;
            // Shift + 左クリックは、分隊を複数操作に加える・外す（艦隊は加えられない。命令を 1 つ出したら解除）
            if ((GetKeyState(VK_SHIFT) & 0x8000) != 0 && app.selected >= 0)
                shiftSelect(app, id);
            else
                selectFleet(app, id);
            return false;
        }
        orderMove(app, screenToWorld(app.cam, p));
        app.dragOnMinimap = false;
        return true;
    }
    if (inRect(lay.minimap, x, y)) {
        orderMove(app, minimapPoint(app, lay, x, y));
        app.dragOnMinimap = true;
        return true;
    }
    // 分隊の操作中も、これらは親の艦隊に作用する
    for (int i = 0; i <= kMaxSpeed; ++i) {
        if (inRect(lay.speedButton[i], x, y)) {
            setSpeed(app, i);
            return false;
        }
    }
    if (inRect(lay.laserButton, x, y)) {
        cannon(app, shiftHeld());
        return false;
    }
    if (inRect(lay.torpidButton, x, y)) {
        torpid(app);
        return false;
    }
    if (inRect(lay.deployButton, x, y)) {
        squadronLaunch(app);
        return false;
    }
    if (inRect(lay.changeButton, x, y)) {
        app.wantSquadWindow = true;  // 分隊設定ウィンドウ（開く場所で hwnd を使う）
        return false;
    }
    const int cid = conditionFleetAt(app, lay, x, y);
    if (cid >= 0) selectFleet(app, cid);  // selectFleet が group を空にする
    return false;
}

// 設定の割り当てに無いキーのための固定の別名（テンキー）。
bool fallbackAction(WPARAM key, Action& out) {
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD6) {
        out = static_cast<Action>(static_cast<int>(Action::Speed0) + static_cast<int>(key - VK_NUMPAD0));
        return true;
    }
    return false;
}

// 決着したので、終戦のウィンドウを出す（WM_TIMER の処理の途中でモーダルに入らないよう、メッセージにして後で出す）。
constexpr UINT kMsgBattleEnded = WM_APP + 4;
// ONLINE: 終戦のウィンドウを閉じたあとで、両者の再戦の希望が揃った（再戦を始める）。
constexpr UINT kMsgOnlineRematch = WM_APP + 5;
// リプレイに、チェックサムを記録する間隔（10 秒）。
constexpr int kReplayCheckTicks = 10 * kTicksPerSec;

// Enter: チャット入力ウィンドウ（モーダル。長門モードのコマンド窓と同じ作り）を出し、Enter で送る（空なら取り消し）。
// モーダルの間も WM_TIMER は届くので、対戦の時間は進む。親ウィンドウは無効になるので、ゲームのキー・マウスは効かない。
void openChat(HWND hwnd, App& app) {
    if (app.chatOpen || app.cheatOpen) return;
    app.chatOpen = true;
    clearMouseState(app);
    if (GetCapture() == hwnd) ReleaseCapture();
    std::wstring text;
    const bool ok = showChatWindow(hwnd, text);
    app.chatOpen = false;
    InvalidateRect(hwnd, nullptr, FALSE);
    if (!ok || app.screen != Screen::Battle) return;  // 取り消し（窓が開いている間に、切断などでタイトルへ戻ったときも送らない）
    const std::string body = sanitizeChat(narrow(text));
    if (body.empty()) return;
    const std::string name = app.online ? app.onlineNames.fleet[app.humanTeam] : clampFleetName(app.settings.fleetName);
    app.log.add(makeChatLine(app.battle.tickCount(), name, app.settings.chatFilter ? maskBadWords(body) : body));  // 自分の画面でも、設定が ON なら不適切な言葉は * で隠す（送る文は元のまま。相手の画面では相手の設定で隠れる）
    if (app.online && app.online->session) app.online->session->sendChat(body);
}

void onKey(HWND hwnd, App& app, WPARAM key, LPARAM lp) {
    if (key == VK_RETURN) {  // チャット（ONLINE は決着後は相手へ届かないので、出さない）
        if ((lp & (1 << 30)) == 0 && !(app.online && app.battle.winner() != -1)) openChat(hwnd, app);
        return;
    }
    if (app.battle.winner() != -1) return;  // 終了後はキー操作を受け付けない
    if (key == VK_ESCAPE) {
        if (app.warpPending) {
            app.warpPending = false;  // ワープの取り消し
        } else if ((lp & (1 << 30)) == 0 && !app.online) {  // ONLINE 中は一時停止できない
            app.paused = !app.paused;  // 一時停止の切り替え（offline の対戦のみ。この関数は対戦中だけ呼ばれる）
            app.dragMove = false;
            app.dragOnMinimap = false;
            app.pressedButton = -1;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (app.paused) return;  // 停止中は命令を受け付けない（視点移動はキーの押下状態で行う）
    Action a = Action::PanUp;
    bool found = false;
    a = actionForKey(app.settings, static_cast<int>(key), &found);
    const bool repeat = (lp & (1 << 30)) != 0;  // 押しっぱなしの繰り返し
    if (!found && !fallbackAction(key, a)) {
        // 固定キー。X を設定でほかの操作に割り当てた場合は、そちらが優先
        if (key == kToggleLinesKey && !repeat) {
            app.showSquadLines = !app.showSquadLines;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return;
    }
    switch (a) {
        case Action::PanUp:
        case Action::PanDown:
        case Action::PanLeft:
        case Action::PanRight:
            // 視点移動はキーの押下状態で行う（panByInput）。繰り返し入力で再描画すると視点がカクつくので、ここで返る
            return;
        case Action::Speed0: setSpeed(app, 0); break;
        case Action::Speed1: setSpeed(app, 1); break;
        case Action::Speed2: setSpeed(app, 2); break;
        case Action::Speed3: setSpeed(app, 3); break;
        case Action::Speed4: setSpeed(app, 4); break;
        case Action::Torpid:
            if (!repeat) torpid(app);  // 長押し（キーの自動リピート）では撃たない。連打は使える（段階 135）
            break;
        case Action::Cannon: cannon(app, shiftHeld()); break;
        case Action::SquadronGather:
            if (!repeat) {
                issue(app, CommandType::ToggleGather, targetsOf(app));  // もう一度押すとキャンセル
                releaseAfterOrder(app);  // 複数操作は命令を 1 つ出したら解除
            }
            break;
        case Action::SquadronChange:
            if (!repeat) app.wantSquadWindow = true;
            break;
        case Action::SquadronLaunch:
            if (!repeat) squadronLaunch(app);
            break;
        case Action::SwitchMain:
            if (!repeat) {
                // 操作中の艦隊（ほかの味方でも）とその分隊の間で切り替える。人間の主艦隊には戻らない
                int player = kHumanPlayer;
                const std::vector<Fleet>& fs = app.battle.fleets();
                if (app.selected >= 0 && app.selected < static_cast<int>(fs.size()) &&
                    fs[static_cast<size_t>(app.selected)].team == app.humanTeam)
                    player = fs[static_cast<size_t>(app.selected)].player;
                int n = toggleMainSquadron(app.battle, app.humanTeam, player, app.selected, app.lastSquadronId);
                if (n >= 0) selectFleet(app, n);
            }
            break;
        case Action::LockMain:
            if (!repeat) app.lockMain = !app.lockMain;
            break;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

bool keyDown(int vk) { return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0; }

// 高分解能の現在時刻（ミリ秒）。
double nowMs() {
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return static_cast<double>(count.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

// 毎 tick、視点固定中は操作中の艦隊（無効なら主艦隊）を追う。
void followLocked(App& app) {
    if (!app.lockMain) return;
    int id = app.selected;
    const std::vector<Fleet>& fs = app.battle.fleets();
    if (id < 0 || id >= static_cast<int>(fs.size()) || !fs[static_cast<size_t>(id)].alive) {
        id = -1;
        for (const Fleet& f : fs)
            if (f.alive && f.team == app.humanTeam && f.player == kHumanPlayer && isFlagship(f.index)) id = f.id;
    }
    if (id >= 0) followFleet(app.cam, app.battle, id);
}

// 視点移動のキー（設定のキーと矢印キー）か WAY ボタンを押している間、等速で視点を動かす（視点固定中は動かさない）。
void panByInput(HWND hwnd, App& app) {
    const double now = nowMs();
    const double seconds = std::min((now - app.lastPanMs) / 1000.0, kMaxPanStepSec);
    app.lastPanMs = now;
    if (app.lockMain) return;
    if (GetForegroundWindow() != hwnd || !IsWindowEnabled(hwnd)) return;  // 非アクティブ・ダイアログ中
    const int* k = app.settings.keys;
    const bool up = app.wayHeld == 0 || keyDown(k[static_cast<int>(Action::PanUp)]) || keyDown(VK_UP);
    const bool down = app.wayHeld == 1 || keyDown(k[static_cast<int>(Action::PanDown)]) || keyDown(VK_DOWN);
    const bool left = app.wayHeld == 2 || keyDown(k[static_cast<int>(Action::PanLeft)]) || keyDown(VK_LEFT);
    const bool right = app.wayHeld == 3 || keyDown(k[static_cast<int>(Action::PanRight)]) || keyDown(VK_RIGHT);
    const Vec2 d = panDirection(up, down, left, right);
    if (d.x == 0.0 && d.y == 0.0) return;
    const double pixels = kPanPixelsPerSec * seconds;
    panCamera(app.cam, d.x * pixels, d.y * pixels);
    InvalidateRect(hwnd, nullptr, FALSE);
    UpdateWindow(hwnd);  // WM_PAINT を待たずにすぐ描く
}

// 画面を切り替える（部品を作り直す）。
// 破棄と作成の途中の描画を見せないよう、再描画を止めてから入れ替え、最後にまとめて描く。
void showScreen(HWND hwnd, App& app, Screen next) {
    if (app.chatOpen) closeChatWindow();  // 画面を変えるとき、開いているチャット窓は取り消す
    SendMessageW(hwnd, WM_SETREDRAW, FALSE, 0);
    destroyScreenControls(app);
    app.screen = next;
    if (next != Screen::Battle) {
        app.replayPlayer.reset();  // リプレイの再生を終える
        app.online.reset();  // ONLINE の通信は対戦を出たら切る（相手側は切断として扱う）
        app.humanTeam = kHumanTeam;
        app.cam.flipped = false;
    }
    app.paused = false;
    clearMouseState(app);
    if (GetCapture() == hwnd) ReleaseCapture();
    app.group.clear();
    app.warpPending = false;
    app.lockIds.clear();
    app.effects.clear();
    app.scan = false;
    app.battle.setScanCheat(false);
    app.cheatBuf.clear();
    if (app.mainMenu) EnableMenuItem(app.mainMenu, kMenuRestart, MF_BYCOMMAND | (next == Screen::Battle ? MF_ENABLED : MF_GRAYED));
    if (next == Screen::Title) createTitleControls(hwnd, app);
    if (next == Screen::Battle) {
        SetFocus(hwnd);
        startBgm(effectiveVolumePercent(app.settings.masterVolume, app.settings.bgmVolume));  // 再生中なら何もしない
    } else {
        stopBgm();
        stopSe();
    }
    SendMessageW(hwnd, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    // 対戦中に届いた更新の通知は、対戦を出た画面で出す。
    if (next != Screen::Battle && app.updateOffer) PostMessageW(hwnd, kMsgUpdateAvailable, 0, 0);
}

// 決着したら、結果を戦績へ 1 回だけ足して保存する（途中でやめた対戦は決着しないので記録されない）。
void recordFinishedBattle(App& app) {
    const int winner = app.battle.winner();
    if (winner == -1 || app.resultRecorded) return;
    app.resultRecorded = true;
    app.replay.finish(winner, app.battle.tickCount());
    SYSTEMTIME st;
    GetLocalTime(&st);
    char when[32] = {};
    wsprintfA(when, "%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    MatchRecord r;
    r.when = when;
    r.players = app.config.playersPerTeam;
    r.online = app.online != nullptr;
    r.cpuLevel = r.online ? 0 : app.setup.enemyAi;
    r.result = recordResultFor(winner, app.humanTeam);
    r.seconds = app.battle.elapsedSeconds();
    addRecord(app.records, r);
    writeRecordFile(serializeRecords(app.records));
}

// 対戦を始める共通の後半（app.config と app.battle・app.ai・app.online は設定済み）。
void enterBattle(HWND hwnd, App& app) {
    app.humanTeam = app.replayPlayer ? app.replayData.humanTeam : (app.online ? app.online->myTeam : kHumanTeam);
    app.resultRecorded = false;
    app.endDialogShown = false;
    app.replaySaved = false;
    app.replay = ReplayRecorder();
    app.replay.begin(app.config, app.setup, app.online != nullptr, app.humanTeam, kVersionString);
    app.replayNextCheck = kReplayCheckTicks;
    app.log = LogBoard();
    app.logWatcher = std::make_unique<BattleLogWatcher>(app.humanTeam, true);
    app.cam.flipped = app.humanTeam == 1;  // 参加者（team 1）の画面は 180 度回して、自分の陣地を手前（下）に見せる
    app.laserOn.clear();
    app.laserSeen.clear();
    app.lastSquadronId = -1;
    app.launchedSquadId = -1;
    app.launchCount = 1;
    app.wantSquadWindow = false;
    app.lockMain = false;
    app.effects.clear();
    selectFleet(app, nextPlayerFleetId(app.battle, app.humanTeam, kHumanPlayer, -1));
    app.cam.mapW = app.battle.mapW();
    app.cam.mapH = app.battle.mapH();
    app.cam.center = Vec2{app.cam.mapW / 2.0, app.cam.mapH / 2.0};
    app.cam.zoom = kDefaultZoom;
    showScreen(hwnd, app, Screen::Battle);
    app.battle.takeEvents();  // 開始時に溜まったイベントは捨てる
    syncCamera(app);
    centerOnSelected(app);
}

void startBattle(HWND hwnd, App& app) {
    app.online.reset();
    app.config = toBattleConfig(app.setup);
    app.config.tune = activeTune(app);
    app.battle = Battle(app.config);
    app.ai = std::make_unique<AiRunner>(app.setup);
    enterBattle(hwnd, app);
}

// ONLINE 対戦を始める（出撃準備で握手が終わったあと。設定は握手で決まった config を使い、CPU は動かさない）。
void startOnlineBattle(HWND hwnd, App& app) {
    if (!app.online || !app.online->handshake || !app.online->handshake->done() || !app.online->link) return;
    app.config = app.online->handshake->config();
    app.battle = Battle(app.config);
    app.ai.reset();
    app.onlineTickDebt = 0;
    app.onlineKnownFleets = app.battle.fleets().size();
    app.online->myTeam = app.online->handshake->myTeam();
    {
        // 両チームの名前（自分の名前は設定から。相手の名前は握手で受け取ったもの。長さや文字は丸める）
        const int mine = app.online->myTeam, theirs = 1 - mine;
        const PlayerNames& peer = app.online->handshake->peerNames();
        app.onlineNames = TeamNames();
        app.onlineNames.fleet[mine] = clampFleetName(app.settings.fleetName);
        app.onlineNames.army[mine] = clampArmyName(app.settings.armyName);
        app.onlineNames.fleet[theirs] = clampFleetName(peer.fleetName);
        app.onlineNames.army[theirs] = clampArmyName(peer.armyName);
    }
    app.online->session = std::make_unique<LockstepSession>(app.battle, app.online->myTeam, *app.online->link);
    enterBattle(hwnd, app);
}

// ONLINE の再戦: 両者の希望が揃ったあと、握手をやり直さずに、同じ編成で新しい対戦を始める。
void startOnlineRematch(HWND hwnd, App& app) {
    if (!app.online || !app.online->handshake || !app.online->handshake->done() || !app.online->link) return;
    app.config = app.online->handshake->config();
    app.battle = Battle(app.config);
    app.ai.reset();
    app.onlineTickDebt = 0;
    app.onlineKnownFleets = app.battle.fleets().size();
    // 新しいセッションを作る（古いセッションはここで捨てる。相手の新しい対戦の操作は、通信路に残っていて、新しいセッションが読む）
    app.online->session = std::make_unique<LockstepSession>(app.battle, app.online->myTeam, *app.online->link);
    enterBattle(hwnd, app);
}

// リプレイを保存して、状況の文を返す（成功で ok を true）。
std::wstring saveReplayFile(App& app, bool& ok) {
    ok = false;
    if (app.replay.tainted()) return L"チートや調整値を使った対戦は、リプレイを保存できません";
    if (app.replaySaved) return L"保存ずみです";
    ReplayData d = app.replay.data();
    if (app.online && app.online->session) d.ops = app.online->session->history();  // ONLINE は、通信で交換した両者の命令がそのまま入る
    SYSTEMTIME st;
    GetLocalTime(&st);
    char base[64] = {};
    wsprintfA(base, "%04d-%02d-%02d_%02d%02d_%dv%d_%s", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, app.config.playersPerTeam,
              app.config.playersPerTeam, app.online ? "ONLINE" : "OFFLINE");
    std::wstring name, error;
    if (!writeReplayFile(base, serializeReplay(d), name, error)) return L"保存できませんでした: " + error;
    app.replaySaved = true;
    ok = true;
    return L"保存しました: replays\\" + name;
}

// 終戦のウィンドウを出して、選ばれたことをする（タイトルへ・再戦。閉じただけなら何もしない）。
void openEndDialog(HWND hwnd, App& app) {
    EndDialogInfo info;
    info.winner = app.battle.winner();
    info.humanTeam = app.humanTeam;
    info.seconds = app.battle.elapsedSeconds();
    info.players = app.config.playersPerTeam;
    info.online = app.online != nullptr;
    info.bigFont = app.bigFont;
    info.canSave = !app.replay.tainted() && !app.replaySaved;
    info.status = app.replay.tainted() ? L"チートや調整値を使った対戦は、リプレイを保存できません" : L"";
    info.onSave = [&app](bool& ok) { return saveReplayFile(app, ok); };
    if (app.online && app.online->session) {
        LockstepSession* session = app.online->session.get();
        LinkTransport* link = app.online->link.get();
        info.canRematch = !session->peerLeft() && link->alive();
        info.onRematchClick = [session]() { session->sendRematch(); };
        info.poll = [&app, session, link]() {
            EndDialogInfo::Live live;
            if (session->peerLeft() || !link->alive() || link->idleMs() > 10000) {
                live.canRematch = false;
                live.status = session->peerLeft() ? L"相手がタイトルへ戻りました" : L"相手との接続が切れました";
            } else if (session->iWantRematch() && session->peerWantsRematch()) {
                live.ready = true;
            } else if (session->iWantRematch()) {
                live.status = L"相手の返事を待っています…";
            } else if (session->peerWantsRematch()) {
                live.status = L"相手が再戦を希望しています";
            }
            if (live.status.empty() && app.replaySaved) live.status = L"リプレイを保存しました";
            return live;
        };
    }
    app.endDialogOpen = true;
    const EndChoice c = showEndDialog(hwnd, info);
    app.endDialogOpen = false;
    if (app.screen != Screen::Battle) return;
    if (c == EndChoice::Title) {
        if (app.online && app.online->session) app.online->session->sendLeave();  // 相手に、タイトルへ戻ることを知らせる
        showScreen(hwnd, app, Screen::Title);
    } else if (c == EndChoice::Rematch) {
        if (app.online)
            startOnlineRematch(hwnd, app);
        else
            startBattle(hwnd, app);  // 同じ出撃設定で再戦
    }
}

// ONLINE: 2 ターンあとに出た自分の分隊を、OFFLINE の発艦と同じように選択する（最新が主選択、残りは同時操作）。
void selectNewOnlineSquads(App& app) {
    const std::vector<Fleet>& fs = app.battle.fleets();
    std::vector<int> launched;
    for (size_t i = app.onlineKnownFleets; i < fs.size(); ++i)
        if (fs[i].team == app.humanTeam && fs[i].player == kHumanPlayer && !isFlagship(fs[i].index))
            launched.push_back(static_cast<int>(i));
    app.onlineKnownFleets = fs.size();
    if (launched.empty()) return;
    const int main = launched.back();
    selectFleet(app, main);
    for (int id : launched)
        if (id != main) app.group.push_back(id);
    app.launchedSquadId = main;
}

// ONLINE 中の 1 回のタイマー（1 tick 分）。kTurnTicks（2）tick たまるごとに 1 ターン進める（相手の操作が届くまでは待つ）。
// 切断・ずれ・通信の異常でタイトルへ戻したら false。
bool stepOnline(HWND hwnd, App& app) {
    LockstepSession& s = *app.online->session;
    app.onlineTickDebt = std::min(app.onlineTickDebt + 1, kTurnTicks * 6);
    while (app.onlineTickDebt >= kTurnTicks) {
        if (app.battle.winner() == -1 && !s.waiting()) autoFireHuman(app);  // 1 ターンに 1 回、レーザーの操作を予約する
        if (s.update(1) == 0) break;
        app.onlineTickDebt -= kTurnTicks;
    }
    selectNewOnlineSquads(app);
    // 通信が止まったかどうかは、「最後に相手から何かが届いてからの時間」で見る（10 秒たったら終える。0.5 秒たつと左上に「通信待ち」）
    if (app.battle.winner() == -1) {
        const wchar_t* msg = nullptr;
        if (s.desynced())
            msg = L"相手との同期がずれました。対戦を終了します";
        else if (s.failed())
            msg = L"通信の内容が正しくありません。対戦を終了します";
        else if (!app.online->link->alive() && s.waiting())
            msg = L"相手との接続が切れました。対戦を終了します";
        else if (app.online->link->idleMs() > 10000)
            msg = L"相手からの応答が10秒ありません。対戦を終了します";
        if (msg) {
            showScreen(hwnd, app, Screen::Title);  // ここで通信（app.online）は破棄される
            MessageBoxW(hwnd, msg, kTitle, MB_OK | MB_ICONINFORMATION);
            return false;
        }
    }
    return true;
}

void saveGame(HWND hwnd, const App& app) {
    if (app.online) {
        MessageBoxW(hwnd, L"ONLINE 対戦中は保存できません", kTitle, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (app.screen != Screen::Battle) {
        MessageBoxW(hwnd, L"対戦中のみ保存できます", kTitle, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (saveFileExists() &&
        MessageBoxW(hwnd, L"既にセーブデータがあります。上書きしますか？", kTitle, MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;
    SaveData d;
    d.setup = app.setup;
    d.battle = app.battle.snapshot();
    d.selectedFleetId = app.selected;
    d.lastSquadronId = app.lastSquadronId;
    d.cameraCenter = app.cam.center;
    d.cameraLocked = app.lockMain;
    if (writeSaveFile(serializeSave(d)))
        MessageBoxW(hwnd, L"セーブしました", kTitle, MB_OK | MB_ICONINFORMATION);
    else
        MessageBoxW(hwnd, L"セーブデータを書き込めませんでした", kTitle, MB_OK | MB_ICONERROR);
}

// fromTitle: タイトルの LOAD から呼ぶとき true（確認文が変わる）。
void loadGame(HWND hwnd, App& app, bool fromTitle = false) {
    if (app.online) {
        MessageBoxW(hwnd, L"ONLINE 対戦中は読み込めません", kTitle, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!saveFileExists()) {
        MessageBoxW(hwnd, L"セーブデータがありません", kTitle, MB_OK | MB_ICONINFORMATION);
        return;
    }
    const wchar_t* ask = fromTitle ? L"セーブデータを読み込んで対戦を始めますか？"
                                   : L"セーブデータを読み込んで対戦を再開しますか？（今の画面の内容は失われます）";
    if (MessageBoxW(hwnd, ask, kTitle, MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;
    std::string text;
    if (!readSaveFile(text)) {
        MessageBoxW(hwnd, L"セーブデータを読み込めませんでした", kTitle, MB_OK | MB_ICONERROR);
        return;
    }
    SaveData d;
    std::string error;
    Battle restored{BattleConfig()};
    const bool parsed = parseSave(text, d, &error);
    if (parsed) d.battle.config.tune = activeTune(app);  // 調整値は SAVE に入れない。読み込んだ戦闘は今の設定の値で動く
    if (!parsed || !Battle::fromSnapshot(d.battle, restored)) {
        std::wstring msg = L"セーブデータが壊れているため読み込めませんでした。\n" + widen(error);
        MessageBoxW(hwnd, msg.c_str(), kTitle, MB_OK | MB_ICONERROR);
        return;
    }
    app.setup = d.setup;
    app.config = d.battle.config;
    app.battle = restored;
    app.resultRecorded = app.battle.winner() != -1;  // 決着済みのセーブを読んでも、戦績は増やさない
    app.endDialogShown = app.battle.winner() != -1;  // 同じく、終戦のウィンドウは自動では出さない（画面のクリックで開ける）
    app.replaySaved = false;
    app.replay = ReplayRecorder();
    app.replay.begin(app.config, app.setup, false, app.humanTeam, kVersionString);
    app.replay.markTainted();  // 途中から読み込んだ対戦は、最初からの記録が無いので、リプレイを保存できない
    app.replayNextCheck = app.battle.tickCount() + kReplayCheckTicks;
    app.log = LogBoard();
    app.logWatcher = std::make_unique<BattleLogWatcher>(app.humanTeam, false);  // 読み込んだ戦闘に「開戦」は出さない
    app.laserOn.clear();
    app.laserSeen.clear();
    app.ai = std::make_unique<AiRunner>(app.setup);
    app.selected = d.selectedFleetId;
    app.lastSquadronId = d.lastSquadronId;
    app.launchedSquadId = -1;
    app.launchCount = 1;
    app.wantSquadWindow = false;
    app.lockMain = d.cameraLocked;
    app.effects.clear();
    app.cam.mapW = app.battle.mapW();
    app.cam.mapH = app.battle.mapH();
    app.cam.center = d.cameraCenter;
    showScreen(hwnd, app, Screen::Battle);
    syncCamera(app);
    fixSelection(app);
}

// リプレイの再生で、ログ・選択・視点を作り直す（視界の切り替え・移動のあと）。
void resetReplayView(App& app) {
    const int own = app.replayData.humanTeam;
    app.humanTeam = app.replayView == 1 ? 1 - own : own;
    app.cam.flipped = app.humanTeam == 1;
    app.scan = app.replayView == 2;  // 全体: 両軍が見える
    app.log = LogBoard();
    app.logWatcher = std::make_unique<BattleLogWatcher>(app.humanTeam, true);
    app.effects.clear();
    app.laserOn.clear();
    app.lockIds.clear();
    app.battle.takeEvents();
    selectFleet(app, nextPlayerFleetId(app.battle, app.humanTeam, kHumanPlayer, -1));
    centerOnSelected(app);
}

// リプレイを再生する（data は再生できる記録。対戦中・タイトルのどちらからでも）。
void startReplay(HWND hwnd, App& app, const ReplayData& data) {
    app.online.reset();
    app.ai.reset();
    app.replayPlayer.reset();
    app.replayData = data;
    app.config = data.config;
    app.replayPlayer = std::make_unique<ReplayPlayer>(app.replayData, app.battle);
    app.replaySpeed = 1;
    app.replayView = 0;
    enterBattle(hwnd, app);
    app.resultRecorded = true;  // 戦績・リプレイの保存・終戦のウィンドウは出さない
    app.endDialogShown = true;
    app.replayNextCheck = INT_MAX;
    app.paused = false;
}

// 再生位置を tick へ動かす（戻るときは最初から高速で動かし直す）。
void seekReplay(App& app, int tick) {
    if (!app.replayPlayer) return;
    app.replayPlayer->seekTo(tick);
    app.paused = app.replayPlayer->atEnd() ? true : app.paused;
    app.log = LogBoard();
    app.logWatcher = std::make_unique<BattleLogWatcher>(app.humanTeam, true);
    app.effects.clear();
    app.battle.takeEvents();
    fixSelection(app);
}

void onReplayKey(HWND hwnd, App& app, WPARAM key, LPARAM lp) {
    const bool repeat = (lp & (1 << 30)) != 0;
    ReplayPlayer& rp = *app.replayPlayer;
    const int sec = kTicksPerSec;
    if (key == VK_ESCAPE) {
        if (!repeat) showScreen(hwnd, app, Screen::Title);
        return;
    }
    if (key == VK_SPACE && !repeat) {
        if (rp.atEnd()) {
            seekReplay(app, 0);  // 終わりで Space: 最初から見直す
            app.paused = false;
        } else {
            app.paused = !app.paused;
        }
    } else if (key >= '1' && key <= '4') {
        app.replaySpeed = 1 << (key - '1');
    } else if (key == 'J') {
        seekReplay(app, rp.tick() - 10 * sec);
    } else if (key == 'L') {
        seekReplay(app, rp.tick() + 10 * sec);
    } else if (key == 'V' && !repeat) {
        app.replayView = (app.replayView + 1) % 3;
        resetReplayView(app);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void onReplayClick(HWND hwnd, App& app, int px, int py) {
    const Layout lay = battleLayout(app);
    const int w = static_cast<int>(lay.map.right - lay.map.left);
    const int h = static_cast<int>(lay.map.bottom - lay.map.top);
    const RECT bar = replayBarRect(w, h);
    const int x = px - lay.map.left;
    const int y = py - lay.map.top;
    if (x >= bar.left && x <= bar.right && y >= bar.top - 6 && y <= bar.bottom + 6) {
        const double ratio = static_cast<double>(x - bar.left) / std::max(1, static_cast<int>(bar.right - bar.left));
        seekReplay(app, static_cast<int>(ratio * app.replayPlayer->totalTicks()));
    } else if (inRect(lay.minimap, px, py)) {
        app.lockMain = false;
        app.cam.center = minimapPoint(app, lay, px, py);  // ミニマップのクリックで、その場所へ視点を移す
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void onCommand(HWND hwnd, App& app, WPARAM wp) {
    int id = static_cast<int>(LOWORD(wp));
    switch (id) {
        case kMenuExit:
        case kIdExit:
            PostMessageW(hwnd, WM_CLOSE, 0, 0);  // 終了確認は WM_CLOSE で出す
            return;
        case kMenuTitle:
            if (app.screen == Screen::Battle && !app.replayPlayer) {
                int r = MessageBoxW(hwnd, L"対戦を中断してタイトルへ戻りますか？", kTitle,
                                    MB_OKCANCEL | MB_ICONQUESTION);
                if (r != IDOK) return;
            }
            if (app.screen != Screen::Title) showScreen(hwnd, app, Screen::Title);
            return;
        case kMenuRestart:
            if (app.replayPlayer) return;  // リプレイの再生中はやり直せない
            if (app.online) {
                MessageBoxW(hwnd, L"ONLINE 対戦中はやり直せません", kTitle, MB_OK | MB_ICONINFORMATION);
                return;
            }
            if (app.screen == Screen::Battle &&
                MessageBoxW(hwnd, L"最初からやり直しますか？", kTitle, MB_YESNO | MB_ICONQUESTION) == IDYES)
                startBattle(hwnd, app);
            return;
        case kMenuSettings:
            showSettingsDialog(hwnd, app.settings);
            applyBattleSettings(app);
            setBgmVolume(effectiveVolumePercent(app.settings.masterVolume, app.settings.bgmVolume));
            // 閉じたあとはタイトルのボタンごと描き直す
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            return;
#ifdef TDOS_DEV_FEATURES
        case kMenuDev:
            showDevDialog(hwnd, app.settings, [&app](const WeaponTuning& t) {
                // 対戦中は、動かした調整値をすぐ戦闘へ反映する（開発版は常に開発モード）（ロック数は activeTune 経由で settings.tune を読む）
                if (app.screen != Screen::Battle || app.online || app.replayPlayer) return;
                app.settings.tune = t;
                app.config.tune = t;
                app.battle.setTune(t);
                app.replay.markTainted();  // 調整値を途中で変えた対戦は、リプレイを保存できない
            });
            applyBattleSettings(app);
            // フィルターの設定が変わっていても映るように、タイトルのボタンごと描き直す
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            return;
#endif
        case kMenuDisplay:
            windowSettings(hwnd, app);
            return;
        case kMenuSave:
            if (app.replayPlayer) return;
            saveGame(hwnd, app);
            return;
        case kMenuLoad:
            if (app.replayPlayer) return;
            loadGame(hwnd, app);
            return;
        case kMenuRecord:
            showRecordDialog(hwnd, app.records);
            return;
        case kMenuReplay: {
            if (app.screen == Screen::Battle && !app.replayPlayer && app.battle.winner() == -1 &&
                MessageBoxW(hwnd, L"対戦を中断してリプレイを見ますか？", kTitle, MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
                return;
            ReplayData chosen;
            if (!showReplayListDialog(hwnd, chosen)) return;
            if (app.online && app.online->session) app.online->session->sendLeave();  // ONLINE の対戦（終戦後）から見に行くときは、相手へ離れることを伝える
            startReplay(hwnd, app, chosen);
            return;
        }
        case kMenuDiscord:
            ShellExecuteW(hwnd, L"open", widen(kDiscordUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);  // 外部のブラウザで招待ページを開く
            return;
        case kMenuAbout: {
            std::wstring t = widen(kGameTitle) + L"\nバージョン " + widen(kVersionString) +
                             L"\n\n非公式のファンメイド作品です";
            MessageBoxW(hwnd, t.c_str(), kTitle, MB_OK | MB_ICONINFORMATION);
            return;
        }
        case kIdStart:
            // 出撃準備はタイトルの上にモーダルのダイアログで出す。「出撃」で対戦開始
            if (app.screen == Screen::Title) {
                const SetupResult r = showSetupDialog(hwnd, app);
                if (r == SetupResult::Offline) startBattle(hwnd, app);
                if (r == SetupResult::Online) startOnlineBattle(hwnd, app);
            }
            return;
        case kIdLoad:
            if (app.screen == Screen::Title) loadGame(hwnd, app, true);
            return;
        default:
            break;
    }
}

#ifdef TDOS_DEV_FEATURES
// 開発版だけ: 1 枚の描画（フィルター込み）にかかった時間と、前の描画からの間隔を左下の隅に出す。
void drawFrameTime(HDC dc, const App& app, double drawMs, double startMs) {
    static double lastStartMs = 0.0;
    const double interval = startMs - lastStartMs;
    lastStartMs = startMs;
    wchar_t buf[64] = {};
    wsprintfW(buf, L"draw %d ms / interval %d ms", static_cast<int>(drawMs + 0.5),
              static_cast<int>(std::min(interval, 9999.0) + 0.5));
    HGDIOBJ oldFont = SelectObject(dc, app.smallFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(160, 160, 160));
    TextOutW(dc, 2, kGameScreenHeight - 13, buf, lstrlenW(buf));
    SelectObject(dc, oldFont);
}
#endif

void onPaint(HWND hwnd, App& app) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    const int w = kGameScreenWidth;
    const int h = kGameScreenHeight;
    // 同じ大きさのバッファに描いて、まとめて転送する。
    HDC mem = CreateCompatibleDC(dc);
    // 戦闘画面は、画素を直接処理できる DIB セクションに描く（毎フレーム作り直さず使い回す）。
    static HBITMAP battleBmp = nullptr;
    static void* battleBits = nullptr;
    static int battleW = 0, battleH = 0;
    HBITMAP bmp = nullptr;
    bool ownBmp = true;
    if (app.screen == Screen::Battle) {
        if (!battleBmp || battleW != w || battleH != h) {
            if (battleBmp) DeleteObject(battleBmp);
            battleBmp = createDibSection32(dc, w, h, &battleBits);
            battleW = w;
            battleH = h;
        }
        if (battleBmp) {
            bmp = battleBmp;
            ownBmp = false;
        }
    }
    if (!bmp) bmp = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);
    if (app.screen == Screen::Battle) {
#ifdef TDOS_DEV_FEATURES
        const double start = nowMs();
#endif
        // 描く間だけ視点の中心を画面のピクセルにそろえる（マス目と艦隊の 1px のぶれを防ぐ）
        const Vec2 center = app.cam.center;
        app.cam.center = Vec2{std::round(center.x * app.cam.zoom) / app.cam.zoom,
                              std::round(center.y * app.cam.zoom) / app.cam.zoom};
        renderBattle(mem, app, battleLayout(app), w, h);
        app.cam.center = center;
        if (!ownBmp && app.settings.battleFilter.enabled) {
            GdiFlush();  // GDI の描画を終わらせてから、画素を直接処理する
            applyBattleFilter(static_cast<unsigned int*>(battleBits), w, h, app.settings.battleFilter);
        }
#ifdef TDOS_DEV_FEATURES
        drawFrameTime(mem, app, nowMs() - start, start);
#endif
    } else {
        RECT all = {0, 0, w, h};
        FillRect(mem, &all, GetSysColorBrush(COLOR_BTNFACE));
        if (app.screen == Screen::Title) drawTitle(mem, app, w, h);
    }
    BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    if (ownBmp) DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    App* app = appOf(hwnd);
    switch (msg) {
        case WM_CREATE: {
            const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            App* a = static_cast<App*>(cs->lpCreateParams);
            a->font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                  DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
            a->midFont = CreateFontW(24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                     DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
            a->smallFont = CreateFontW(12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                       DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
            a->bigFont = CreateFontW(48, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                     DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
            a->panelFont = CreateFontW(13, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Black");
            makeStatusFonts(hwnd, *a);
            a->headerFont = CreateFontW(-22, 8, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Black");
            a->commandInnerW = measureCommandInnerW(hwnd, a->panelFont, a->headerFont);
            showScreen(hwnd, *a, Screen::Title);
            SetTimer(hwnd, kTimerId, kTimerMs, nullptr);
            SetTimer(hwnd, kPanTimerId, kPanTimerMs, nullptr);
            return 0;
        }
        case WM_ACTIVATEAPP:
            if (app) onActivateApp(hwnd, *app, wp != FALSE);
            return 0;
        case WM_TIMER:
            if (app && wp == kTimerId && app->screen == Screen::Battle) {
                if (!app->paused) {
                    pruneGroup(*app);
                    if (app->battle.winner() == -1 && app->dragMove) dragMoveToCursor(hwnd, *app);
                    std::vector<BattleEvent> events;
                    if (app->replayPlayer) {
                        // リプレイの再生: 速度の分だけ記録を進める（命令・CPU・通信は記録から。決着か記録の終わりで一時停止にする）
                        for (int i = 0; i < app->replaySpeed; ++i) {
                            if (!app->replayPlayer->step()) {
                                app->paused = true;
                                break;
                            }
                            const std::vector<BattleEvent> ev = app->battle.takeEvents();
                            events.insert(events.end(), ev.begin(), ev.end());
                        }
                    } else if (app->online && app->online->session) {
                        if (!stepOnline(hwnd, *app)) return 0;  // 切断などでタイトルへ戻った
                    } else {
                        if (app->battle.winner() == -1) {
                            autoFireHuman(*app);  // レーザー ON の艦隊だけが撃つ（CPU の AI は ai->update が常時攻撃）
                            const std::set<int> controlled = humanControlledPlayers(*app);
                            app->replay.setControl(app->battle.tickCount(), std::vector<int>(controlled.begin(), controlled.end()));
                            if (app->ai) app->ai->update(app->battle, controlled);
                        }
                        app->battle.tick();
                    }
                    if (!app->replayPlayer) events = app->battle.takeEvents();
                    if (app->logWatcher)
                        for (const LogLine& line : app->logWatcher->update(app->battle, events)) app->log.add(line);
                    if (app->online && app->online->session) {
                        const std::string& theirName = app->onlineNames.fleet[1 - app->humanTeam];
                        for (const std::string& body : app->online->session->takeChat())
                            app->log.add(makeChatLine(app->battle.tickCount(), theirName, app->settings.chatFilter ? maskBadWords(body) : body, true));  // 相手の発言は、設定が ON なら不適切な言葉を * で隠して赤で出す
                    }
                    for (const BattleEvent& e : events) {
                        // 目標が視界から外れた艦隊のレーザーは OFF にする
                        if (e.type == BattleEventType::BeamLost && e.team == app->humanTeam && e.fleetId >= 0 &&
                            e.fleetId < static_cast<int>(app->laserOn.size()) && laserAutoOffAllowed(app->laserOn[static_cast<size_t>(e.fleetId)]))
                            app->laserOn[static_cast<size_t>(e.fleetId)] = 0;
                    }
                    int seKinds[kSoundKinds];  // 種類ごとの実際の大きさ（マスター × SE × 種類）
                    for (int k = 0; k < kSoundKinds; ++k)
                        seKinds[k] = effectiveSeKindPercent(app->settings.masterVolume, app->settings.seVolume, app->settings.seKindVolume[k]);
                    bool beam = false;
                    for (const Fleet& f : app->battle.fleets())
                        if (app->battle.winner() == -1 && f.alive && f.beamTarget >= 0) beam = true;
#ifdef TDOS_DEV_FEATURES
                    const Settings& soundSource = app->settings;
#else
                    static const Settings soundSource = defaultSettings();  // 開発機能の無い版は既定の調整
#endif
                    setBeamSound(beam, seKinds[1], soundSource.sound[1]);
                    if (!(app->replayPlayer && app->replaySpeed >= 4)) playBattleSounds(events, seKinds, soundSource.sound);  // 速い再生では効果音を鳴らさない
                    for (DestroyEffect& fx : app->effects) ++fx.age;
                    app->effects.erase(std::remove_if(app->effects.begin(), app->effects.end(),
                                                      [](const DestroyEffect& fx) { return fx.age >= destroyEffectTicks(fx.flagship); }),
                                       app->effects.end());
                    for (const BattleEvent& e : events) {
                        if (e.type == BattleEventType::MissileIntercepted) {
                            // 迎撃されたミサイルの位置に、小さな撃破エフェクト（味方の視界内、SCAN 中は全部）
                            const Fleet& shield = app->battle.fleets()[static_cast<size_t>(e.fleetId)];
                            if (shield.team == app->humanTeam || e.team == app->humanTeam || app->scan || app->battle.isPointVisible(app->humanTeam, e.pos))
                                app->effects.push_back(DestroyEffect{e.pos, 0, false, true});
                            continue;
                        }
                        if (e.type != BattleEventType::Destroyed) continue;
                        // 味方の撃破と、味方の視界内（SCAN 中は全部）の敵の撃破を見せる
                        const Fleet& f = app->battle.fleets()[static_cast<size_t>(e.fleetId)];
                        if (f.team == app->humanTeam || app->scan || app->battle.isPointVisible(app->humanTeam, f.pos))
                            app->effects.push_back(DestroyEffect{f.pos, 0, isFlagship(f.index)});
                    }
                    fixSelection(*app);
                    pruneGroup(*app);
                    fixTarget(*app);
                    if (app->battle.winner() == -1 && app->battle.tickCount() >= app->replayNextCheck) {
                        app->replay.addCheck(app->battle.tickCount(), battleChecksum(app->battle));  // 再生で確かめるための印
                        app->replayNextCheck += kReplayCheckTicks;
                    }
                    recordFinishedBattle(*app);
                    // ONLINE: 終戦のウィンドウを閉じていても、両者の再戦の希望が揃ったら始める
                    if (app->battle.winner() != -1 && app->online && app->online->session && !app->endDialogOpen &&
                        app->online->session->iWantRematch() && app->online->session->peerWantsRematch())
                        PostMessageW(hwnd, kMsgOnlineRematch, 0, 0);
                    if (app->battle.winner() != -1 && !app->endDialogShown) {
                        app->endDialogShown = true;
                        PostMessageW(hwnd, kMsgBattleEnded, 0, 0);
                    }
                } else {
                    setBeamSound(false, 0, SoundTune{});
                }
                followLocked(*app);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (app && wp == kTimerId && app->screen == Screen::Title) {
                updateTitleHover(hwnd, *app);
            } else if (app && wp == kPanTimerId && app->screen == Screen::Battle) {
                panByInput(hwnd, *app);
            }
            return 0;
        case WM_DRAWITEM:
            if (app && lp && reinterpret_cast<const DRAWITEMSTRUCT*>(lp)->CtlType == ODT_BUTTON) {
                drawTitleButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp), *app);
                return TRUE;
            }
            break;
        case WM_ERASEBKGND:
            if (app) return 1;  // 全面を WM_PAINT で塗る
            break;
        case WM_PAINT:
            if (app) {
                onPaint(hwnd, *app);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            if (app && app->screen == Screen::Battle && app->replayPlayer) {
                onReplayClick(hwnd, *app, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                return 0;
            }
            if (app && app->screen == Screen::Battle && app->battle.winner() != -1) {
                openEndDialog(hwnd, *app);  // 終了後のクリック: 終戦のウィンドウを開き直す
                return 0;
            }
            if (app && app->screen == Screen::Battle) {
                const Layout lay = battleLayout(*app);
                const int px = GET_X_LPARAM(lp);
                const int py = GET_Y_LPARAM(lp);
                int pressed = -1;  // 押し込み表示の対象（LASER / MISSILE / DEPLOY / CHANGE）
                if (!app->paused && !app->warpPending) {
                    const RECT* bs[4] = {&lay.laserButton, &lay.torpidButton, &lay.deployButton, &lay.changeButton};
                    for (int i = 0; i < 4; ++i)
                        if (inRect(*bs[i], px, py)) pressed = i;
                    if (pressed == 1 && missileButtonDisabled(*app)) pressed = -1;  // 無効のボタンはくぼまない
                }
                bool drag = onLeftClick(*app, lay, px, py);
                if (app->wantSquadWindow) openSquadWindow(hwnd, *app);
                if (pressed >= 0 && (GetKeyState(VK_LBUTTON) & 0x8000) != 0) {
                    app->pressedButton = pressed;  // 動作は押した瞬間に 1 回済み。離すまでくぼんだ表示
                    SetCapture(hwnd);
                }
                if (drag) {
                    app->dragMove = true;
                    SetCapture(hwnd);  // ウィンドウの外へ出ても追従する
                }
                if (app->wayHeld >= 0) SetCapture(hwnd);  // 離すまで視点を動かし続ける
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (app && app->dragMove && !app->paused && app->battle.winner() == -1) {
                const Layout lay = battleLayout(*app);
                if (app->dragOnMinimap)
                    orderMove(*app, minimapPoint(*app, lay, GET_X_LPARAM(lp), GET_Y_LPARAM(lp)));
                else
                    orderMove(*app, screenToWorld(app->cam, mapPoint(lay, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))));
            }
            return 0;
        case WM_LBUTTONUP:
            if (app && (app->dragMove || app->pressedButton >= 0 || app->wayHeld >= 0)) {
                if (app->dragMove) releaseAfterOrder(*app);  // 移動地点の指定が終わったら、発艦直後の分隊は親の艦隊へ戻す
                clearMouseState(*app);
                if (GetCapture() == hwnd) ReleaseCapture();
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (app) clearMouseState(*app);
            return 0;
        case WM_MOUSEWHEEL:
            if (app && app->screen == Screen::Battle) {
                const int notches = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
                if (notches != 0 && (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) != 0) {
                    if (app->replayPlayer) return 0;  // 再生中は速度の命令を出さない
                    // Shift+ホイール: 操作中の艦隊（分隊なら親）の速度を上下する
                    const int id = parentFleetId(app->battle, app->selected);
                    if (id >= 0 && !app->paused && app->battle.winner() == -1) {
                        const int now = app->battle.fleets()[static_cast<size_t>(id)].speedLevel;
                        setSpeed(*app, std::max(kMinSpeed, std::min(kMaxSpeed, now + notches)));
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                } else if (notches != 0) {  // ホイールだけ: 拡大・縮小
                    // ホイールのメッセージのカーソル位置は画面座標。クライアント座標からマップ内の座標にする。
                    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                    ScreenToClient(hwnd, &pt);
                    const Layout lay = battleLayout(*app);
                    zoomCamera(app->cam, notches, mapPoint(lay, pt.x, pt.y));
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        case WM_CHAR:
            if (app && app->screen == Screen::Battle && app->battle.winner() == -1 && !app->replayPlayer) {
                const char c = wp < 128 ? static_cast<char>(wp) : '?';
                if (app->cheatBuf.push(c)) openCheatWindow(hwnd, *app);
            }
            return 0;
        case kMsgOnlineRematch:
            if (app && app->screen == Screen::Battle && app->battle.winner() != -1 && app->online && app->online->session &&
                app->online->session->iWantRematch() && app->online->session->peerWantsRematch())
                startOnlineRematch(hwnd, *app);
            return 0;
        case kMsgBattleEnded:
            if (app && app->chatOpen) {  // チャット窓を開いている間に決着した: 先にチャット窓を閉じて、そのあとで終戦のウィンドウを出す
                closeChatWindow();
                PostMessageW(hwnd, kMsgBattleEnded, 0, 0);
                return 0;
            }
            if (app && app->screen == Screen::Battle && app->battle.winner() != -1) openEndDialog(hwnd, *app);
            return 0;
        case kMsgUpdateAvailable:
            if (app) {
                if (app->screen == Screen::Battle || app->cheatOpen) {
                    app->updateOffer = true;  // 対戦中は邪魔をしない
                } else {
                    app->updateOffer = false;
                    offerUpdate(hwnd, hwnd);
                }
            }
            return 0;
        case kMsgUpdateQuit:
            if (app) app->skipCloseConfirm = true;  // 更新後の再起動では終了確認を出さない
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        case WM_CLOSE:
            if (app && !app->skipCloseConfirm &&
                MessageBoxW(hwnd, L"ゲームを終了しますか？", kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES)
                return 0;
            DestroyWindow(hwnd);
            return 0;
        case WM_RBUTTONDOWN:
            if (app && app->replayPlayer) return 0;  // 再生中は命令を出さない
            if (app && app->screen == Screen::Battle && app->battle.winner() != -1) {
                openEndDialog(hwnd, *app);  // 終了後のクリック: 終戦のウィンドウを開き直す
                return 0;
            }
            if (app && app->screen == Screen::Battle && !app->paused) {
                cannon(*app, shiftHeld());  // 右クリックはレーザーの切り替え、Shift + 右クリックは固定（段階 124）
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;  // （CONDITION の右クリックによるグループ追加は廃止）
        case WM_KEYDOWN:
            if (app && app->screen == Screen::Battle && app->replayPlayer) {
                onReplayKey(hwnd, *app, wp, lp);
                return 0;
            }
            if (app && app->screen == Screen::Battle) {
                onKey(hwnd, *app, wp, lp);
                if (app->wantSquadWindow) openSquadWindow(hwnd, *app);
            }
            return 0;
        case WM_COMMAND:
            if (app) {
                onCommand(hwnd, *app, wp);
                return 0;
            }
            break;
        case WM_DESTROY:
            KillTimer(hwnd, kTimerId);
            KillTimer(hwnd, kPanTimerId);
            stopBgm();
            stopSe();
            if (app) {
                saveSettings(app->settings);
                if (app->displaySwitched) {
                    leaveFullscreen(hwnd);  // 終了時は必ず解像度を戻す
                    app->displaySwitched = false;
                }
                if (!GetMenu(hwnd) && app->mainMenu) DestroyMenu(app->mainMenu);  // 外れているメニューは自分で壊す
                if (app->font) DeleteObject(app->font);
                if (app->midFont) DeleteObject(app->midFont);
                if (app->bigFont) DeleteObject(app->bigFont);
                if (app->smallFont) DeleteObject(app->smallFont);
                if (app->panelFont) DeleteObject(app->panelFont);
                if (app->statusFont) DeleteObject(app->statusFont);
                if (app->statusTextFont) DeleteObject(app->statusTextFont);
                if (app->headerFont) DeleteObject(app->headerFont);
                app->font = nullptr;
                app->midFont = nullptr;
                app->bigFont = nullptr;
                app->smallFont = nullptr;
                app->panelFont = nullptr;
                app->statusFont = nullptr;
                app->statusTextFont = nullptr;
                app->headerFont = nullptr;
            }
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

bool inRect(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

std::string narrow(const std::wstring& s) {
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string u(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &u[0], n, nullptr, nullptr);
    return u;
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

int runApp(HINSTANCE inst, int showCmd) {
    waitForPreviousInstance();  // 更新から起動されたときは、古い窓が消えてから窓を作る
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    App app{BattleConfig()};
    app.settings = loadSettings();
    {
        std::string recordText;
        if (readRecordFile(recordText)) app.records = parseRecords(recordText);
    }
    app.settings.fullscreen = false;  // 起動時は常に標準ウィンドウ（保存済みの設定は無視する）

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(kAppIconId));
    wc.hIconSm = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(kAppIconId), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return 1;

    app.mainMenu = createMainMenu();
    HWND hwnd = CreateWindowExW(0, kClassName, kTitle, kWindowedStyle, 0, 0, kGameScreenWidth, kGameScreenHeight,
                                nullptr, app.mainMenu, inst, &app);
    if (!hwnd) return 1;
    placeWindowed(hwnd);  // クライアント 800x600 にして画面の中央へ
    app.topbar = createTopbar(inst, hwnd, app.mainMenu);
    ShowWindow(hwnd, showCmd);
    UpdateWindow(hwnd);
    cleanupUpdateLeftovers();
    startBackgroundCheck(hwnd);

    timeBeginPeriod(1);  // タイマーを細かく正確にする（視点移動を滑らかに）
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // タイトルでは Tab・Enter などで部品を操作できるようにする。
        if (app.screen != Screen::Battle && IsDialogMessageW(hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    timeEndPeriod(1);
    if (app.displaySwitched) leaveFullscreen(hwnd);  // 念のため（通常は WM_DESTROY で戻している）
    return static_cast<int>(msg.wParam);
}

}  // namespace win
}  // namespace tdos
