#include "app.h"

#include <windowsx.h>

#include <algorithm>
#include <memory>

#include "core/save.h"
#include "core/version.h"
#include "save_io.h"

namespace tdos {
namespace win {

namespace {

const wchar_t kClassName[] = L"TdosMainWindow";
const wchar_t kTitle[] = L"The Day of Sagittarius";
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 33;
constexpr double kPanPixelsPerTick = 14.0;  // 視点移動の速さ（等速）
constexpr int kNoticeTicks = 90;

HMENU createMainMenu() {
    HMENU bar = CreateMenu();
    HMENU menu = CreatePopupMenu();
    HMENU settings = CreatePopupMenu();
    HMENU window = CreatePopupMenu();
    HMENU save = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuTitle, L"タイトル(&T)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"終了(&X)");
    AppendMenuW(settings, MF_STRING, kMenuKeys, L"キー配置(&K)...");
    AppendMenuW(settings, MF_STRING, kMenuVolume, L"音量(&V)...");
    AppendMenuW(settings, MF_STRING, kMenuOther, L"その他(&O)...");
    AppendMenuW(settings, MF_STRING, kMenuCredits, L"クレジット(&C)...");
    AppendMenuW(window, MF_STRING, kMenuDisplay, L"ディスプレイ設定(&D)...");
    AppendMenuW(save, MF_STRING, kMenuSave, L"セーブ(&S)");
    AppendMenuW(save, MF_STRING, kMenuLoad, L"ロード(&L)");
    AppendMenuW(help, MF_STRING, kMenuAbout, L"バージョン情報(&A)...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(menu), L"メニュー(&M)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(settings), L"設定(&E)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(window), L"ウィンドウ(&W)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(save), L"保存(&S)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"ヘルプ(&H)");
    return bar;
}

App* appOf(HWND hwnd) { return reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)); }

void clientSize(HWND hwnd, int& w, int& h) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    w = rc.right - rc.left;
    h = rc.bottom - rc.top;
}

void syncCamera(HWND hwnd, App& app) {
    Viewport vp = viewportOf(hwnd);
    Layout lay = computeLayout(vp.w, vp.h);
    app.cam.viewW = std::max(1, static_cast<int>(lay.map.right - lay.map.left));
    app.cam.viewH = std::max(1, static_cast<int>(lay.map.bottom - lay.map.top));
}

// クライアント領域を cw x ch にするウィンドウ全体の大きさ（枠・メニューを含む）。
void windowSizeForClient(HWND hwnd, int cw, int ch, int& outW, int& outH) {
    RECT rc = {0, 0, cw, ch};
    DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
    AdjustWindowRectEx(&rc, style, GetMenu(hwnd) != nullptr, exStyle);
    outW = static_cast<int>(rc.right - rc.left);
    outH = static_cast<int>(rc.bottom - rc.top);
}

int presetIndexFor(int cw, int ch) {
    for (int i = 0; i < kDisplayPresetCount; ++i)
        if (kDisplayPresets[i][0] == cw && kDisplayPresets[i][1] == ch) return i;
    return -1;
}

// ディスプレイ設定ダイアログ。OK なら固定フラグとサイズを反映して保存する。
void displaySettings(HWND hwnd, App& app) {
    int cw = 0;
    int ch = 0;
    clientSize(hwnd, cw, ch);
    bool lock = app.settings.lockAspect;
    int preset = presetIndexFor(cw, ch);
    if (!showDisplayDialog(hwnd, lock, preset)) return;
    app.settings.lockAspect = lock;
    int newW = cw;
    int newH = ch;
    bool resize = false;
    if (preset >= 0 && preset < kDisplayPresetCount) {
        newW = kDisplayPresets[preset][0];
        newH = kDisplayPresets[preset][1];
        resize = true;
    } else if (lock) {
        newH = heightFor43(cw);  // 固定を入れたら、今の幅で 4:3 にそろえる
        resize = newH > 0 && newH != ch;
    }
    if (resize) {
        if (IsZoomed(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        int ww = 0;
        int wh = 0;
        windowSizeForClient(hwnd, newW, newH, ww, wh);
        SetWindowPos(hwnd, nullptr, 0, 0, ww, wh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (!IsZoomed(hwnd) && !IsIconic(hwnd)) {
        clientSize(hwnd, cw, ch);
        app.settings.windowWidth = cw;
        app.settings.windowHeight = ch;
    }
    saveSettings(app.settings);
}

// lockAspect のとき、ドラッグ中の矩形（ウィンドウ全体）をクライアント領域が 4:3 になるよう直す。
void keepAspectWhileSizing(HWND hwnd, WPARAM edge, RECT& r) {
    int extraW = 0;
    int extraH = 0;
    windowSizeForClient(hwnd, 0, 0, extraW, extraH);
    int cw = std::max(0, static_cast<int>(r.right - r.left) - extraW);
    int ch = std::max(0, static_cast<int>(r.bottom - r.top) - extraH);
    if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM) {
        // 高さが主。幅を合わせる（左端は動かさない）。
        r.right = r.left + widthFor43(ch) + extraW;
    } else {
        // 幅が主。高さを合わせる（上の角をつかんでいるときは上端を動かす）。
        int newH = heightFor43(cw) + extraH;
        if (edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
            r.top = r.bottom - newH;
        else
            r.bottom = r.top + newH;
    }
}

// 艦隊を選ぶ。分艦隊なら SwitchMain の戻り先として覚える。
void selectFleet(App& app, int id) {
    app.selected = id;
    if (id >= 0 && id < static_cast<int>(app.battle.fleets().size()) &&
        !isFlagship(app.battle.fleets()[static_cast<size_t>(id)].index))
        app.lastSquadronId = id;
}

// 選択中の艦隊が死んでいたら次の艦隊へ。
void fixSelection(App& app) {
    int s = app.selected;
    bool ok = s >= 0 && s < static_cast<int>(app.battle.fleets().size()) &&
              app.battle.fleets()[static_cast<size_t>(s)].alive;
    if (!ok) selectFleet(app, nextPlayerFleetId(app.battle, kHumanTeam, kHumanPlayer, -1));
}

void centerOnSelected(App& app) {
    if (app.selected < 0) return;
    centerCamera(app.cam, app.battle.fleets()[static_cast<size_t>(app.selected)].pos);
}

// チート ON で Ctrl を押しているときは、全艦隊への一括命令にする。
bool nagatoCtrl(const App& app) {
    return app.setup.nagatoMode && (GetKeyState(VK_CONTROL) & 0x8000) != 0;
}

void setSpeed(App& app, int level) {
    if (nagatoCtrl(app)) {
        orderAllSpeed(app.battle, kHumanTeam, kHumanPlayer, level);
    } else if (app.selected >= 0) {
        app.battle.setSpeed(app.selected, level);
    }
}

void torpid(App& app) {
    if (nagatoCtrl(app)) {
        orderAllTorpid(app.battle, kHumanTeam, kHumanPlayer);
    } else if (app.selected >= 0) {
        orderTorpid(app.battle, app.selected);
    }
}

void showNotice(App& app, const std::wstring& text) {
    app.notice = text;
    app.noticeTicks = kNoticeTicks;
}

// 分隊設定ダイアログ。決めた隻数・数を覚える。
void squadronSettings(HWND hwnd, App& app) {
    int each = app.squadronShips;
    int count = app.squadronCount;
    if (!showSquadronDialog(hwnd, each, count)) return;
    app.squadronShips = each;
    app.squadronCount = count;
}

// 覚えた隻数・数で、選択中の艦隊から分隊を出す。
void squadronLaunch(App& app) {
    if (app.selected < 0) return;
    std::string why = splitFailureReason(app.battle, app.selected, app.squadronShips, app.squadronCount);
    if (!why.empty()) {
        showNotice(app, widen(why));
        return;
    }
    app.battle.splitSquadron(app.selected, app.squadronShips, app.squadronCount);
}

// 選択中の艦隊（または Ctrl で全艦隊）の移動先を決める。
void orderMove(App& app, Vec2 dest) {
    if (nagatoCtrl(app)) {
        orderAllDestination(app.battle, kHumanTeam, kHumanPlayer, dest);
    } else if (app.selected >= 0) {
        app.battle.setDestination(app.selected, dest);
    }
}

void onLeftClick(App& app, const Layout& lay, int x, int y) {
    if (inRect(lay.map, x, y)) {
        Vec2 p{static_cast<double>(x - lay.map.left), static_cast<double>(y - lay.map.top)};
        int id = pickPlayerFleet(app.battle, kHumanTeam, kHumanPlayer, app.cam, p);
        if (id >= 0) {
            selectFleet(app, id);
        } else {
            orderMove(app, screenToWorld(app.cam, p));
        }
        return;
    }
    if (inRect(lay.minimap, x, y)) {
        int mw = static_cast<int>(lay.minimap.right - lay.minimap.left);
        int mh = static_cast<int>(lay.minimap.bottom - lay.minimap.top);
        Vec2 m{static_cast<double>(x - lay.minimap.left), static_cast<double>(y - lay.minimap.top)};
        orderMove(app, minimapToWorld(m, mw, mh));
        return;
    }
    for (int i = 0; i < 5; ++i) {
        if (inRect(lay.speedButton[i], x, y)) {
            setSpeed(app, i);
            return;
        }
    }
    if (inRect(lay.torpidButton, x, y)) {
        torpid(app);
        return;
    }
    int row = 0;
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive || f.team != kHumanTeam || f.player != kHumanPlayer) continue;
        if (inRect(conditionRowRect(lay, row), x, y)) {
            selectFleet(app, f.id);
            return;
        }
        ++row;
    }
}

// 設定の割り当てに無いキーのための固定の別名（テンキー）。
bool fallbackAction(WPARAM key, Action& out) {
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD4) {
        out = static_cast<Action>(static_cast<int>(Action::Speed0) + static_cast<int>(key - VK_NUMPAD0));
        return true;
    }
    return false;
}

void onKey(HWND hwnd, App& app, WPARAM key, LPARAM lp) {
    Action a = Action::PanUp;
    bool found = false;
    a = actionForKey(app.settings, static_cast<int>(key), &found);
    if (!found && !fallbackAction(key, a)) return;
    const bool repeat = (lp & (1 << 30)) != 0;  // 押しっぱなしの繰り返し
    switch (a) {
        case Action::PanUp:
        case Action::PanDown:
        case Action::PanLeft:
        case Action::PanRight:
            break;  // 視点移動は毎 tick のキー状態で行う（panByKeys）
        case Action::Speed0: setSpeed(app, 0); break;
        case Action::Speed1: setSpeed(app, 1); break;
        case Action::Speed2: setSpeed(app, 2); break;
        case Action::Speed3: setSpeed(app, 3); break;
        case Action::Speed4: setSpeed(app, 4); break;
        case Action::Torpid: torpid(app); break;
        case Action::NextFleet: {
            int n = nextPlayerFleetId(app.battle, kHumanTeam, kHumanPlayer, app.selected);
            if (n >= 0) selectFleet(app, n);
            break;
        }
        case Action::SquadronSettings:
            if (!repeat) squadronSettings(hwnd, app);
            break;
        case Action::SquadronLaunch:
            if (!repeat) squadronLaunch(app);
            break;
        case Action::SwitchMain:
            if (!repeat) {
                int n = toggleMainSquadron(app.battle, kHumanTeam, kHumanPlayer, app.selected, app.lastSquadronId);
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

// 毎 tick、視点移動のキー（設定のキーと矢印キー）の状態を見て等速で動かす。
void panByKeys(HWND hwnd, App& app) {
    if (app.lockMain) {
        followFlagship(app.cam, app.battle, kHumanTeam, kHumanPlayer);
        return;
    }
    if (GetForegroundWindow() != hwnd || !IsWindowEnabled(hwnd)) return;  // 非アクティブ・ダイアログ中
    const int* k = app.settings.keys;
    bool up = keyDown(k[static_cast<int>(Action::PanUp)]) || keyDown(VK_UP);
    bool down = keyDown(k[static_cast<int>(Action::PanDown)]) || keyDown(VK_DOWN);
    bool left = keyDown(k[static_cast<int>(Action::PanLeft)]) || keyDown(VK_LEFT);
    bool right = keyDown(k[static_cast<int>(Action::PanRight)]) || keyDown(VK_RIGHT);
    Vec2 d = panDirection(up, down, left, right);
    if (d.x != 0.0 || d.y != 0.0) panCamera(app.cam, d.x * kPanPixelsPerTick, d.y * kPanPixelsPerTick);
}

// 画面を切り替える（部品を作り直す）。
void showScreen(HWND hwnd, App& app, Screen next) {
    destroyScreenControls(app);
    app.screen = next;
    if (next == Screen::Title) createTitleControls(hwnd, app);
    if (next == Screen::Setup) createSetupControls(hwnd, app);
    if (next == Screen::Battle) SetFocus(hwnd);
    InvalidateRect(hwnd, nullptr, TRUE);
    UpdateWindow(hwnd);
}

void startBattle(HWND hwnd, App& app) {
    app.config = toBattleConfig(app.setup);
    app.battle = Battle(app.config);
    app.ai = std::make_unique<AiRunner>(app.setup);
    app.lastSquadronId = -1;
    app.lockMain = false;
    app.notice.clear();
    app.noticeTicks = 0;
    selectFleet(app, nextPlayerFleetId(app.battle, kHumanTeam, kHumanPlayer, -1));
    app.cam.center = Vec2{kMapWidth / 2.0, kMapHeight / 2.0};
    app.cam.zoom = kDefaultZoom;
    showScreen(hwnd, app, Screen::Battle);
    syncCamera(hwnd, app);
    centerOnSelected(app);
}

void saveGame(HWND hwnd, const App& app) {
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

void loadGame(HWND hwnd, App& app) {
    if (!saveFileExists()) {
        MessageBoxW(hwnd, L"セーブデータがありません", kTitle, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (MessageBoxW(hwnd, L"セーブデータを読み込んで対戦を再開しますか？（今の画面の内容は失われます）", kTitle,
                    MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;
    std::string text;
    if (!readSaveFile(text)) {
        MessageBoxW(hwnd, L"セーブデータを読み込めませんでした", kTitle, MB_OK | MB_ICONERROR);
        return;
    }
    SaveData d;
    std::string error;
    Battle restored{BattleConfig()};
    if (!parseSave(text, d, &error) || !Battle::fromSnapshot(d.battle, restored)) {
        std::wstring msg = L"セーブデータが壊れているため読み込めませんでした。\n" + widen(error);
        MessageBoxW(hwnd, msg.c_str(), kTitle, MB_OK | MB_ICONERROR);
        return;
    }
    app.setup = d.setup;
    app.config = d.battle.config;
    app.battle = restored;
    app.ai = std::make_unique<AiRunner>(app.setup);
    app.selected = d.selectedFleetId;
    app.lastSquadronId = d.lastSquadronId;
    app.lockMain = d.cameraLocked;
    app.notice.clear();
    app.noticeTicks = 0;
    app.cam.center = d.cameraCenter;
    showScreen(hwnd, app, Screen::Battle);
    syncCamera(hwnd, app);
    fixSelection(app);
}

void onCommand(HWND hwnd, App& app, WPARAM wp, LPARAM lp) {
    int id = static_cast<int>(LOWORD(wp));
    int code = static_cast<int>(HIWORD(wp));
    HWND src = reinterpret_cast<HWND>(lp);
    switch (id) {
        case kMenuExit:
        case kIdExit:
            DestroyWindow(hwnd);
            return;
        case kMenuTitle:
            if (app.screen == Screen::Battle) {
                int r = MessageBoxW(hwnd, L"対戦を中断してタイトルへ戻りますか？", kTitle,
                                    MB_OKCANCEL | MB_ICONQUESTION);
                if (r != IDOK) return;
            }
            if (app.screen != Screen::Title) showScreen(hwnd, app, Screen::Title);
            return;
        case kMenuKeys:
        case kMenuVolume:
        case kMenuOther:
        case kMenuCredits:
            showSettingsDialog(hwnd, app.settings, id - kMenuKeys);
            return;
        case kMenuDisplay:
            displaySettings(hwnd, app);
            return;
        case kMenuSave:
            saveGame(hwnd, app);
            return;
        case kMenuLoad:
            loadGame(hwnd, app);
            return;
        case kMenuAbout: {
            std::wstring t = widen(kGameTitle) + L"\nバージョン " + widen(kVersionString) +
                             L"\n\n非公式のファンメイド作品です";
            MessageBoxW(hwnd, t.c_str(), kTitle, MB_OK | MB_ICONINFORMATION);
            return;
        }
        case kIdOffline:
            if (app.screen == Screen::Title) showScreen(hwnd, app, Screen::Setup);
            return;
        case kIdOnline:
            MessageBoxW(hwnd, L"準備中です", kTitle, MB_OK | MB_ICONINFORMATION);
            return;
        case kIdStart:
            if (app.screen == Screen::Setup) startBattle(hwnd, app);
            return;
        default:
            break;
    }
    if (app.screen == Screen::Setup) handleSetupCommand(app, id, code, src);
}

void fillBlack(HDC dc, int l, int t, int r, int b) {
    if (r <= l || b <= t) return;
    RECT rc = {l, t, r, b};
    FillRect(dc, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
}

void onPaint(HWND hwnd, App& app) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    int w = 0;
    int h = 0;
    clientSize(hwnd, w, h);
    Viewport vp = fitViewport(w, h);
    // Viewport の外（黒帯）。
    if (vp.w <= 0 || vp.h <= 0) {
        fillBlack(dc, 0, 0, w, h);
    } else {
        fillBlack(dc, 0, 0, vp.x, h);
        fillBlack(dc, vp.x + vp.w, 0, w, h);
        fillBlack(dc, vp.x, 0, vp.x + vp.w, vp.y);
        fillBlack(dc, vp.x, vp.y + vp.h, vp.x + vp.w, h);

        // Viewport と同じ大きさのバッファに描いて、Viewport の位置へ転送する。
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, vp.w, vp.h);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);
        if (app.screen == Screen::Battle) {
            renderBattle(mem, app, computeLayout(vp.w, vp.h), vp.w, vp.h);
        } else {
            RECT all = {0, 0, vp.w, vp.h};
            FillRect(mem, &all, GetSysColorBrush(COLOR_BTNFACE));
            if (app.screen == Screen::Title) drawTitle(mem, app, vp.w, vp.h);
            if (app.screen == Screen::Setup) drawSetupFrames(mem, app, vp.w, vp.h);
        }
        BitBlt(dc, vp.x, vp.y, vp.w, vp.h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldBmp);
        DeleteObject(bmp);
        DeleteDC(mem);
    }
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
            a->bigFont = CreateFontW(48, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                     DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
            showScreen(hwnd, *a, Screen::Title);
            SetTimer(hwnd, kTimerId, kTimerMs, nullptr);
            return 0;
        }
        case WM_SIZE:
            if (app) {
                syncCamera(hwnd, *app);
                if (wp == SIZE_RESTORED) {  // 最大化・最小化中は保存する大きさを変えない
                    int cw = 0;
                    int ch = 0;
                    clientSize(hwnd, cw, ch);
                    if (cw > 0 && ch > 0) {
                        app->settings.windowWidth = cw;
                        app->settings.windowHeight = ch;
                    }
                }
                if (app->screen != Screen::Battle && static_cast<int>(wp) != SIZE_MINIMIZED) showScreen(hwnd, *app, app->screen);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_SIZING:
            if (app && app->settings.lockAspect) {
                keepAspectWhileSizing(hwnd, wp, *reinterpret_cast<RECT*>(lp));
                return TRUE;
            }
            break;
        case WM_TIMER:
            if (app && wp == kTimerId && app->screen == Screen::Battle) {
                if (app->ai && app->battle.winner() == -1) app->ai->update(app->battle);
                app->battle.tick();
                fixSelection(*app);
                if (app->noticeTicks > 0 && --app->noticeTicks == 0) app->notice.clear();
                panByKeys(hwnd, *app);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_CTLCOLORSTATIC: {
            // 説明文などのラベルの背景を、画面の灰色に合わせる。
            HDC cdc = reinterpret_cast<HDC>(wp);
            SetBkColor(cdc, GetSysColor(COLOR_BTNFACE));
            SetTextColor(cdc, GetSysColor(COLOR_WINDOWTEXT));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_ERASEBKGND:
            if (app) return 1;  // 全面を WM_PAINT で塗る（Viewport の外は黒）
            break;
        case WM_PAINT:
            if (app) {
                onPaint(hwnd, *app);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            if (app && app->screen == Screen::Battle) {
                Viewport vp = viewportOf(hwnd);
                int cx = GET_X_LPARAM(lp);
                int cy = GET_Y_LPARAM(lp);
                if (!viewportContains(vp, cx, cy)) return 0;  // 黒帯は無視
                Vec2 p = clientToViewport(vp, cx, cy);
                onLeftClick(*app, computeLayout(vp.w, vp.h), static_cast<int>(p.x), static_cast<int>(p.y));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (app && app->screen == Screen::Setup) {
                if (!viewportContains(viewportOf(hwnd), GET_X_LPARAM(lp), GET_Y_LPARAM(lp))) return 0;  // 黒帯は無視
                showScreen(hwnd, *app, Screen::Title);  // 一つ前の画面へ
                return 0;
            }
            // 戦闘中の右クリックは何もしない（移動は左クリック）。
            return 0;
        case WM_KEYDOWN:
            if (app && app->screen == Screen::Battle) onKey(hwnd, *app, wp, lp);
            return 0;
        case WM_COMMAND:
            if (app) {
                onCommand(hwnd, *app, wp, lp);
                return 0;
            }
            break;
        case WM_HSCROLL:
            if (app && app->screen == Screen::Setup) handleSetupScroll(*app, reinterpret_cast<HWND>(lp));
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, kTimerId);
            if (app) {
                saveSettings(app->settings);  // 最後に通常状態だったクライアントサイズを含む
                if (app->font) DeleteObject(app->font);
                if (app->midFont) DeleteObject(app->midFont);
                if (app->bigFont) DeleteObject(app->bigFont);
                app->font = nullptr;
                app->midFont = nullptr;
                app->bigFont = nullptr;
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
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    App app{BattleConfig()};
    app.settings = loadSettings();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return 1;

    // 設定のクライアントサイズから、枠・メニューを含むウィンドウの大きさを求める。
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    int cw = app.settings.windowWidth;
    int ch = app.settings.windowHeight;
    if (app.settings.lockAspect) ch = heightFor43(cw);
    RECT wr = {0, 0, cw, ch};
    AdjustWindowRectEx(&wr, style, TRUE, 0);
    HWND hwnd = CreateWindowExW(0, kClassName, kTitle, style, CW_USEDEFAULT, CW_USEDEFAULT,
                                static_cast<int>(wr.right - wr.left), static_cast<int>(wr.bottom - wr.top), nullptr,
                                createMainMenu(), inst, &app);
    if (!hwnd) return 1;
    ShowWindow(hwnd, showCmd);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // タイトル・出撃準備では Tab・Enter などで部品を操作できるようにする。
        if (app.screen != Screen::Battle && IsDialogMessageW(hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

}  // namespace win
}  // namespace tdos
