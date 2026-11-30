#include "app.h"

#include <algorithm>

namespace tdos {
namespace win {

namespace {

constexpr int kIdTrackbar0 = 317;  // 317..319 が 速度 / 防御 / 攻撃
constexpr int kSetupW = 480;
constexpr int kSetupH = 430;

HWND makeChild(HWND parent, App& app, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y,
               int w, int h, int id, HFONT font) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr),
                             nullptr);
    if (c) {
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        app.controls.push_back(c);
    }
    return c;
}

void clientSizeOf(HWND hwnd, int& w, int& h) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    w = static_cast<int>(rc.right - rc.left);
    h = static_cast<int>(rc.bottom - rc.top);
}

int allocValue(const StatusAllocation& a, int i) { return i == 0 ? a.speed : (i == 1 ? a.defense : a.attack); }

void refreshAllocation(App& app) {
    for (int i = 0; i < 3; ++i) {
        int v = allocValue(app.setup.allocation, i);
        if (app.trackbar[i] && static_cast<int>(SendMessageW(app.trackbar[i], TBM_GETPOS, 0, 0)) != v) {
            SendMessageW(app.trackbar[i], TBM_SETPOS, TRUE, v);
        }
        if (app.valueLabel[i]) SetWindowTextW(app.valueLabel[i], std::to_wstring(v).c_str());
    }
    if (app.totalLabel) {
        const StatusAllocation& a = app.setup.allocation;
        SetWindowTextW(app.totalLabel, (L"合計 " + std::to_wstring(a.speed + a.defense + a.attack)).c_str());
    }
}

}  // namespace

void destroyScreenControls(App& app) {
    for (HWND c : app.controls) DestroyWindow(c);
    app.controls.clear();
    for (int i = 0; i < 3; ++i) {
        app.trackbar[i] = nullptr;
        app.valueLabel[i] = nullptr;
    }
    app.totalLabel = nullptr;
}

void createTitleControls(HWND hwnd, App& app) {
    int w = 0;
    int h = 0;
    clientSizeOf(hwnd, w, h);
    const int bw = 260;
    const int bh = 48;
    const int gap = 14;
    int x = (w - bw) / 2;
    int y = std::max(h / 6 + 110, 120);
    const wchar_t* labels[3] = {L"OFFLINE", L"ONLINE", L"EXIT"};
    const int ids[3] = {kIdOffline, kIdOnline, kIdExit};
    for (int i = 0; i < 3; ++i) {
        DWORD style = BS_PUSHBUTTON | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        makeChild(hwnd, app, L"BUTTON", labels[i], style, x, y + i * (bh + gap), bw, bh, ids[i], app.midFont);
    }
}

