#include "app.h"

#include <windowsx.h>

#include <algorithm>

namespace tdos {
namespace win {

namespace {

const wchar_t kClassName[] = L"TdosMainWindow";
const wchar_t kTitle[] = L"The Day Of Sagittarius";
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
    HMENU game = CreatePopupMenu();
    HMENU operation = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    AppendMenuW(game, MF_STRING, kMenuExit, L"終了(&X)");
    AppendMenuW(operation, MF_STRING, kMenuSquadron, L"分隊の設定(&S)...");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(game), L"ゲーム(&G)");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(operation), L"操作(&O)");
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
    if (!ok) app.selected = nextFleetId(app.battle, 0, -1);
}

void centerOnSelected(App& app) {
    if (app.selected < 0) return;
    centerCamera(app.cam, app.battle.fleets()[static_cast<size_t>(app.selected)].pos);
}

void setSpeed(App& app, int level) {
    if (app.selected >= 0) app.battle.setSpeed(app.selected, level);
}

void splitCommand(HWND hwnd, App& app) {
    if (app.selected < 0) return;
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
        int id = pickFleet(app.battle, 0, app.cam, p);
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
        if (app.selected >= 0) orderTorpid(app.battle, app.selected);
        return;
    }
    int row = 0;
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive || f.team != 0) continue;
        if (inRect(conditionRowRect(lay, row), x, y)) {
            app.selected = f.id;
            return;
        }
        ++row;
    }
}

void onKey(HWND hwnd, App& app, WPARAM key) {
    if (key >= '0' && key <= '4') {
        setSpeed(app, static_cast<int>(key - '0'));
    } else if (key >= VK_NUMPAD0 && key <= VK_NUMPAD4) {
        setSpeed(app, static_cast<int>(key - VK_NUMPAD0));
    } else if (key == 'T') {
        if (app.selected >= 0) orderTorpid(app.battle, app.selected);
    } else if (key == VK_TAB) {
        int n = nextFleetId(app.battle, 0, app.selected);
        if (n >= 0) app.selected = n;
    } else if (key == 'C') {
        centerOnSelected(app);
    } else if (key == 'W' || key == VK_UP) {
        panCamera(app.cam, 0.0, -kPanStep);
    } else if (key == 'S' || key == VK_DOWN) {
        panCamera(app.cam, 0.0, kPanStep);
    } else if (key == 'A' || key == VK_LEFT) {
        panCamera(app.cam, -kPanStep, 0.0);
    } else if (key == 'D' || key == VK_RIGHT) {
        panCamera(app.cam, kPanStep, 0.0);
    } else {
        return;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void onPaint(HWND hwnd, App& app) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    int w = 0;
    int h = 0;
    clientSize(hwnd, w, h);
    if (w > 0 && h > 0) {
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
            a->bigFont = CreateFontW(48, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                     DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
            a->selected = nextFleetId(a->battle, 0, -1);
            centerOnSelected(*a);
            SetTimer(hwnd, kTimerId, kTimerMs, nullptr);
            return 0;
        }
        case WM_SIZE:
            if (app) {
                syncCamera(hwnd, *app);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_TIMER:
            if (app && wp == kTimerId) {
                app->battle.tick();
                fixSelection(*app);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            if (app) {
                onPaint(hwnd, *app);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            if (app) {
                int w = 0;
                int h = 0;
                clientSize(hwnd, w, h);
                onLeftClick(*app, computeLayout(w, h), GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_RBUTTONDOWN:
            if (app && app->selected >= 0) {
                int w = 0;
                int h = 0;
                clientSize(hwnd, w, h);
                Layout lay = computeLayout(w, h);
                int x = GET_X_LPARAM(lp);
                int y = GET_Y_LPARAM(lp);
                if (inRect(lay.map, x, y)) {
                    Vec2 p{static_cast<double>(x - lay.map.left), static_cast<double>(y - lay.map.top)};
                    app->battle.setDestination(app->selected, screenToWorld(app->cam, p));
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        case WM_KEYDOWN:
            if (app) onKey(hwnd, *app, wp);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == kMenuExit) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == kMenuSquadron && app) {
                splitCommand(hwnd, *app);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_DESTROY:
            KillTimer(hwnd, kTimerId);
            if (app) {
                if (app->font) DeleteObject(app->font);
                if (app->bigFont) DeleteObject(app->bigFont);
                app->font = nullptr;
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
    App app{BattleConfig()};

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return 1;

    HWND hwnd = CreateWindowExW(0, kClassName, kTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                1024, 700, nullptr, createMainMenu(), inst, &app);
    if (!hwnd) return 1;
    ShowWindow(hwnd, showCmd);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

}  // namespace win
}  // namespace tdos
