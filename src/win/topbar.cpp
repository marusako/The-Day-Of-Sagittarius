#include "topbar.h"

#include <string>

#include "core/view.h"

namespace tdos {
namespace win {

namespace {

const wchar_t kBarClass[] = L"TdosTopbar";
constexpr UINT_PTR kPollTimer = 1;
constexpr UINT kPollMs = 50;
constexpr int kBarHeight = 24;
constexpr int kItemWidth = 100;
constexpr int kEdgeRows = 3;  // カーソルの y が 0..2 で表示

struct BarState {
    HWND parent = nullptr;
    HMENU menu = nullptr;
    bool enabled = false;
    bool inMenu = false;  // ドロップダウン表示中は隠さない
    int hot = -1;
};

BarState g;  // バーは 1 つだけ

std::wstring itemLabel(int index) {
    wchar_t buf[64] = {};
    GetMenuStringW(g.menu, static_cast<UINT>(index), buf, 63, MF_BYPOSITION);
    std::wstring s;
    for (const wchar_t* p = buf; *p; ++p)
        if (*p != L'&') s += *p;
    return s;
}

int itemAt(int x) {
    if (!g.menu || x < 0) return -1;
    int i = x / kItemWidth;
    return i < GetMenuItemCount(g.menu) ? i : -1;
}

void hideBar(HWND bar) {
    ShowWindow(bar, SW_HIDE);
    g.hot = -1;
}

void poll(HWND bar) {
    if (!g.enabled || g.inMenu) return;
    POINT pt;
    if (!GetCursorPos(&pt)) return;
    const int w = GetSystemMetrics(SM_CXSCREEN);
    if (!IsWindowVisible(bar)) {
        if (!IsWindowEnabled(g.parent)) return;  // ダイアログ表示中は出さない
        if (pt.y >= 0 && pt.y < kEdgeRows && pt.x >= 0 && pt.x < w)
            SetWindowPos(bar, HWND_TOPMOST, 0, 0, kGameScreenWidth, kBarHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else if (pt.y < 0 || pt.y >= kBarHeight || pt.x < 0 || pt.x >= kGameScreenWidth) {
        hideBar(bar);
    }
}

void onClick(HWND bar, int x) {
    int i = itemAt(x);
    if (i < 0) return;
    HMENU sub = GetSubMenu(g.menu, i);
    if (!sub) {
        UINT id = GetMenuItemID(g.menu, i);
        hideBar(bar);
        SetForegroundWindow(g.parent);
        PostMessageW(g.parent, WM_COMMAND, MAKEWPARAM(id, 0), 0);
        return;
    }
    g.inMenu = true;
    SetForegroundWindow(bar);
    UINT cmd = static_cast<UINT>(TrackPopupMenu(sub, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY,
                                                i * kItemWidth, kBarHeight, 0, bar, nullptr));
    g.inMenu = false;
    hideBar(bar);
    SetForegroundWindow(g.parent);
    if (cmd != 0) PostMessageW(g.parent, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
}

void onPaint(HWND bar) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(bar, &ps);
    RECT all;
    GetClientRect(bar, &all);
    HBRUSH back = CreateSolidBrush(RGB(40, 40, 48));
    FillRect(dc, &all, back);
    DeleteObject(back);
    HFONT font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(240, 240, 240));
    const int n = g.menu ? GetMenuItemCount(g.menu) : 0;
    for (int i = 0; i < n; ++i) {
        RECT r = {i * kItemWidth, 0, (i + 1) * kItemWidth, kBarHeight};
        if (i == g.hot) {
            HBRUSH hot = CreateSolidBrush(RGB(80, 80, 100));
            FillRect(dc, &r, hot);
            DeleteObject(hot);
        }
        std::wstring label = itemLabel(i);
        DrawTextW(dc, label.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, old);
    DeleteObject(font);
    EndPaint(bar, &ps);
}

LRESULT CALLBACK barProc(HWND bar, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_TIMER:
            if (wp == kPollTimer) poll(bar);
            return 0;
        case WM_MOUSEMOVE: {
            int hot = itemAt(static_cast<short>(LOWORD(lp)));
            if (hot != g.hot) {
                g.hot = hot;
                InvalidateRect(bar, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            onClick(bar, static_cast<short>(LOWORD(lp)));
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            onPaint(bar);
            return 0;
        case WM_DESTROY:
            KillTimer(bar, kPollTimer);
            g = BarState();
            return 0;
        default:
            break;
    }
    return DefWindowProcW(bar, msg, wp, lp);
}

}  // namespace

HWND createTopbar(HINSTANCE inst, HWND parent, HMENU menu) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = barProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kBarClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    g = BarState();
    g.parent = parent;
    g.menu = menu;
    return CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kBarClass, L"", WS_POPUP, 0, 0, kGameScreenWidth,
                           kBarHeight, parent, nullptr, inst, nullptr);
}

void setTopbarEnabled(HWND bar, bool enabled) {
    if (!bar) return;
    g.enabled = enabled;
    if (enabled) {
        SetTimer(bar, kPollTimer, kPollMs, nullptr);
    } else {
        KillTimer(bar, kPollTimer);
        hideBar(bar);
    }
}

}  // namespace win
}  // namespace tdos
