#include "app.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <vector>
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

// タイトルの四角とボタンの位置（原作の写真から測った割合。画面の左右中央にそろえる）
constexpr int kTitleBtnH = 38;
constexpr COLORREF kTitlePanelColor = RGB(86, 106, 144);
constexpr double kTitleFilterAmount = 0.9;  // 時代フィルターの強さ（Artifact で決めた値）

// 中央の灰青の四角。幅は画面の 14.5%、上端は 61%、高さは 24.5%。
RECT titlePanel(int w, int h) {
    const int pw = w * 145 / 1000;
    RECT r;
    r.left = (w - pw) / 2;
    r.right = r.left + pw;
    r.top = h * 61 / 100;
    r.bottom = r.top + h * 245 / 1000;
    return r;
}

// i 番目（0=START, 1=LOAD, 2=EXIT）のボタンの矩形。START と LOAD は近く、EXIT は少し開ける。
RECT titleButtonRect(int i, int w, int h) {
    const RECT p = titlePanel(w, h);
    const double f[3] = {0.17, 0.45, 0.83};
    const int cy = p.top + static_cast<int>((p.bottom - p.top) * f[i] + 0.5);
    RECT r;
    r.left = p.left + 6;
    r.right = p.right - 6;
    r.top = cy - kTitleBtnH / 2;
    r.bottom = r.top + kTitleBtnH;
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
    const wchar_t* labels[3] = {L"START", L"LOAD", L"EXIT"};
    const int ids[3] = {kIdStart, kIdLoad, kIdExit};
    for (int i = 0; i < 3; ++i) {
        DWORD style = BS_OWNERDRAW | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        const RECT br = titleButtonRect(i, kGameScreenWidth, kGameScreenHeight);
        makeChild(hwnd, app, L"BUTTON", labels[i], style, br.left, br.top, br.right - br.left, br.bottom - br.top,
                  ids[i], app.midFont);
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

HFONT titleFont(int emPx) {
    return CreateFontW(-emPx, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Times New Roman");
}

COLORREF lerpColor(COLORREF a, COLORREF b, double t) {
    t = std::max(0.0, std::min(1.0, t));
    return RGB(static_cast<int>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t + 0.5),
               static_cast<int>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t + 0.5),
               static_cast<int>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t + 0.5));
}

void fillRow(HDC dc, int x0, int x1, int y, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    RECT r = {x0, y, x1, y + 1};
    FillRect(dc, &r, br);
    DeleteObject(br);
}

// 文字の形で切り抜き、その中を行ごとの色で塗る。colorAt は y から色を返す。
template <typename Fn>
void fillTextShape(HDC dc, const wchar_t* text, int x, int baseline, int y0, int y1, int clipX0, int clipX1, Fn colorAt) {
    SaveDC(dc);
    BeginPath(dc);
    TextOutW(dc, x, baseline, text, static_cast<int>(wcslen(text)));
    EndPath(dc);
    SelectClipPath(dc, RGN_COPY);
    for (int y = y0; y < y1; ++y) fillRow(dc, clipX0, clipX1, y, colorAt(y));
    RestoreDC(dc, -1);
}

// 発光する文字: 同じ文字をずらして濃い青から順に重ね、淡い青白で描き、上端に照り返しを足す。
// cy は文字の縦中心（em の真ん中）、align は TA_LEFT か TA_CENTER。
void drawGlowText(HDC dc, const wchar_t* text, int emPx, int x, int cy, UINT align, int spacing, int clientW) {
    HFONT font = titleFont(emPx);
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetTextAlign(dc, align | TA_BASELINE);
    SetTextCharacterExtra(dc, spacing);
    const int baseline = cy + static_cast<int>(emPx * 0.305 + 0.5);
    if (align == TA_CENTER) x += spacing / 2;
    struct Glow {
        int radius;
        COLORREF color;
    };
    const Glow glows[3] = {{6, RGB(14, 34, 96)}, {4, RGB(32, 78, 170)}, {2, RGB(84, 140, 226)}};
    const int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    const COLORREF fill = RGB(220, 239, 255);
    const size_t len = wcslen(text);
    for (const Glow& g : glows) {
        SetTextColor(dc, g.color);
        for (const auto& d : dirs)
            TextOutW(dc, x + d[0] * g.radius, baseline + d[1] * g.radius, text, static_cast<int>(len));
    }
    SetTextColor(dc, fill);
    TextOutW(dc, x, baseline, text, static_cast<int>(len));
    // 上端の照り返し（cy-30 で最も強く、cy+4 で消える）
    fillTextShape(dc, text, x, baseline - 1, cy - 30, cy + 4, 0, clientW, [&](int y) {
        const double alpha = 0.55 * (1.0 - static_cast<double>(y - (cy - 30)) / 34.0);
        return lerpColor(fill, RGB(255, 255, 255), alpha);
    });
    SetTextCharacterExtra(dc, 0);
    SelectObject(dc, oldFont);
    DeleteObject(font);
}

