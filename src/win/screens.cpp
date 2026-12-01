#include "app.h"

#include <algorithm>
#include <initializer_list>
#include <string>

#include "core/rules.h"
#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdTrackbar0 = 317;  // 317..319 が 速度 / 防御 / 攻撃
constexpr int kIdValue0 = 330;     // 330..332 が 各スライダーの数値
constexpr int kIdTotal = 333;      // 「合計 N」
constexpr int kDlgMargin = 10;     // ダイアログのクライアント領域の余白
constexpr int kDlgContentW = 480;  // 部品を置く幅
constexpr int kDlgClientW = kDlgContentW + kDlgMargin * 2;
constexpr int kTabH = 32;          // 上部のタブ（OFFLINE / ONLINE）の高さ
constexpr int kDlgClientH = 448 + kTabH;
constexpr int kStartY = 372;       // 「出撃」ボタンの上端（部品の原点から）

// タイトルのパネルとボタンの寸法
constexpr int kTitlePanelPad = 18;
constexpr int kTitleBtnW = 244;
constexpr int kTitleBtnH = 46;
constexpr int kTitleBtnGap = 10;
constexpr COLORREF kTitlePanelColor = RGB(78, 98, 128);

// 中央下の角丸パネルの矩形（クライアントの大きさから決めるので、どの大きさでも中央に収まる）
RECT titlePanel(int w, int h) {
    const int pw = kTitleBtnW + kTitlePanelPad * 2;
    const int ph = kTitleBtnH * 3 + kTitleBtnGap * 2 + kTitlePanelPad * 2;
    RECT r;
    r.left = (w - pw) / 2;
    r.right = r.left + pw;
    r.bottom = h - 52;
    r.top = r.bottom - ph;
    return r;
}

HWND createChild(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h,
                 int id, HFONT font) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr),
                             nullptr);
    if (c) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return c;
}

// タイトルの部品。画面を切り替えるときにまとめて壊すため、app.controls に覚える。
HWND makeChild(HWND parent, App& app, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y,
               int w, int h, int id, HFONT font) {
    HWND c = createChild(parent, cls, text, style, x, y, w, h, id, font);
    if (c) app.controls.push_back(c);
    return c;
}

int allocValue(const StatusAllocation& a, int i) { return i == 0 ? a.speed : (i == 1 ? a.defense : a.attack); }

// スライダー・数値・合計の表示を setup.allocation に合わせ、合計が 100 のときだけ「出撃」を押せるようにする。
void refreshAllocation(HWND dlg, const App& app) {
    for (int i = 0; i < 3; ++i) {
        const int v = allocValue(app.setup.allocation, i);
        HWND tb = GetDlgItem(dlg, kIdTrackbar0 + i);
        if (tb && static_cast<int>(SendMessageW(tb, TBM_GETPOS, 0, 0)) != v) SendMessageW(tb, TBM_SETPOS, TRUE, v);
        SetDlgItemTextW(dlg, kIdValue0 + i, std::to_wstring(v).c_str());
    }
    const StatusAllocation& a = app.setup.allocation;
    SetDlgItemTextW(dlg, kIdTotal, (L"合計 " + std::to_wstring(a.speed + a.defense + a.attack)).c_str());
    // ONLINE ページを見ている間は出撃できない
    HWND tab = GetDlgItem(dlg, kIdSetupTab);
    const bool offlinePage = !tab || TabCtrl_GetCurSel(tab) == 0;
    EnableWindow(GetDlgItem(dlg, IDOK), (isValidAllocation(a) && offlinePage) ? TRUE : FALSE);
}

