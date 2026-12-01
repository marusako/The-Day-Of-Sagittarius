#include "app.h"

#include <algorithm>
#include <cmath>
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

// タイトルのパネルとボタンの寸法（原作のタイトル画面の写真に合わせた、小さな灰青の四角）
constexpr int kTitlePanelPad = 12;
constexpr int kTitleBtnW = 112;
constexpr int kTitleBtnH = 38;
constexpr int kTitleBtnGap = 6;
constexpr COLORREF kTitlePanelColor = RGB(86, 106, 144);

// 中央の灰青のパネルの矩形。上端は画面の高さの 61%（800×600 なら y=366）。
RECT titlePanel(int w, int h) {
    const int pw = kTitleBtnW + kTitlePanelPad * 2;
    const int ph = kTitleBtnH * 3 + kTitleBtnGap * 2 + kTitlePanelPad * 2;
    RECT r;
    r.left = (w - pw) / 2;
    r.right = r.left + pw;
    r.top = h * 61 / 100;
    r.bottom = r.top + ph;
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

namespace {

// 星雲の背景（紺の地に青と茶のぼんやりした雲）。大きさが変わったときだけ作り直す。
HBITMAP makeNebula(HDC dc, int w, int h) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) return bmp;
    struct Blob {
        double x, y, rx, ry;  // 中心と広がり（画面に対する割合）
        int r, g, b;          // 足す色
    };
    const Blob blobs[] = {
        {0.18, 0.62, 0.30, 0.22, 10, 34, 70},  {0.72, 0.30, 0.28, 0.20, 8, 30, 66},  {0.50, 0.78, 0.35, 0.18, 14, 44, 86},
        {0.88, 0.70, 0.22, 0.20, 10, 36, 76},  {0.10, 0.20, 0.20, 0.18, 34, 22, 20}, {0.62, 0.12, 0.26, 0.14, 38, 26, 22},
        {0.35, 0.40, 0.18, 0.16, 30, 20, 18},  {0.92, 0.15, 0.16, 0.20, 30, 20, 18}, {0.45, 0.55, 0.22, 0.14, 12, 40, 80},
    };
    unsigned int* px = static_cast<unsigned int*>(bits);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double r = 4, g = 9, b = 20;  // 地の色
            const double fx = static_cast<double>(x) / w;
            const double fy = static_cast<double>(y) / h;
            for (const Blob& bl : blobs) {
                const double dx = (fx - bl.x) / bl.rx;
                const double dy = (fy - bl.y) / bl.ry;
                const double k = std::exp(-(dx * dx + dy * dy));
                r += bl.r * k;
                g += bl.g * k;
                b += bl.b * k;
            }
            const int ir = std::min(255, static_cast<int>(r));
            const int ig = std::min(255, static_cast<int>(g));
            const int ib = std::min(255, static_cast<int>(b));
            px[y * w + x] = (static_cast<unsigned int>(ir) << 16) | (static_cast<unsigned int>(ig) << 8) |
                            static_cast<unsigned int>(ib);
        }
    }
    return bmp;
}