// 背景から前景まで 1 枚の絵に描く（フィルター前）。hotId は光らせるボタンの id（なければ 0）。
void drawTitleScene(HDC dc, const App& app, int clientW, int clientH, int hotId) {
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

    // 星: 固定シードで毎回同じ位置。半分は数か所の群れにかたまる。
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

    SetBkMode(dc, TRANSPARENT);
    // ロゴ: 「THE DAY OF」は左上、「SAGITTARIUS」は左右中央
    drawGlowText(dc, L"THE DAY OF", 40, clientW * 13 / 100, clientH * 235 / 1000, TA_LEFT, 1, clientW);
    drawGlowText(dc, L"SAGITTARIUS", 70, clientW / 2, clientH * 325 / 1000, TA_CENTER, 2, clientW);

    // III: 金色。影を右下にずらし、上から下へ明るい金→暗い金のグラデーション
    {
        HFONT f = titleFont(64);
        HGDIOBJ oldFont = SelectObject(dc, f);
        SetTextAlign(dc, TA_CENTER | TA_BASELINE);
        const int iy = clientH * 46 / 100;
        const int baseline = iy + static_cast<int>(64 * 0.305 + 0.5);
        SetTextColor(dc, RGB(90, 56, 20));
        TextOutW(dc, clientW / 2 + 2, baseline + 2, L"III", 3);
        fillTextShape(dc, L"III", clientW / 2, baseline, iy - 34, iy + 34, 0, clientW, [&](int y) {
            const double t = static_cast<double>(y - (iy - 34)) / 68.0;
            return t < 0.5 ? lerpColor(RGB(255, 240, 184), RGB(217, 168, 78), t * 2.0)
                           : lerpColor(RGB(217, 168, 78), RGB(168, 116, 42), (t - 0.5) * 2.0);
        });
        SelectObject(dc, oldFont);
        DeleteObject(f);
    }

    // 中央の灰青の四角と、上端の照り返し
    const RECT p = titlePanel(clientW, clientH);
    {
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(120, 140, 176));
        HBRUSH brush = CreateSolidBrush(kTitlePanelColor);
        oldPen = SelectObject(dc, pen);
        oldBrush = SelectObject(dc, brush);
        RoundRect(dc, p.left, p.top, p.right, p.bottom, 16, 16);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(pen);
        DeleteObject(brush);
        const int hh = (p.bottom - p.top) * 45 / 100;
        HRGN rg = CreateRoundRectRgn(p.left, p.top, p.right + 1, p.top + hh + 12, 16, 16);
        SaveDC(dc);
        SelectClipRgn(dc, rg);
        for (int y = p.top; y < p.top + hh; ++y)
            fillRow(dc, p.left, p.right, y, lerpColor(kTitlePanelColor, RGB(255, 255, 255), 0.22 * (1.0 - static_cast<double>(y - p.top) / hh)));
        RestoreDC(dc, -1);
        DeleteObject(rg);
        fillRow(dc, p.left + 8, p.right - 8, p.top + 1, lerpColor(kTitlePanelColor, RGB(255, 255, 255), 0.35));
    }

    // START / LOAD / EXIT: 各ボタンの矩形の左右中央。文字の高さ（大文字）が矩形の縦中央に来るようにする。
    {
        HFONT f = titleFont(27);
        HGDIOBJ oldFont = SelectObject(dc, f);
        SetTextAlign(dc, TA_CENTER | TA_BASELINE);
        SetTextCharacterExtra(dc, 1);
        const wchar_t* labels[3] = {L"START", L"LOAD", L"EXIT"};
        const int ids[3] = {kIdStart, kIdLoad, kIdExit};
        for (int i = 0; i < 3; ++i) {
            const RECT r = titleButtonRect(i, clientW, clientH);
            const bool hot = ids[i] == hotId;
            if (hot) {
                HBRUSH br = CreateSolidBrush(RGB(102, 124, 164));
                FillRect(dc, &r, br);
                DeleteObject(br);
            }
            const int cx = (r.left + r.right) / 2;
            const int by = (r.top + r.bottom) / 2 + static_cast<int>(27 * 0.33 + 0.5);
            SetTextColor(dc, RGB(30, 40, 66));
            TextOutW(dc, cx + 1, by + 1, labels[i], static_cast<int>(wcslen(labels[i])));
            SetTextColor(dc, hot ? RGB(255, 226, 150) : RGB(240, 244, 255));
            TextOutW(dc, cx, by, labels[i], static_cast<int>(wcslen(labels[i])));
        }
        SetTextCharacterExtra(dc, 0);
        SelectObject(dc, oldFont);
        DeleteObject(f);
    }

    // 注記
    SetTextAlign(dc, TA_LEFT | TA_TOP);
    HGDIOBJ oldFont = SelectObject(dc, app.font);
    SetTextColor(dc, RGB(190, 200, 220));
    RECT note = {0, clientH * 965 / 1000 - 10, clientW, clientH * 965 / 1000 + 10};
    DrawTextW(dc, L"ファンメイド・非公式の作品です", -1, &note, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
}