// タブの選択に合わせて部品を出し分ける。OFFLINE ページ = タブと出撃ボタン以外の部品、ONLINE ページ = 準備中の文だけ。
void showSetupPage(HWND dlg, const App& app) {
    HWND tab = GetDlgItem(dlg, kIdSetupTab);
    const bool offline = !tab || TabCtrl_GetCurSel(tab) == 0;
    for (HWND c = GetWindow(dlg, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        const int id = GetDlgCtrlID(c);
        if (id == kIdSetupTab || id == IDOK) continue;
        ShowWindow(c, (id == kIdOnlineText) != offline ? SW_SHOW : SW_HIDE);
    }
    refreshAllocation(dlg, app);
}

void createSetupControls(HWND dlg, App& app) {
    const int ox = kDlgMargin;
    const int oy = kDlgMargin + kTabH;  // タブの下から部品を置く
    HFONT f = app.font;

    HWND tab = createChild(dlg, WC_TABCONTROLW, L"", TCS_TABS | WS_TABSTOP | WS_GROUP, ox, kDlgMargin, kDlgContentW,
                           kTabH - 4, kIdSetupTab, f);
    if (tab) {
        const wchar_t* tabNames[2] = {L"OFFLINE", L"ONLINE"};
        for (int i = 0; i < 2; ++i) {
            TCITEMW item = {};
            item.mask = TCIF_TEXT;
            item.pszText = const_cast<wchar_t*>(tabNames[i]);
            SendMessageW(tab, TCM_INSERTITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
        }
    }
    createChild(dlg, L"STATIC", L"ONLINE 対戦は準備中です", SS_CENTER, ox, oy + 120, kDlgContentW, 40, kIdOnlineText,
                app.midFont);
    const int sy = oy + 200;  // 枠「ステータス」の上端

    // 2 つの枠（先に作って、中の部品を上に重ねる）
    createChild(dlg, L"BUTTON", L"出撃準備", BS_GROUPBOX, ox, oy, kDlgContentW, 190, 0, f);
    createChild(dlg, L"BUTTON", L"ステータス", BS_GROUPBOX, ox, sy, kDlgContentW, 160, 0, f);

    createChild(dlg, L"STATIC", L"編成", SS_LEFT, ox + 20, oy + 30, 60, 20, 0, f);
    const wchar_t* players[3] = {L"1v1", L"3v3", L"5v5"};
    for (int i = 0; i < 3; ++i) {
        DWORD style = BS_AUTORADIOBUTTON | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        HWND r = createChild(dlg, L"BUTTON", players[i], style, ox + 90 + i * 80, oy + 26, 70, 24,
                             kIdPlayers0 + i, f);
        if (r && i == app.setup.playersChoice) SendMessageW(r, BM_SETCHECK, BST_CHECKED, 0);
    }
    createChild(dlg, L"STATIC", L"チート", SS_LEFT, ox + 20, oy + 66, 60, 20, 0, f);
    const wchar_t* cheatLabels[2] = {L"ON", L"OFF"};
    for (int i = 0; i < 2; ++i) {
        DWORD style = BS_AUTORADIOBUTTON | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        HWND r = createChild(dlg, L"BUTTON", cheatLabels[i], style, ox + 90 + i * 80, oy + 62, 70, 24,
                             i == 0 ? kIdCheatOn : kIdCheatOff, f);
        if (r && (i == 0) == app.setup.nagatoMode) SendMessageW(r, BM_SETCHECK, BST_CHECKED, 0);
    }
    createChild(dlg, L"STATIC", L"敵のズルと隠しコマンド", SS_LEFT, ox + 250, oy + 66, 220, 20, 0, f);

    createChild(dlg, L"STATIC", L"味方CPU", SS_LEFT, ox + 20, oy + 104, 65, 20, 0, f);
    createChild(dlg, L"STATIC", L"敵CPU", SS_LEFT, ox + 20, oy + 142, 65, 20, 0, f);
    const int comboIds[2] = {kIdAllyAi, kIdEnemyAi};
    const int comboSel[2] = {app.setup.allyAi, app.setup.enemyAi};
    for (int i = 0; i < 2; ++i) {
        HWND c = createChild(dlg, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | (i == 0 ? WS_GROUP : 0),
                             ox + 90, oy + 100 + i * 38, 200, 120, comboIds[i], f);
        if (!c) continue;
        for (int a = 0; a < kAiCount; ++a) {
            SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(widen(aiName(a)).c_str()));
        }
        SendMessageW(c, CB_SETCURSEL, static_cast<WPARAM>(std::max(0, std::min(kAiCount - 1, comboSel[i]))), 0);
    }

    const wchar_t* names[3] = {L"速度", L"防御", L"攻撃"};
    // 上から 攻撃・防御・速度（i は StatusAllocation 側の順 速度・防御・攻撃）。
    for (int row = 0; row < 3; ++row) {
        const int i = 2 - row;
        const int y = sy + 24 + row * 34;
        createChild(dlg, L"STATIC", names[i], SS_LEFT, ox + 20, y + 6, 50, 20, 0, f);
        HWND tb = createChild(dlg, L"msctls_trackbar32", L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP,
                              ox + 75, y, 320, 30, kIdTrackbar0 + i, f);
        if (tb) {
            SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(tb, TBM_SETTICFREQ, 10, 0);
            SendMessageW(tb, TBM_SETPAGESIZE, 0, 10);
        }
        createChild(dlg, L"STATIC", L"", SS_LEFT, ox + 405, y + 6, 50, 20, kIdValue0 + i, f);
    }
    createChild(dlg, L"STATIC", L"", SS_LEFT, ox + 20, sy + 128, 90, 22, kIdTotal, f);
    createChild(dlg, L"BUTTON", L"リセット", BS_PUSHBUTTON | WS_TABSTOP, ox + 390, sy + 124, 80, 28,
                kIdResetAlloc, f);

    createChild(dlg, L"BUTTON", L"出撃", BS_DEFPUSHBUTTON | WS_TABSTOP | WS_GROUP, ox, oy + kStartY, kDlgContentW, 56,
                IDOK, app.midFont);
    showSetupPage(dlg, app);  // OFFLINE ページを表示（ONLINE の文は隠す）
}

// ラジオ・コンボ・リセットの通知。
void handleSetupCommand(HWND dlg, App& app, int id, int code, HWND src) {
    if (id >= kIdPlayers0 && id < kIdPlayers0 + 3 && code == BN_CLICKED) {
        app.setup.playersChoice = id - kIdPlayers0;
    } else if (id == kIdResetAlloc && code == BN_CLICKED) {
        app.setup.allocation = SetupConfig().allocation;  // 速度30・防御30・攻撃40
        refreshAllocation(dlg, app);
    } else if ((id == kIdCheatOn || id == kIdCheatOff) && code == BN_CLICKED) {
        app.setup.nagatoMode = (id == kIdCheatOn);
    } else if ((id == kIdAllyAi || id == kIdEnemyAi) && code == CBN_SELCHANGE) {
        int sel = static_cast<int>(SendMessageW(src, CB_GETCURSEL, 0, 0));
        if (sel < 0 || sel >= kAiCount) return;
        (id == kIdAllyAi ? app.setup.allyAi : app.setup.enemyAi) = sel;
    }
}

// トラックバーの操作。src は通知元のトラックバー。
void handleSetupScroll(HWND dlg, App& app, HWND src) {
    const int i = GetDlgCtrlID(src) - kIdTrackbar0;
    if (!src || i < 0 || i >= 3) return;
    const int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
    StatusAllocation a = app.setup.allocation;
    if (i == 0) a.speed = pos;
    if (i == 1) a.defense = pos;
    if (i == 2) a.attack = pos;
    app.setup.allocation = a;  // 他の 2 つは動かさない。合計が 100 でなければ出撃できない
    refreshAllocation(dlg, app);
}

INT_PTR CALLBACK setupDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            App* a = reinterpret_cast<App*>(lp);
            // クライアント領域を固定の大きさにして、親ウィンドウの中央に置く
            RECT rc = {0, 0, kDlgClientW, kDlgClientH};
            AdjustWindowRectEx(&rc, static_cast<DWORD>(GetWindowLongPtrW(dlg, GWL_STYLE)), FALSE,
                               static_cast<DWORD>(GetWindowLongPtrW(dlg, GWL_EXSTYLE)));
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            RECT pr = {0, 0, 0, 0};
            GetWindowRect(GetParent(dlg), &pr);
            SetWindowPos(dlg, nullptr, pr.left + ((pr.right - pr.left) - w) / 2, pr.top + ((pr.bottom - pr.top) - h) / 2,
                         w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            createSetupControls(dlg, *a);
            return TRUE;
        }
        case WM_CTLCOLORSTATIC: {
            if (!app) return FALSE;  // WM_INITDIALOG より前
            // ラベルの背景をダイアログの灰色に合わせる。合計が 100 を超えたときは「合計」だけ赤字
            HDC cdc = reinterpret_cast<HDC>(wp);
            SetBkColor(cdc, GetSysColor(COLOR_BTNFACE));
            const StatusAllocation& al = app->setup.allocation;
            const bool over = reinterpret_cast<HWND>(lp) == GetDlgItem(dlg, kIdTotal) &&
                              al.speed + al.defense + al.attack > 100;
            SetTextColor(cdc, over ? RGB(220, 0, 0) : GetSysColor(COLOR_WINDOWTEXT));
            return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_BTNFACE));
        }
        case WM_NOTIFY: {
            const NMHDR* nh = reinterpret_cast<const NMHDR*>(lp);
            if (app && nh && nh->idFrom == static_cast<UINT_PTR>(kIdSetupTab) && nh->code == TCN_SELCHANGE)
                showSetupPage(dlg, *app);
            return TRUE;
        }
        case WM_HSCROLL:
            handleSetupScroll(dlg, *app, reinterpret_cast<HWND>(lp));
            return TRUE;
        case WM_RBUTTONDOWN:
            EndDialog(dlg, IDCANCEL);  // 右クリックでタイトルへ戻る
            return TRUE;
        case WM_CLOSE:
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        case WM_COMMAND: {
            const int id = static_cast<int>(LOWORD(wp));
            if (id == IDOK) {
                if (isValidAllocation(app->setup.allocation)) EndDialog(dlg, IDOK);
                return TRUE;
            }
            if (id == IDCANCEL) {
                EndDialog(dlg, IDCANCEL);
                return TRUE;
            }
            handleSetupCommand(dlg, *app, id, static_cast<int>(HIWORD(wp)), reinterpret_cast<HWND>(lp));
            return TRUE;
        }
        default:
            return FALSE;
    }
}

}  // namespace