// 発光する文字: 同じ文字をずらして濃い青から順に重ね、最後に淡い青白で描く。
void drawGlowText(HDC dc, const wchar_t* text, HFONT font, int left, int centerY, int height, COLORREF fill) {
    struct Glow {
        int radius;
        COLORREF color;
    };
    const Glow glows[3] = {{6, RGB(14, 34, 96)}, {4, RGB(32, 78, 170)}, {2, RGB(84, 140, 226)}};
    const int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    HGDIOBJ oldFont = SelectObject(dc, font);
    const int top = centerY - height / 2;
    for (const Glow& g : glows) {
        SetTextColor(dc, g.color);
        for (const auto& d : dirs) {
            RECT r = {left + d[0] * g.radius, top + d[1] * g.radius, left + 1200 + d[0] * g.radius,
                      top + height + d[1] * g.radius};
            DrawTextW(dc, text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        }
    }
    SetTextColor(dc, fill);
    RECT r = {left, top, left + 1200, top + height};
    DrawTextW(dc, text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    SelectObject(dc, oldFont);
}

HFONT titleFont(int height) {
    return CreateFontW(height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Times New Roman");
}

}  // namespace

void drawTitle(HDC dc, const App& app, int clientW, int clientH) {
    // 背景: 紺の地に青と茶の星雲
    static HBITMAP nebula = nullptr;
    static int nebW = 0, nebH = 0;
    if (!nebula || nebW != clientW || nebH != clientH) {
        if (nebula) DeleteObject(nebula);
        nebula = makeNebula(dc, clientW, clientH);
        nebW = clientW;
        nebH = clientH;
    }
    if (nebula) {
        HDC src = CreateCompatibleDC(dc);
        HGDIOBJ old = SelectObject(src, nebula);
        BitBlt(dc, 0, 0, clientW, clientH, src, 0, 0, SRCCOPY);
        SelectObject(src, old);
        DeleteDC(src);
    }

    // 星: 固定シードで毎回同じ位置。半分は数か所の群れにかたまる（原作の星のかたまり）。
    unsigned int seed = 20240611u;
    auto next = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    const int clusters[6][2] = {{clientW * 14 / 100, clientH * 30 / 100}, {clientW * 78 / 100, clientH * 24 / 100},
                                {clientW * 22 / 100, clientH * 70 / 100}, {clientW * 70 / 100, clientH * 66 / 100},
                                {clientW * 88 / 100, clientH * 88 / 100}, {clientW * 50 / 100, clientH * 40 / 100}};
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    for (int i = 0; i < 260; ++i) {
        int x, y;
        if (i % 2 == 0) {
            const auto& c = clusters[next() % 6u];
            x = c[0] + static_cast<int>(next() % 91u) - 45 + static_cast<int>(next() % 51u) - 25;
            y = c[1] + static_cast<int>(next() % 71u) - 35 + static_cast<int>(next() % 41u) - 20;
        } else {
            x = static_cast<int>(next() % static_cast<unsigned>(std::max(1, clientW)));
            y = static_cast<int>(next() % static_cast<unsigned>(std::max(1, clientH)));
        }
        const int b = 110 + static_cast<int>(next() % 146u);
        const int size = b > 245 ? 3 : (b > 200 ? 2 : 1);
        SetDCBrushColor(dc, RGB(b, b, std::min(255, b + 20)));
        Rectangle(dc, x, y, x + size + 1, y + size + 1);  // NULL_PEN なので size 四方に塗られる
    }
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);

    // ロゴ: 「THE DAY OF」は左上、「SAGITTARIUS」はその右下にずらし、下に金色の「III」（原作の配置）
    SetBkMode(dc, TRANSPARENT);
    HFONT f1 = titleFont(40);
    HFONT f2 = titleFont(69);
    HFONT f3 = titleFont(64);
    drawGlowText(dc, L"THE DAY OF", f1, clientW * 13 / 100, clientH * 26 / 100, 56, RGB(220, 238, 255));
    drawGlowText(dc, L"SAGITTARIUS", f2, clientW * 215 / 1000, clientH * 35 / 100, 90, RGB(220, 238, 255));
    DeleteObject(f1);
    DeleteObject(f2);
    {
        // III: 金色。影を右下にずらして立体感を出す。
        HGDIOBJ oldFont = SelectObject(dc, f3);
        const int top = clientH * 475 / 1000 - 40;
        RECT sh = {2, top + 2, clientW + 2, top + 80};
        SetTextColor(dc, RGB(90, 56, 20));
        DrawTextW(dc, L"III", -1, &sh, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        RECT hi = {0, top, clientW, top + 80};
        SetTextColor(dc, RGB(226, 184, 100));
        DrawTextW(dc, L"III", -1, &hi, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        SelectObject(dc, oldFont);
        DeleteObject(f3);
    }

    // 中央の灰青の四角（ボタンはこの上に重なる）
    const RECT p = titlePanel(clientW, clientH);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(120, 140, 176));
    HBRUSH brush = CreateSolidBrush(kTitlePanelColor);
    oldPen = SelectObject(dc, pen);
    oldBrush = SelectObject(dc, brush);
    RoundRect(dc, p.left, p.top, p.right, p.bottom, 8, 8);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    // 注記（原作の © の位置）
    HGDIOBJ oldFont = SelectObject(dc, app.font);
    SetTextColor(dc, RGB(190, 200, 220));
    RECT note = {0, clientH * 95 / 100 - 10, clientW, clientH * 95 / 100 + 10};
    DrawTextW(dc, L"ファンメイド・非公式の作品です", -1, &note, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
}

void drawTitleButton(const DRAWITEMSTRUCT& di, const App& app) {
    if (di.CtlType != ODT_BUTTON) return;
    const bool hot = static_cast<int>(di.CtlID) == app.hotButton;
    const bool down = (di.itemState & ODS_SELECTED) != 0;
    // 原作のように枠のない文字だけのボタン。地はパネルと同じ色で、触れると少し明るく、文字が金色になる。
    COLORREF bg = kTitlePanelColor;
    COLORREF fg = RGB(240, 244, 255);
    if (hot) {
        bg = RGB(102, 124, 164);
        fg = RGB(255, 226, 150);
    }
    if (down) bg = RGB(66, 84, 118);
    HBRUSH br = CreateSolidBrush(bg);
    FillRect(di.hDC, &di.rcItem, br);
    DeleteObject(br);
    wchar_t text[32] = {};
    GetWindowTextW(di.hwndItem, text, 32);
    HFONT f = titleFont(26);
    HGDIOBJ oldFont = SelectObject(di.hDC, f);
    SetBkMode(di.hDC, TRANSPARENT);
    RECT r = di.rcItem;
    if (down) OffsetRect(&r, 1, 1);
    RECT sh = r;
    OffsetRect(&sh, 1, 1);
    SetTextColor(di.hDC, RGB(30, 40, 66));
    DrawTextW(di.hDC, text, -1, &sh, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(di.hDC, fg);
    DrawTextW(di.hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(di.hDC, oldFont);
    DeleteObject(f);
    if ((di.itemState & ODS_FOCUS) != 0) {
        RECT fr = di.rcItem;
        InflateRect(&fr, -3, -3);
        DrawFocusRect(di.hDC, &fr);
    }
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