double hash01(int x, int y) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393u + static_cast<unsigned int>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xFFFFFFu) / 16777216.0;
}

int clamp255(double v) { return v < 0 ? 0 : (v > 255 ? 255 : static_cast<int>(v + 0.5)); }

// 平成初期のディスプレイをカメラで撮ったような質感。px は 0x00RRGGBB の W×H、a は強さ（0〜1）。
void applyTitleFilter(unsigned int* px, int W, int H, double a) {
    auto ch = [](unsigned int v, int c) { return static_cast<int>((v >> (16 - 8 * c)) & 255u); };
    auto pack = [](int r, int g, int b) {
        return (static_cast<unsigned int>(r) << 16) | (static_cast<unsigned int>(g) << 8) | static_cast<unsigned int>(b);
    };
    const size_t n = static_cast<size_t>(W) * H;
    std::vector<unsigned int> tmp(px, px + n);
    // 横方向のぼかし
    const double wx = 0.35 * a;
    for (int y = 1; y < H - 1; ++y)
        for (int x = 1; x < W - 1; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            int c[3];
            for (int k = 0; k < 3; ++k) c[k] = clamp255(ch(tmp[i], k) * (1 - 2 * wx) + (ch(tmp[i - 1], k) + ch(tmp[i + 1], k)) * wx);
            px[i] = pack(c[0], c[1], c[2]);
        }
    // 赤を右へ、青を左へずらす
    tmp.assign(px, px + n);
    const int sh = static_cast<int>(1 + a * 1.5 + 0.5);
    for (int y = 0; y < H; ++y)
        for (int x = sh; x < W - sh; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            px[i] = pack(ch(tmp[i - sh], 0), ch(tmp[i], 1), ch(tmp[i + sh], 2));
        }
    // 8×8 のブロック状の劣化
    const double bk = 0.18 * a;
    for (int by = 0; by + 8 <= H; by += 8)
        for (int bx = 0; bx + 8 <= W; bx += 8) {
            double s[3] = {0, 0, 0};
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    for (int k = 0; k < 3; ++k) s[k] += ch(px[static_cast<size_t>(by + y) * W + bx + x], k);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x) {
                    unsigned int& v = px[static_cast<size_t>(by + y) * W + bx + x];
                    int c[3];
                    for (int k = 0; k < 3; ++k) c[k] = clamp255(ch(v, k) * (1 - bk) + s[k] / 64.0 * bk);
                    v = pack(c[0], c[1], c[2]);
                }
        }
    // ざらつきと色の段差
    const int q = std::max(2, static_cast<int>(256.0 / (8 + (1 - a) * 56) + 0.5));
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            unsigned int& v = px[static_cast<size_t>(y) * W + x];
            const double nz = (hash01(x, y) - 0.5) * 30 * a;
            int c[3] = {clamp255(ch(v, 0) + nz), clamp255(ch(v, 1) + nz), clamp255(ch(v, 2) + nz * 0.9)};
            for (int k = 0; k < 3; ++k) c[k] = clamp255(static_cast<int>(c[k] / static_cast<double>(q) + 0.5) * q);
            v = pack(c[0], c[1], c[2]);
        }
    // 汚れ: 茶色のシミとほこり
    unsigned int seed = 9u;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) / 16777216.0;
    };
    auto blend = [&](int x, int y, int r, int g, int b, double al) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        unsigned int& v = px[static_cast<size_t>(y) * W + x];
        v = pack(clamp255(ch(v, 0) * (1 - al) + r * al), clamp255(ch(v, 1) * (1 - al) + g * al),
                 clamp255(ch(v, 2) * (1 - al) + b * al));
    };
    for (int k = 0; k < 5; ++k) {
        const double cx = rnd() * W, cy = rnd() * H, rad = 50 + rnd() * 100;
        for (int y = static_cast<int>(cy - rad); y <= static_cast<int>(cy + rad); ++y)
            for (int x = static_cast<int>(cx - rad); x <= static_cast<int>(cx + rad); ++x) {
                const double d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
                if (d < rad) blend(x, y, 120, 90, 50, 0.18 * a * (1 - d / rad));
            }
    }
    const int dust = static_cast<int>(120 * a + 0.5);
    for (int k = 0; k < dust; ++k) {
        const bool light = rnd() < 0.6;
        const int x0 = static_cast<int>(rnd() * W), y0 = static_cast<int>(rnd() * H);
        const double s = 1 + rnd() * 2;
        const int sw = std::max(1, static_cast<int>(s)), shh = std::max(1, static_cast<int>(s * (0.5 + rnd())));
        for (int y = 0; y < shh; ++y)
            for (int x = 0; x < sw; ++x)
                if (light) blend(x0 + x, y0 + y, 235, 235, 225, 0.6);
                else blend(x0 + x, y0 + y, 5, 5, 5, 0.6);
    }
    // 走査線と四隅の暗がり
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            double dark = 0;
            if (y % 3 == 0) dark = 0.10 * a;
            const double d = std::sqrt((x - W / 2.0) * (x - W / 2.0) + (y - H / 2.0) * (y - H / 2.0));
            const double t = std::max(0.0, std::min(1.0, (d - 0.38 * H) / (0.52 * H)));
            dark = 1 - (1 - dark) * (1 - 0.6 * a * t);
            if (dark <= 0) continue;
            unsigned int& v = px[static_cast<size_t>(y) * W + x];
            v = pack(clamp255(ch(v, 0) * (1 - dark)), clamp255(ch(v, 1) * (1 - dark)), clamp255(ch(v, 2) * (1 - dark)));
        }
}

