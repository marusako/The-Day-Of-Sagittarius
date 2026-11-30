#include "app.h"

#include <windowsx.h>

#include <algorithm>
#include <memory>

#include "core/version.h"

namespace tdos {
namespace win {

namespace {

const wchar_t kClassName[] = L"TdosMainWindow";
const wchar_t kTitle[] = L"The Day of Sagittarius";
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 33;
constexpr double kPanStep = 40.0;

RECT makeRect(int l, int t, int r, int b) {
    RECT rc;
    rc.left = l;
    rc.top = t;
    rc.right = r;
    rc.bottom = b;
    return rc;
}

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
    int w = 0;
    int h = 0;
    clientSize(hwnd, w, h);
    Layout lay = computeLayout(w, h);
    app.cam.viewW = std::max(1, static_cast<int>(lay.map.right - lay.map.left));
    app.cam.viewH = std::max(1, static_cast<int>(lay.map.bottom - lay.map.top));
}

// 選択中の艦隊が死んでいたら次の艦隊へ。
void fixSelection(App& app) {
    int s = app.selected;
    bool ok = s >= 0 && s < static_cast<int>(app.battle.fleets().size()) &&
              app.battle.fleets()[static_cast<size_t>(s)].alive;
    if (!ok) app.selected = nextPlayerFleetId(app.battle, kHumanTeam, kHumanPlayer, -1);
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

void splitCommand(HWND hwnd, App& app) {
    if (app.screen != Screen::Battle || app.selected < 0) return;
    int each = kSquadronUnit;
    int count = 1;
    if (!showSquadronDialog(hwnd, each, count)) return;
    if (!app.battle.splitSquadron(app.selected, each, count)) {
        std::wstring why;
        if (each <= 0 || each % kSquadronUnit != 0) {
            why = L"隻数は " + std::to_wstring(kSquadronUnit) + L" の倍数で指定してください。";
        } else if (count < 1) {
            why = L"数は 1 以上にしてください。";
        } else {
            why = L"分隊を作れませんでした。残る隻数が足りないか、艦隊の数が上限（" +
                  std::to_wstring(kMaxFleets) + L"）を超えています。";
        }
        MessageBoxW(hwnd, why.c_str(), kTitle, MB_OK | MB_ICONWARNING);
    }
}

void onLeftClick(App& app, const Layout& lay, int x, int y) {
    if (inRect(lay.map, x, y)) {
        Vec2 p{static_cast<double>(x - lay.map.left), static_cast<double>(y - lay.map.top)};
        int id = pickPlayerFleet(app.battle, kHumanTeam, kHumanPlayer, app.cam, p);
        if (id >= 0) app.selected = id;
        return;
    }
    if (inRect(lay.minimap, x, y)) {
        int mw = static_cast<int>(lay.minimap.right - lay.minimap.left);
        int mh = static_cast<int>(lay.minimap.bottom - lay.minimap.top);
        Vec2 m{static_cast<double>(x - lay.minimap.left), static_cast<double>(y - lay.minimap.top)};
        centerCamera(app.cam, minimapToWorld(m, mw, mh));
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
            app.selected = f.id;
            return;
        }
        ++row;
    }
}

// 設定の割り当てに無いキーのための固定の別名（矢印キー・テンキー）。
bool fallbackAction(WPARAM key, Action& out) {
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD4) {
        out = static_cast<Action>(static_cast<int>(Action::Speed0) + static_cast<int>(key - VK_NUMPAD0));
        return true;
    }
    switch (key) {
        case VK_UP: out = Action::PanUp; return true;
        case VK_DOWN: out = Action::PanDown; return true;
        case VK_LEFT: out = Action::PanLeft; return true;
        case VK_RIGHT: out = Action::PanRight; return true;
        default: return false;
    }
}

void onKey(HWND hwnd, App& app, WPARAM key) {
    Action a = Action::PanUp;
    bool found = false;
    a = actionForKey(app.settings, static_cast<int>(key), &found);
    if (!found && !fallbackAction(key, a)) return;
    switch (a) {
        case Action::PanUp: panCamera(app.cam, 0.0, -kPanStep); break;
        case Action::PanDown: panCamera(app.cam, 0.0, kPanStep); break;
        case Action::PanLeft: panCamera(app.cam, -kPanStep, 0.0); break;
        case Action::PanRight: panCamera(app.cam, kPanStep, 0.0); break;
        case Action::Speed0: setSpeed(app, 0); break;
        case Action::Speed1: setSpeed(app, 1); break;
        case Action::Speed2: setSpeed(app, 2); break;
        case Action::Speed3: setSpeed(app, 3); break;
        case Action::Speed4: setSpeed(app, 4); break;
        case Action::Torpid: torpid(app); break;
        case Action::NextFleet: {
            int n = nextPlayerFleetId(app.battle, kHumanTeam, kHumanPlayer, app.selected);
            if (n >= 0) app.selected = n;
            break;
        }
        case Action::CenterFleet: centerOnSelected(app); break;
        case Action::SplitDialog: splitCommand(hwnd, app); break;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 画面を切り替える（部品を作り直す）。
void showScreen(HWND hwnd, App& app, Screen next) {
    destroyScreenControls(app);
    app.screen = next;
    if (next == Screen::Title) createTitleControls(hwnd, app);
    if (next == Screen::Setup) createSetupControls(hwnd, app);
    if (next == Screen::Battle) SetFocus(hwnd);
    InvalidateRect(hwnd, nullptr, TRUE);
}

void startBattle(HWND hwnd, App& app) {
    app.config = toBattleConfig(app.setup);
    app.battle = Battle(app.config);
    app.ai = std::make_unique<AiRunner>(app.setup);
    app.selected = nextPlayerFleetId(app.battle, kHumanTeam, kHumanPlayer, -1);
    app.cam.center = Vec2{kMapWidth / 2.0, kMapHeight / 2.0};
    app.cam.zoom = kDefaultZoom;
    showScreen(hwnd, app, Screen::Battle);
    syncCamera(hwnd, app);
    centerOnSelected(app);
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
        case kMenuSave:
        case kMenuLoad:
            MessageBoxW(hwnd, L"準備中です", kTitle, MB_OK | MB_ICONINFORMATION);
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

void onPaint(HWND hwnd, App& app) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    int w = 0;
    int h = 0;
    clientSize(hwnd, w, h);
    if (app.screen != Screen::Battle) {
        if (app.screen == Screen::Title) drawTitle(dc, app, w, h);
    } else if (w > 0 && h > 0) {
        Layout lay = computeLayout(w, h);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);
        renderBattle(mem, app, lay, w, h);
        BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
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
                if (app->screen != Screen::Battle && static_cast<int>(wp) != SIZE_MINIMIZED) showScreen(hwnd, *app, app->screen);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_TIMER:
            if (app && wp == kTimerId && app->screen == Screen::Battle) {
                if (app->ai && app->battle.winner() == -1) app->ai->update(app->battle);
                app->battle.tick();
                fixSelection(*app);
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
            if (app && app->screen == Screen::Battle) return 1;
            break;
        case WM_PAINT:
            if (app) {
                onPaint(hwnd, *app);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            if (app && app->screen == Screen::Battle) {
                int w = 0;
                int h = 0;
                clientSize(hwnd, w, h);
                onLeftClick(*app, computeLayout(w, h), GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (app && app->screen == Screen::Setup) {
                showScreen(hwnd, *app, Screen::Title);  // 一つ前の画面へ
                return 0;
            }
            if (app && app->screen == Screen::Battle && app->selected >= 0) {
                int w = 0;
                int h = 0;
                clientSize(hwnd, w, h);
                Layout lay = computeLayout(w, h);
                int x = GET_X_LPARAM(lp);
                int y = GET_Y_LPARAM(lp);
                if (inRect(lay.map, x, y)) {
                    Vec2 p{static_cast<double>(x - lay.map.left), static_cast<double>(y - lay.map.top)};
                    Vec2 dest = screenToWorld(app->cam, p);
                    if (nagatoCtrl(*app)) {
                        orderAllDestination(app->battle, kHumanTeam, kHumanPlayer, dest);
                    } else {
                        app->battle.setDestination(app->selected, dest);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        case WM_KEYDOWN:
            if (app && app->screen == Screen::Battle) onKey(hwnd, *app, wp);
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

Layout computeLayout(int clientW, int clientH) {
    Layout lay;
    int panelW = std::min(kPanelWidth, std::max(0, clientW - 100));
    int mapRight = clientW - panelW;
    int px = mapRight;
    lay.map = makeRect(0, 0, mapRight, clientH);

    const int statusH = 130;
    const int commandH = 100;
    int condH = std::max(60, std::min(190, (clientH - statusH - commandH) / 2));
    int y = 0;
    lay.status = makeRect(px, y, clientW, y + statusH);
    y += statusH;
    lay.condition = makeRect(px, y, clientW, y + condH);
    y += condH;
    lay.command = makeRect(px, y, clientW, y + commandH);
    y += commandH;
    lay.location = makeRect(px, y, clientW, std::max(y + 40, clientH));

    // COMMAND: 速度ボタン 5 個と TORPID ボタン。
    int bx = px + 10;
    int by = lay.command.top + 28;
    int bw = std::max(10, (panelW - 20 - 4 * 6) / 5);
    for (int i = 0; i < 5; ++i) {
        int l = bx + i * (bw + 6);
        lay.speedButton[i] = makeRect(l, by, l + bw, by + 26);
    }
    lay.torpidButton = makeRect(bx, by + 34, px + panelW - 10, by + 60);

    // LOCATION: 縦長（幅 : 高さ = 1 : 2）のミニマップを中央に置く。
    int availH = std::max(10, static_cast<int>(lay.location.bottom - lay.location.top) - 36);
    int availW = std::max(10, panelW - 20);
    int mmH = std::min(availH, availW * 2);
    int mmW = std::max(5, mmH / 2);
    int mx = px + (panelW - mmW) / 2;
    int my = lay.location.top + 28;
    lay.minimap = makeRect(mx, my, mx + mmW, my + mmH);
    return lay;
}

RECT conditionRowRect(const Layout& lay, int i) {
    const int rowH = 16;
    const int top = lay.condition.top + 26;
    int perCol = (lay.condition.bottom - top - 4) / rowH;
    if (perCol < 1 || i < 0) return makeRect(0, 0, 0, 0);
    int col = i / perCol;
    int row = i % perCol;
    int colW = (lay.condition.right - lay.condition.left - 16) / 2;
    if (col >= 2) return makeRect(0, 0, 0, 0);
    int l = lay.condition.left + 8 + col * colW;
    int t = top + row * rowH;
    return makeRect(l, t, l + colW - 4, t + rowH);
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

    HWND hwnd = CreateWindowExW(0, kClassName, kTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                1024, 700, nullptr, createMainMenu(), inst, &app);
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
