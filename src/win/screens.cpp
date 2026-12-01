#include "app.h"

#include <algorithm>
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
constexpr int kDlgClientH = 448;
constexpr int kStartY = 372;       // 「出撃」ボタンの上端（余白を除く）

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
    EnableWindow(GetDlgItem(dlg, IDOK), isValidAllocation(a) ? TRUE : FALSE);
}

void createSetupControls(HWND dlg, App& app) {
    const int ox = kDlgMargin;
    const int oy = kDlgMargin;
    HFONT f = app.font;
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
    refreshAllocation(dlg, app);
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
    const int w = kGameScreenWidth;
    const int h = kGameScreenHeight;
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