// フィルターをかけ終えた絵を、光るボタンごとに（なし・START・LOAD・EXIT）1 枚ずつ作って使い回す。
HBITMAP titleVariant(HDC ref, const App& app, int w, int h) {
    static HBITMAP cache[4] = {};
    static int cw = 0, chh = 0;
    if (cw != w || chh != h) {
        for (HBITMAP& b : cache) {
            if (b) DeleteObject(b);
            b = nullptr;
        }
        cw = w;
        chh = h;
    }
    const int hot = app.hotButton;
    const int idx = hot == kIdStart ? 1 : (hot == kIdLoad ? 2 : (hot == kIdExit ? 3 : 0));
    if (cache[idx]) return cache[idx];
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(ref, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) return nullptr;
    HDC mem = CreateCompatibleDC(ref);
    HGDIOBJ old = SelectObject(mem, bmp);
    drawTitleScene(mem, app, w, h, hot);
    GdiFlush();
    applyTitleFilter(static_cast<unsigned int*>(bits), w, h, kTitleFilterAmount);
    SelectObject(mem, old);
    DeleteDC(mem);
    cache[idx] = bmp;
    return bmp;
}

}  // namespace

void drawTitle(HDC dc, const App& app, int clientW, int clientH) {
    HBITMAP bmp = titleVariant(dc, app, clientW, clientH);
    if (!bmp) return;
    HDC src = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(src, bmp);
    BitBlt(dc, 0, 0, clientW, clientH, src, 0, 0, SRCCOPY);
    SelectObject(src, old);
    DeleteDC(src);
}

void drawTitleButton(const DRAWITEMSTRUCT& di, const App& app) {
    if (di.CtlType != ODT_BUTTON) return;
    const int i = di.CtlID == static_cast<UINT>(kIdStart) ? 0 : (di.CtlID == static_cast<UINT>(kIdLoad) ? 1 : 2);
    const RECT r = titleButtonRect(i, kGameScreenWidth, kGameScreenHeight);
    HBITMAP bmp = titleVariant(di.hDC, app, kGameScreenWidth, kGameScreenHeight);
    if (bmp) {
        HDC src = CreateCompatibleDC(di.hDC);
        HGDIOBJ old = SelectObject(src, bmp);
        BitBlt(di.hDC, di.rcItem.left, di.rcItem.top, r.right - r.left, r.bottom - r.top, src, r.left, r.top, SRCCOPY);
        SelectObject(src, old);
        DeleteDC(src);
    }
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