void destroyScreenControls(App& app) {
    for (HWND c : app.controls) DestroyWindow(c);
    app.controls.clear();
}

void createTitleControls(HWND hwnd, App& app) {
    app.hotButton = 0;
    const RECT p = titlePanel(kGameScreenWidth, kGameScreenHeight);
    const wchar_t* labels[3] = {L"START", L"LOAD", L"EXIT"};
    const int ids[3] = {kIdStart, kIdLoad, kIdExit};
    for (int i = 0; i < 3; ++i) {
        DWORD style = BS_OWNERDRAW | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        makeChild(hwnd, app, L"BUTTON", labels[i], style, p.left + kTitlePanelPad,
                  p.top + kTitlePanelPad + i * (kTitleBtnH + kTitleBtnGap), kTitleBtnW, kTitleBtnH, ids[i],
                  app.midFont);
    }
}

void drawTitleScene(HDC dc, const App& app, int clientW, int clientH) {
    // 背景: 黒から濃紺への縦グラデーション
    for (int y = 0; y < clientH; y += 2) {
        const int t = y * 255 / std::max(1, clientH - 1);
        HBRUSH br = CreateSolidBrush(RGB(t * 6 / 255, t * 14 / 255, 8 + t * 52 / 255));
        RECT row = {0, y, clientW, y + 2};
        FillRect(dc, &row, br);
        DeleteObject(br);
    }
    // 星: 固定シードの線形合同法で、毎回同じ位置・明るさ
    unsigned int seed = 20240611u;
    auto next = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    for (int i = 0; i < 170; ++i) {
        const int x = static_cast<int>(next() % static_cast<unsigned>(std::max(1, clientW)));
        const int y = static_cast<int>(next() % static_cast<unsigned>(std::max(1, clientH)));
        const int b = 80 + static_cast<int>(next() % 176u);
        const int size = b > 240 ? 3 : (b > 200 ? 2 : 1);
        SetDCBrushColor(dc, RGB(b, b, std::min(255, b + 25)));
        Rectangle(dc, x, y, x + size + 1, y + size + 1);  // NULL_PEN なので size 四方に塗られる
    }
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);

    // ロゴ: 2 行。同じ文字をずらして薄い青で重ね、最後に白で描く（発光）
    HFONT logo1 = CreateFontW(52, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Times New Roman");
    HFONT logo2 = CreateFontW(88, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Times New Roman");
    SetBkMode(dc, TRANSPARENT);
    struct Line {
        const wchar_t* text;
        HFONT font;
        int top;
        int height;
    };
    const int top = std::max(20, clientH / 8);
    const Line lines[2] = {{L"THE DAY OF", logo1, top, 60}, {L"SAGITTARIUS", logo2, top + 62, 100}};
    struct Glow {
        int radius;
        COLORREF color;
    };
    const Glow glows[3] = {{6, RGB(16, 32, 96)}, {4, RGB(36, 72, 160)}, {2, RGB(90, 150, 230)}};
    const int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    for (const Line& ln : lines) {
        HGDIOBJ oldFont = SelectObject(dc, ln.font);
        for (const Glow& g : glows) {
            SetTextColor(dc, g.color);
            for (const auto& d : dirs) {
                RECT r = {d[0] * g.radius, ln.top + d[1] * g.radius, clientW + d[0] * g.radius,
                          ln.top + ln.height + d[1] * g.radius};
                DrawTextW(dc, ln.text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
            }
        }
        SetTextColor(dc, RGB(230, 244, 255));
        RECT r = {0, ln.top, clientW, ln.top + ln.height};
        DrawTextW(dc, ln.text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        SelectObject(dc, oldFont);
    }
    DeleteObject(logo1);
    DeleteObject(logo2);

    // 中央下の灰青の角丸パネル（ボタンはこの上に重なる）
    const RECT p = titlePanel(clientW, clientH);
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(150, 172, 204));
    HBRUSH brush = CreateSolidBrush(kTitlePanelColor);
    oldPen = SelectObject(dc, pen);
    oldBrush = SelectObject(dc, brush);
    RoundRect(dc, p.left, p.top, p.right, p.bottom, 24, 24);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    // 注記
    HFONT noteFont = CreateFontW(20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"MS Gothic");
    HGDIOBJ oldFont = SelectObject(dc, noteFont);
    SetTextColor(dc, RGB(130, 145, 175));
    RECT note = {0, clientH - 40, clientW, clientH - 12};
    DrawTextW(dc, L"ファンメイド・非公式の作品です", -1, &note, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
    DeleteObject(noteFont);
}

// 半分の解像度の別バッファに drawFn で描き、最近傍で 2 倍に引き伸ばして dst に転送する（古い PC ゲームの粗い画質）。
// 描く側は元の座標のまま書ける（MM_ISOTROPIC で縮小）。
template <typename Fn>
void drawCoarse(HDC dst, int x, int y, int w, int h, Fn drawFn) {
    const int lw = std::max(1, w / 2);
    const int lh = std::max(1, h / 2);
    HDC low = CreateCompatibleDC(dst);
    HBITMAP bmp = CreateCompatibleBitmap(dst, lw, lh);
    HGDIOBJ oldBmp = SelectObject(low, bmp);
    SetMapMode(low, MM_ISOTROPIC);
    SetWindowExtEx(low, w, h, nullptr);
    SetViewportExtEx(low, lw, lh, nullptr);
    drawFn(low);
    SetMapMode(low, MM_TEXT);
    SetStretchBltMode(dst, COLORONCOLOR);
    StretchBlt(dst, x, y, w, h, low, 0, 0, lw, lh, SRCCOPY);
    SelectObject(low, oldBmp);
    DeleteObject(bmp);
    DeleteDC(low);
}

void drawTitle(HDC dc, const App& app, int clientW, int clientH) {
    drawCoarse(dc, 0, 0, clientW, clientH, [&](HDC low) { drawTitleScene(low, app, clientW, clientH); });
}

void drawTitleButton(const DRAWITEMSTRUCT& di, const App& app) {
    if (di.CtlType != ODT_BUTTON) return;
    const bool hot = static_cast<int>(di.CtlID) == app.hotButton;
    const bool down = (di.itemState & ODS_SELECTED) != 0;
    const bool focus = (di.itemState & ODS_FOCUS) != 0;
    COLORREF bg = kTitlePanelColor;
    COLORREF fg = RGB(205, 220, 240);
    if (hot) {
        bg = RGB(118, 140, 176);
        fg = RGB(255, 255, 255);
    }
    if (down) bg = RGB(58, 74, 100);
    wchar_t text[32] = {};
    GetWindowTextW(di.hwndItem, text, 32);
    const int w = di.rcItem.right - di.rcItem.left;
    const int h = di.rcItem.bottom - di.rcItem.top;
    drawCoarse(di.hDC, di.rcItem.left, di.rcItem.top, w, h, [&](HDC low) {
        HBRUSH br = CreateSolidBrush(bg);
        RECT all = {0, 0, w, h};
        FillRect(low, &all, br);
        DeleteObject(br);
        HFONT f = CreateFontW(30, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"MS Gothic");
        HGDIOBJ oldFont = SelectObject(low, f);
        SetBkMode(low, TRANSPARENT);
        SetTextColor(low, fg);
        RECT r = all;
        DrawTextW(low, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(low, oldFont);
        DeleteObject(f);
        if (focus) {
            RECT fr = all;
            InflateRect(&fr, -6, -6);
            DrawFocusRect(low, &fr);
        }
    });
}

void updateTitleHover(HWND hwnd, App& app) {
    int hot = 0;
    POINT pt;
    if (GetCursorPos(&pt)) {
        HWND h = WindowFromPoint(pt);
        if (h && GetParent(h) == hwnd) {
            const int id = GetDlgCtrlID(h);
            if (id == kIdStart || id == kIdLoad || id == kIdExit) hot = id;
        }
    }
    if (hot == app.hotButton) return;
    const int old = app.hotButton;
    app.hotButton = hot;
    for (int id : {old, hot}) {
        HWND b = id ? GetDlgItem(hwnd, id) : nullptr;
        if (b) InvalidateRect(b, nullptr, FALSE);
    }
}

bool showSetupDialog(HWND owner, App& app) {
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(0);  // 部品は WM_INITDIALOG で作る
    t.word(0);
    t.word(0);
    t.word(100);  // 大きさは WM_INITDIALOG で決め直す
    t.word(100);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"出撃準備");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, setupDialogProc,
                                   reinterpret_cast<LPARAM>(&app)) == IDOK;
}

}  // namespace win
}  // namespace tdos