void createSetupControls(HWND hwnd, App& app) {
    int w = 0;
    int h = 0;
    clientSizeOf(hwnd, w, h);
    const int ox = std::max(10, (w - kSetupW) / 2);
    const int oy = std::max(10, (h - kSetupH) / 2);
    HFONT f = app.font;

    // グループ枠「出撃準備」
    makeChild(hwnd, app, L"BUTTON", L"出撃準備", BS_GROUPBOX, ox, oy, kSetupW, 190, 0, f);
    makeChild(hwnd, app, L"STATIC", L"編成", SS_LEFT, ox + 20, oy + 30, 60, 20, 0, f);
    const wchar_t* players[3] = {L"1v1", L"3v3", L"5v5"};
    for (int i = 0; i < 3; ++i) {
        DWORD style = BS_AUTORADIOBUTTON | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        HWND r = makeChild(hwnd, app, L"BUTTON", players[i], style, ox + 90 + i * 80, oy + 26, 70, 24,
                           kIdPlayers0 + i, f);
        if (r && i == app.setup.playersChoice) SendMessageW(r, BM_SETCHECK, BST_CHECKED, 0);
    }
    makeChild(hwnd, app, L"STATIC", L"チート", SS_LEFT, ox + 20, oy + 66, 60, 20, 0, f);
    const wchar_t* cheatLabels[2] = {L"ON", L"OFF"};
    for (int i = 0; i < 2; ++i) {
        DWORD style = BS_AUTORADIOBUTTON | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        HWND r = makeChild(hwnd, app, L"BUTTON", cheatLabels[i], style, ox + 90 + i * 80, oy + 62, 70, 24,
                           i == 0 ? kIdCheatOn : kIdCheatOff, f);
        if (r && (i == 0) == app.setup.nagatoMode) SendMessageW(r, BM_SETCHECK, BST_CHECKED, 0);
    }
    makeChild(hwnd, app, L"STATIC", L"敵のズルと隠しコマンド", SS_LEFT, ox + 250, oy + 66, 220, 20, 0, f);

    makeChild(hwnd, app, L"STATIC", L"味方CPU", SS_LEFT, ox + 20, oy + 104, 65, 20, 0, f);
    makeChild(hwnd, app, L"STATIC", L"敵CPU", SS_LEFT, ox + 20, oy + 142, 65, 20, 0, f);
    const int comboIds[2] = {kIdAllyAi, kIdEnemyAi};
    const int comboSel[2] = {app.setup.allyAi, app.setup.enemyAi};
    for (int i = 0; i < 2; ++i) {
        HWND c = makeChild(hwnd, app, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | (i == 0 ? WS_GROUP : 0),
                           ox + 90, oy + 100 + i * 38, 200, 120, comboIds[i], f);
        if (!c) continue;
        for (int a = 0; a < kAiCount; ++a) {
            SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(widen(aiName(a)).c_str()));
        }
        SendMessageW(c, CB_SETCURSEL, static_cast<WPARAM>(std::max(0, std::min(kAiCount - 1, comboSel[i]))), 0);
    }

    // グループ枠「ステータス」
    const int sy = oy + 200;
    makeChild(hwnd, app, L"BUTTON", L"ステータス", BS_GROUPBOX, ox, sy, kSetupW, 160, 0, f);
    const wchar_t* names[3] = {L"速度", L"防御", L"攻撃"};
    // 上から 攻撃・防御・速度（i は StatusAllocation 側の順 速度・防御・攻撃）。
    for (int row = 0; row < 3; ++row) {
        const int i = 2 - row;
        int y = sy + 24 + row * 34;
        makeChild(hwnd, app, L"STATIC", names[i], SS_LEFT, ox + 20, y + 6, 50, 20, 0, f);
        HWND tb = makeChild(hwnd, app, L"msctls_trackbar32", L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP,
                            ox + 75, y, 320, 30, kIdTrackbar0 + i, f);
        if (tb) {
            SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(tb, TBM_SETTICFREQ, 10, 0);
            SendMessageW(tb, TBM_SETPAGESIZE, 0, 10);
        }
        app.trackbar[i] = tb;
        app.valueLabel[i] = makeChild(hwnd, app, L"STATIC", L"", SS_LEFT, ox + 405, y + 6, 50, 20, 0, f);
    }
    app.totalLabel = makeChild(hwnd, app, L"STATIC", L"", SS_LEFT, ox + 20, sy + 128, 200, 22, 0, f);
    refreshAllocation(app);

    makeChild(hwnd, app, L"BUTTON", L"出撃", BS_DEFPUSHBUTTON | WS_TABSTOP | WS_GROUP, ox, oy + 372, kSetupW, 56,
              kIdStart, app.midFont);
}

void drawTitle(HDC dc, const App& app, int clientW, int clientH) {
    HGDIOBJ old = SelectObject(dc, app.bigFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(20, 20, 40));
    RECT r;
    r.left = 0;
    r.right = clientW;
    r.top = clientH / 6;
    r.bottom = r.top + 70;
    const wchar_t title[] = L"The Day of Sagittarius";
    DrawTextW(dc, title, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, old);
}

void handleSetupCommand(App& app, int id, int code, HWND src) {
    if (id >= kIdPlayers0 && id < kIdPlayers0 + 3 && code == BN_CLICKED) {
        app.setup.playersChoice = id - kIdPlayers0;
    } else if ((id == kIdCheatOn || id == kIdCheatOff) && code == BN_CLICKED) {
        app.setup.nagatoMode = (id == kIdCheatOn);
    } else if ((id == kIdAllyAi || id == kIdEnemyAi) && code == CBN_SELCHANGE) {
        int sel = static_cast<int>(SendMessageW(src, CB_GETCURSEL, 0, 0));
        if (sel < 0 || sel >= kAiCount) return;
        (id == kIdAllyAi ? app.setup.allyAi : app.setup.enemyAi) = sel;
    }
}

void handleSetupScroll(App& app, HWND src) {
    for (int i = 0; i < 3; ++i) {
        if (src != app.trackbar[i] || !src) continue;
        int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
        StatusAllocation a = app.setup.allocation;
        if (i == 0) a.speed = pos;
        if (i == 1) a.defense = pos;
        if (i == 2) a.attack = pos;
        app.setup.allocation = normalizeAllocation(a, i);
        refreshAllocation(app);
        return;
    }
}

}  // namespace win
}  // namespace tdos
