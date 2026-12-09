#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <vector>
#include <initializer_list>
#include <string>

#include "core/connect_code.h"
#include "core/rules.h"
#include "core/tuning.h"
#include "dialog_template.h"
#include "filter.h"
#include "ice.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdTrackbar0 = 317;  // 317..319 が 速度 / 防御 / 攻撃
constexpr int kIdValue0 = 330;     // 330..332 が 各スライダーの数値
constexpr int kIdTotal = 333;      // 「合計 N」
constexpr int kIdAllocFrame = 334;   // 枠「ステータス」
constexpr int kIdAllocLabel0 = 335;  // 335..337 が 速度 / 防御 / 攻撃 の文字
constexpr int kDlgMargin = 10;     // ダイアログのクライアント領域の余白
constexpr int kDlgContentW = 480;  // 部品を置く幅
constexpr int kDlgClientW = kDlgContentW + kDlgMargin * 2;
constexpr UINT_PTR kOnlineTimerId = 1;        // ONLINE の接続を調べるダイアログのタイマー（100 ms）
constexpr INT_PTR kSetupOnlineStarted = 1001;  // 握手が終わったときの EndDialog の値
constexpr int kTabH = 32;          // 上部のタブ（OFFLINE / ONLINE）の高さ
// 出撃準備の枠の中は、編成（26）の下に CPU の行（62）が入る（開発版も同じ。「開発モード」のチェックは段階 135 で廃止し、開発版は常に開発モード）。
// kCpuRowY: CPU の行の位置（枠の上端から）。kDevRowH: 枠の高さと、その下の部品の縦のずらし量（枠を縮めた分）。
constexpr int kCpuRowY = 62;
constexpr int kDevRowH = -80;
constexpr int kDlgClientH = 448 + kTabH + kDevRowH;
constexpr int kStartY = 372 + kDevRowH;       // 「出撃」ボタンの上端（部品の原点から）
constexpr int kOnlineAllocTop = 234;          // ONLINE ページの枠「ステータス」の上端（部品の原点から）
constexpr int kOnlineStartY = 388;            // ONLINE ページの「出撃」ボタンの上端
constexpr int kOnlineClientH = kDlgMargin + kTabH + kOnlineStartY + 48 + kDlgMargin;  // ONLINE ページのクライアントの高さ

// タイトルの四角とボタンの位置（原作の写真から測った割合。画面の左右中央にそろえる）
constexpr int kTitleBtnH = 38;
constexpr COLORREF kTitlePanelColor = RGB(86, 106, 144);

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

// 「IPアドレスで直接」の画面を出しているか。既定（false）はかんたん接続の画面。
bool onlineIpMode(HWND dlg) { return GetPropW(dlg, L"tdosOnlineIpMode") != nullptr; }

// かんたん接続で「出撃」（つなぐ）を押せる状態にするか。コードができたら true、接続を始めたら・やめたら false。
void setConnectReady(HWND dlg, bool ready) {
    if (ready) SetPropW(dlg, L"tdosOnlineConnectReady", reinterpret_cast<HANDLE>(1));
    else RemovePropW(dlg, L"tdosOnlineConnectReady");
    HWND tab = GetDlgItem(dlg, kIdSetupTab);
    const bool onlinePage = tab && TabCtrl_GetCurSel(tab) != 0;
    if (onlinePage) EnableWindow(GetDlgItem(dlg, IDOK), (ready && !onlineIpMode(dlg)) ? TRUE : FALSE);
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
    // 「出撃」: OFFLINE ページでは出撃。ONLINE ページ（かんたん接続）では「つなぐ」の役で、コードができたあとだけ押せる
    HWND tab = GetDlgItem(dlg, kIdSetupTab);
    const bool offlinePage = !tab || TabCtrl_GetCurSel(tab) == 0;
    const bool connectReady = !onlineIpMode(dlg) && GetPropW(dlg, L"tdosOnlineConnectReady") != nullptr;
    EnableWindow(GetDlgItem(dlg, IDOK), (isValidAllocation(a) && (offlinePage || connectReady)) ? TRUE : FALSE);
}

// ONLINE ページの部品のうち、今の画面（かんたん接続 / IPアドレスで直接）で出すもの。
bool onlineControlShown(HWND dlg, int id) {
    const bool ip = onlineIpMode(dlg);
    if (id == kIdOnlineText || id == kIdOnlineInfo) return true;
    if (id == kIdOnlineModeCode || id == kIdOnlineModeIp) return true;  // 右上の切り替え（ラジオ）
    if (id >= kIdOnlineLabelMyCode && id <= kIdOnlineStopCode) return !ip;
    return ip;  // 相手のIPアドレス・ポート・主催する・参加する・やめる・このPCのアドレス
}

// 接続方式に合わせた説明と、はじめの状況の文。
void setOnlineModeTexts(HWND dlg) {
    const bool code = !onlineIpMode(dlg);
    SetDlgItemTextW(dlg, kIdOnlineInfo,
                    code ? L"友達とコードを送り合ってつなぎます（主催・参加の区別はありません）。コードにはあなたのIPアドレスが入っています。友達以外には見せないでください。"
                         : L"うまくつながらないとき用です。同じWi-Fiの相手には「内部」を、離れた相手には「外部」（IPv6。お互いに必要）を伝えます。");
    SetDlgItemTextW(dlg, kIdOnlineText,
                    code ? L"「コードを作る」を押してください。編成は OFFLINE ページの値を使います。相手と同じバージョンが必要です。"
                         : L"主催する人は「主催する」を押して待ちます。参加する人は、相手のIPアドレスを入れて「参加する」を押します。");
}

// ステータスの配分の部品（枠・文字・スライダー・数値・合計・リセット）。OFFLINE と ONLINE の両方のページに出す。
bool isAllocationId(int id) {
    return id == kIdAllocFrame || (id >= kIdAllocLabel0 && id <= kIdAllocLabel0 + 2) || (id >= kIdTrackbar0 && id <= kIdTrackbar0 + 2) ||
           (id >= kIdValue0 && id <= kIdValue0 + 2) || id == kIdTotal || id == kIdResetAlloc;
}

// 配分の部品を、ページに合わせた位置へ動かす（ONLINE ページは、つなぐ部品の下に少し詰めて置く）。
void placeAllocation(HWND dlg, bool offline) {
    const int ox = kDlgMargin;
    const int oy = kDlgMargin + kTabH;
    const int top = offline ? oy + 200 + kDevRowH : oy + kOnlineAllocTop;
    const int first = offline ? 24 : 22;
    const int pitch = offline ? 34 : 30;
    const int totalY = offline ? 128 : 112;
    const int resetY = offline ? 124 : 108;
    const int frameH = offline ? 160 : 146;
    auto move = [&](int id, int x, int y, int w, int h) {
        if (HWND c = GetDlgItem(dlg, id)) MoveWindow(c, x, y, w, h, TRUE);
    };
    move(kIdAllocFrame, ox, top, kDlgContentW, frameH);
    for (int i = 0; i < 3; ++i) {
        const int y = top + first + (2 - i) * pitch;  // 上から 攻撃・防御・速度
        move(kIdAllocLabel0 + i, ox + 20, y + 6, 50, 20);
        move(kIdTrackbar0 + i, ox + 75, y, 320, 30);
        move(kIdValue0 + i, ox + 405, y + 6, 50, 20);
    }
    move(kIdTotal, ox + 20, top + totalY, 90, 22);
    move(kIdResetAlloc, ox + 390, top + resetY, 80, 28);
}

// ページに合わせて、ダイアログの高さと「出撃」ボタンの位置を合わせる。
void fitSetupPage(HWND dlg, bool offline) {
    const int oy = kDlgMargin + kTabH;
    if (HWND ok = GetDlgItem(dlg, IDOK)) MoveWindow(ok, kDlgMargin, offline ? oy + kStartY : oy + kOnlineStartY, kDlgContentW, offline ? 56 : 48, TRUE);
    RECT rc = {0, 0, kDlgClientW, offline ? kDlgClientH : kOnlineClientH};
    AdjustWindowRectEx(&rc, static_cast<DWORD>(GetWindowLongPtrW(dlg, GWL_STYLE)), FALSE, static_cast<DWORD>(GetWindowLongPtrW(dlg, GWL_EXSTYLE)));
    RECT now;
    GetWindowRect(dlg, &now);
    if (now.bottom - now.top != rc.bottom - rc.top) SetWindowPos(dlg, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// タブの選択に合わせて部品を出し分ける。OFFLINE ページ = タブと出撃ボタン以外の部品、ONLINE ページ = つなぐ部品と配分。
void showSetupPage(HWND dlg, const App& app) {
    HWND tab = GetDlgItem(dlg, kIdSetupTab);
    const bool offline = !tab || TabCtrl_GetCurSel(tab) == 0;
    placeAllocation(dlg, offline);
    fitSetupPage(dlg, offline);
    for (HWND c = GetWindow(dlg, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        const int id = GetDlgCtrlID(c);
        if (id == kIdSetupTab) continue;
        if (isAllocationId(id)) {
            ShowWindow(c, SW_SHOW);
            continue;
        }
        if (id == IDOK) {  // 「出撃」: IP 直接の画面では使い道がないので隠す
            ShowWindow(c, (offline || !onlineIpMode(dlg)) ? SW_SHOW : SW_HIDE);
            continue;
        }
        const bool onlineId = id >= kIdOnlineText && id <= kIdOnlineLast;
        ShowWindow(c, (offline ? !onlineId : (onlineId && onlineControlShown(dlg, id))) ? SW_SHOW : SW_HIDE);
    }
    refreshAllocation(dlg, app);
}

// アドレスの種類の表示（どれを相手に伝えればよいか分かるように）。
std::wstring ipKindLabel(const std::string& ip) {
    if (ip.find(':') != std::string::npos) return L"外部";
    char* rest = nullptr;
    const long a = std::strtol(ip.c_str(), &rest, 10);
    const long b = (rest && *rest == '.') ? std::strtol(rest + 1, nullptr, 10) : -1;
    if (a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31)) return L"内部（家庭内）";
    return L"外部";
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
    RemovePropW(dlg, L"tdosOnlineIpMode");  // はじめはかんたん接続の画面
    RemovePropW(dlg, L"tdosOnlineConnectReady");
    createChild(dlg, L"BUTTON", L"かんたん接続", BS_AUTORADIOBUTTON | WS_TABSTOP | WS_GROUP, ox + 290, oy + 8, 100, 20, kIdOnlineModeCode, f);
    createChild(dlg, L"BUTTON", L"IP直接", BS_AUTORADIOBUTTON, ox + 396, oy + 8, 80, 20, kIdOnlineModeIp, f);
    CheckRadioButton(dlg, kIdOnlineModeCode, kIdOnlineModeIp, kIdOnlineModeCode);
    createChild(dlg, L"STATIC", L"", SS_LEFT, ox + 10, oy + 34, kDlgContentW - 20, 34, kIdOnlineInfo, f);
    // かんたん接続の部品（コードを作る・自分のコード・相手のコード）
    createChild(dlg, L"BUTTON", L"コードを作る", BS_PUSHBUTTON | WS_TABSTOP, ox + 20, oy + 4, 150, 26, kIdOnlineMakeCode, f);
    createChild(dlg, L"BUTTON", L"やめる", BS_PUSHBUTTON | WS_TABSTOP, ox + 180, oy + 4, 90, 26, kIdOnlineStopCode, f);
    createChild(dlg, L"STATIC", L"① あなたのコード（コピーして友達に送る）", SS_LEFT, ox + 20, oy + 72, 440, 18, kIdOnlineLabelMyCode, f);
    createChild(dlg, L"EDIT", L"", WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL, ox + 20, oy + 90, 340, 40, kIdOnlineMyCode, f);
    createChild(dlg, L"BUTTON", L"コピー", BS_PUSHBUTTON | WS_TABSTOP, ox + 370, oy + 90, 90, 26, kIdOnlineCopy, f);
    createChild(dlg, L"STATIC", L"② 相手のコード（貼り付けて「出撃」）", SS_LEFT, ox + 20, oy + 136, 440, 18, kIdOnlineLabelPeerCode, f);
    createChild(dlg, L"EDIT", L"", WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, ox + 20, oy + 154, 340, 40, kIdOnlinePeerCode, f);
    createChild(dlg, L"BUTTON", L"貼り付け", BS_PUSHBUTTON | WS_TABSTOP, ox + 370, oy + 154, 90, 22, kIdOnlinePaste, f);
    {
        // このPCのアドレスを 1 行ずつ、左に種類・右にアドレス（読み取り専用の欄。選んでコピーできる）
        std::vector<std::string> ips = localIpAddresses();
        if (ips.empty()) ips.push_back("");
        for (size_t row = 0; row < ips.size() && row < 3; ++row) {
            const int y = oy + 68 + static_cast<int>(row) * 22;
            const int labelId = row == 0 ? kIdOnlineLabelMine : kIdOnlineLabelMine + 2 * static_cast<int>(row);
            const int editId = labelId + 1;
            const std::wstring kind = ips[row].empty() ? L"IPアドレス" : ipKindLabel(ips[row]);
            const std::wstring text = ips[row].empty() ? L"（取得できませんでした）" : widen(ips[row]);
            createChild(dlg, L"STATIC", kind.c_str(), SS_LEFT, ox + 20, y + 3, 135, 18, labelId, f);
            createChild(dlg, L"EDIT", text.c_str(), WS_BORDER | ES_READONLY | ES_AUTOHSCROLL | WS_TABSTOP, ox + 160, y, 300, 22, editId, f);
        }
    }
    createChild(dlg, L"STATIC", L"相手のIPアドレス", SS_LEFT, ox + 20, oy + 142, 130, 20, kIdOnlineLabelAddr, f);
    createChild(dlg, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ox + 160, oy + 138, 300, 24, kIdOnlineAddr, f);
    createChild(dlg, L"STATIC", L"ポート", SS_LEFT, ox + 20, oy + 176, 130, 20, kIdOnlineLabelPort, f);
    createChild(dlg, L"EDIT", std::to_wstring(kDefaultOnlinePort).c_str(), WS_BORDER | ES_AUTOHSCROLL | ES_NUMBER | WS_TABSTOP,
                ox + 160, oy + 172, 80, 24, kIdOnlinePort, f);
    createChild(dlg, L"BUTTON", L"主催する", BS_PUSHBUTTON | WS_TABSTOP, ox + 256, oy + 169, 70, 26, kIdOnlineHost, f);
    createChild(dlg, L"BUTTON", L"参加する", BS_PUSHBUTTON | WS_TABSTOP, ox + 330, oy + 169, 70, 26, kIdOnlineJoin, f);
    createChild(dlg, L"BUTTON", L"やめる", BS_PUSHBUTTON | WS_TABSTOP, ox + 404, oy + 169, 70, 26, kIdOnlineStop, f);
    createChild(dlg, L"STATIC", L"", SS_LEFT, ox + 20, oy + 198, kDlgContentW - 40, 34, kIdOnlineText, f);
    EnableWindow(GetDlgItem(dlg, kIdOnlineStop), FALSE);
    EnableWindow(GetDlgItem(dlg, kIdOnlineStopCode), FALSE);
    setOnlineModeTexts(dlg);
    const int sy = oy + 200 + kDevRowH;  // 枠「ステータス」の上端

    // 2 つの枠（先に作って、中の部品を上に重ねる）
    createChild(dlg, L"BUTTON", L"出撃準備", BS_GROUPBOX, ox, oy, kDlgContentW, 190 + kDevRowH, 0, f);
    createChild(dlg, L"BUTTON", L"ステータス", BS_GROUPBOX, ox, sy, kDlgContentW, 160, kIdAllocFrame, f);

    createChild(dlg, L"STATIC", L"編成", SS_LEFT, ox + 20, oy + 30, 60, 20, 0, f);
    const wchar_t* players[3] = {L"1v1", L"3v3", L"5v5"};
    for (int i = 0; i < 3; ++i) {
        DWORD style = BS_AUTORADIOBUTTON | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        HWND r = createChild(dlg, L"BUTTON", players[i], style, ox + 90 + i * 80, oy + 26, 70, 24,
                             kIdPlayers0 + i, f);
        if (r && i == app.setup.playersChoice) SendMessageW(r, BM_SETCHECK, BST_CHECKED, 0);
    }

    setCpuLevel(app.setup, app.setup.enemyAi);  // 古いセーブで食い違っていても、敵味方を同じにそろえる
    createChild(dlg, L"STATIC", L"CPU", SS_LEFT, ox + 20, oy + kCpuRowY + 4, 65, 20, 0, f);
    {
        HWND c = createChild(dlg, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP,
                             ox + 90, oy + kCpuRowY, 200, 120, kIdCpuAi, f);
        if (c) {
            for (int a = 0; a < kAiCount; ++a) {
                SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(widen(aiName(a)).c_str()));
            }
            SendMessageW(c, CB_SETCURSEL, static_cast<WPARAM>(std::max(0, std::min(kAiCount - 1, app.setup.enemyAi))), 0);
        }
        createChild(dlg, L"STATIC", L"敵と味方で同じレベル", SS_LEFT, ox + 300, oy + kCpuRowY + 4, 170, 20, 0, f);
    }

    const wchar_t* names[3] = {L"速度", L"防御", L"攻撃"};
    // 上から 攻撃・防御・速度（i は StatusAllocation 側の順 速度・防御・攻撃）。
    for (int row = 0; row < 3; ++row) {
        const int i = 2 - row;
        const int y = sy + 24 + row * 34;
        createChild(dlg, L"STATIC", names[i], SS_LEFT, ox + 20, y + 6, 50, 20, kIdAllocLabel0 + i, f);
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

// ---- ONLINE ページ ----

void setOnlineStatus(HWND dlg, const std::wstring& text) { SetDlgItemTextW(dlg, kIdOnlineText, text.c_str()); }

// 接続の途中は、入力と「主催する」「参加する」を止め、「やめる」だけ押せるようにする。
void setOnlineBusy(HWND dlg, bool busy) {
    const BOOL idle = busy ? FALSE : TRUE;
    EnableWindow(GetDlgItem(dlg, kIdOnlineHost), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlineJoin), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlineAddr), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlinePort), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlineModeCode), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlineModeIp), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlineStop), busy ? TRUE : FALSE);
    EnableWindow(GetDlgItem(dlg, kIdOnlineMakeCode), idle);
    EnableWindow(GetDlgItem(dlg, kIdOnlineStopCode), busy ? TRUE : FALSE);
    if (!busy) setConnectReady(dlg, false);  // 「出撃」（つなぐ）は、自分のコードができてから
}

// クリップボードの文字（UTF-16）。なければ空。
std::wstring clipboardText(HWND owner) {
    std::wstring out;
    if (!OpenClipboard(owner)) return out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h));
        if (p) {
            out = p;
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

bool setClipboardText(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            std::memcpy(p, text.c_str(), bytes);
            GlobalUnlock(h);
            ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
        }
        if (!ok) GlobalFree(h);  // 渡せたときはクリップボードが持つ
    }
    CloseClipboard();
    return ok;
}

std::wstring dlgText(HWND dlg, int id) {
    const int n = GetWindowTextLengthW(GetDlgItem(dlg, id));
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetDlgItemTextW(dlg, id, &s[0], n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}

void stopOnline(HWND dlg, App& app) {
    KillTimer(dlg, kOnlineTimerId);
    app.online.reset();
    SetDlgItemTextW(dlg, kIdOnlineMyCode, L"");
    setOnlineBusy(dlg, false);
}

// 対戦に使う調整値（主催者の値が両者に使われる）。開発版は設定の値、それ以外は既定値。
WeaponTuning onlineTune(const App& app) {
#ifdef TDOS_DEV_FEATURES
    return app.settings.tune;
#else
    (void)app;
    return gameDefaultTuning();
#endif
}

bool readOnlinePort(HWND dlg, int& port) {
    wchar_t buf[16] = {};
    GetDlgItemTextW(dlg, kIdOnlinePort, buf, 16);
    const long v = std::wcstol(buf, nullptr, 10);
    if (v < 1024 || v > 65535) return false;
    port = static_cast<int>(v);
    return true;
}

// かんたん接続: 自分の接続情報（候補）を集め始める。コードができたら pollOnline が画面へ出す。
void startOnlineCode(HWND dlg, App& app) {
    auto on = std::make_unique<OnlineRuntime>();
    auto ice = std::make_unique<IceTransport>();
    std::string error;
    if (!ice->start(kDefaultStunHost, kDefaultStunPort, error)) {
        setOnlineStatus(dlg, widen(error));
        return;
    }
    on->ice = ice.get();
    on->link = std::move(ice);
    app.online = std::move(on);  // myTeam（握手の主催・参加の役）は「つなぐ」を押すときに、2 つのコードの大小で決める
    SetDlgItemTextW(dlg, kIdOnlineMyCode, L"");
    setOnlineStatus(dlg, L"接続の準備をしています（数秒かかります）...");
    setOnlineBusy(dlg, true);
    SetTimer(dlg, kOnlineTimerId, 100, nullptr);
}

void startOnline(HWND dlg, App& app, bool host) {
    if (!isValidAllocation(app.setup.allocation)) {
        setOnlineStatus(dlg, L"ステータスの合計を 100 にしてください");
        return;
    }
    int port = 0;
    if (!readOnlinePort(dlg, port)) {
        setOnlineStatus(dlg, L"ポートは 1024〜65535 の数で入力してください");
        return;
    }
    auto on = std::make_unique<OnlineRuntime>();
    std::string error;
    if (host) {
        on->listener = std::make_unique<TcpListener>();
        if (!on->listener->start(port, error)) {
            setOnlineStatus(dlg, widen(error));
            return;
        }
        setOnlineStatus(dlg, L"待ち受け中です（ポート " + std::to_wstring(port) +
                                 L"）。相手にIPアドレスとポートを伝えてください。Windowsの許可の確認が出たら許可してください。"
                                 L"つながらないときは、ファイアウォールの許可（アプリの許可でTDOSにチェック）を確認してください。");
    } else {
        wchar_t buf[128] = {};
        GetDlgItemTextW(dlg, kIdOnlineAddr, buf, 128);
        std::string addr = narrow(buf);
        addr.erase(0, addr.find_first_not_of(" \t"));
        addr.erase(addr.find_last_not_of(" \t") + 1);
        if (addr.size() >= 2 && addr.front() == '[' && addr.back() == ']') addr = addr.substr(1, addr.size() - 2);  // [2400:…] の形も受け付ける
        if (addr.empty()) {
            setOnlineStatus(dlg, L"相手のIPアドレスを入力してください");
            return;
        }
        on->connector = std::make_unique<TcpConnector>();
        if (!on->connector->start(addr, port, error)) {
            setOnlineStatus(dlg, widen(error));
            return;
        }
        setOnlineStatus(dlg, L"接続中です...");
    }
    on->myTeam = host ? 0 : 1;
    app.online = std::move(on);
    setOnlineBusy(dlg, true);
    SetTimer(dlg, kOnlineTimerId, 100, nullptr);
}

// 接続できたあとの握手を始める（主催は Host、参加は Guest）。
void beginHandshake(HWND dlg, App& app, OnlineRuntime& on) {
    const bool host = on.myTeam == 0;
    on.handshake = std::make_unique<OnlineHandshake>(host ? OnlineHandshake::Role::Host : OnlineHandshake::Role::Guest,
                                                     onlineBuildId(), app.setup.allocation, onlineTune(app),
                                                     PlayerNames{clampFleetName(app.settings.fleetName), clampArmyName(app.settings.armyName)});
    setOnlineStatus(dlg, L"接続しました。相手と確認しています...");
}

// 100 ms ごとに、接続・握手の進み具合を調べる。握手が終わったらダイアログを閉じて対戦へ。
void pollOnline(HWND dlg, App& app) {
    OnlineRuntime* on = app.online.get();
    if (!on) {
        KillTimer(dlg, kOnlineTimerId);
        return;
    }
    if (on->listener && !on->link) {
        std::unique_ptr<TcpTransport> t = on->listener->accept();
        if (t) {
            on->link = std::move(t);
            on->listener.reset();
            beginHandshake(dlg, app, *on);
        }
    }
    if (on->connector && !on->link) {
        const TcpConnector::State st = on->connector->poll();
        if (st == TcpConnector::State::Failed) {
            setOnlineStatus(dlg, widen(on->connector->error()));
            stopOnline(dlg, app);
            return;
        }
        if (st == TcpConnector::State::Connected) {
            on->link = on->connector->take();
            on->connector.reset();
            beginHandshake(dlg, app, *on);
        }
    }
    if (on->ice) {
        IceTransport& ice = *on->ice;
        const IceTransport::Phase ph = ice.phase();
        const int phi = static_cast<int>(ph);
        const bool changed = phi != on->icePhaseShown;
        on->icePhaseShown = phi;
        if (ph == IceTransport::Phase::Failed) {
            setOnlineStatus(dlg, widen(ice.failReason()));
            stopOnline(dlg, app);
            return;
        }
        if (ph == IceTransport::Phase::Ready && !on->codeShown) {
            const std::string code = ice.localCode();
            if (code.empty()) {
                setOnlineStatus(dlg, L"自分のコードを作れませんでした（ネットワークにつながっているか確認してください）");
                stopOnline(dlg, app);
                return;
            }
            SetDlgItemTextW(dlg, kIdOnlineMyCode, widen(code).c_str());
            on->codeShown = true;
            setConnectReady(dlg, true);
            setOnlineStatus(dlg, L"「コピー」で自分のコードを友達に送り、友達のコードを「相手のコード」に貼り付けて、2人とも「出撃」を押してください。");
        } else if (changed && ph == IceTransport::Phase::Connecting) {
            setConnectReady(dlg, false);
            setOnlineStatus(dlg, L"接続を確認しています...（相手も「出撃」を押すと、つながります。最大45秒）");
        } else if (ph == IceTransport::Phase::Connected && !on->handshake) {
            on->ice = nullptr;  // 以後は link（IceTransport）を Transport として使う
            beginHandshake(dlg, app, *on);
        }
    }
    if (on->link && on->handshake) {
        if (!on->handshake->done() && on->link->idleMs() > 15000) {  // 最後に相手から届いて 15 秒たっても握手が進まない（相手が別のものだった・止まっている）
            setOnlineStatus(dlg, L"相手から応答がありません（ゲームのバージョンが違う可能性があります）");
            stopOnline(dlg, app);
            return;
        }
        on->handshake->update(*on->link);
        if (on->handshake->failed()) {
            setOnlineStatus(dlg, widen(on->handshake->failReason()));
            stopOnline(dlg, app);
            return;
        }
        if (on->handshake->done()) {
            KillTimer(dlg, kOnlineTimerId);
            EndDialog(dlg, kSetupOnlineStarted);
            return;
        }
    }
    if (on->link && on->handshake && !on->link->alive()) {
        setOnlineStatus(dlg, L"接続が切れました");
        stopOnline(dlg, app);
    }
}

// かんたん接続: 「出撃」（つなぐ）。相手のコードで接続確認を始める。
void connectOnline(HWND dlg, App& app) {
    OnlineRuntime* on = app.online.get();
    if (!on || !on->ice) return;
    std::string error;
    // 握手の主催・参加の役は、2 つのコードの ufrag（ICE の識別文字）の大小で決める（両方が同じ 2 つを比べるので、必ず逆になる）
    ConnectCode mine, theirs;
    if (!decodeConnectCode(narrow(dlgText(dlg, kIdOnlineMyCode)), mine, error) ||
        !decodeConnectCode(narrow(dlgText(dlg, kIdOnlinePeerCode)), theirs, error)) {
        setOnlineStatus(dlg, widen(error));
        return;
    }
    if (mine.ufrag == theirs.ufrag) {
        setOnlineStatus(dlg, L"これはあなた自身のコードです。友達のコードを貼り付けてください。");
        return;
    }
    if (!on->ice->setRemoteCode(narrow(dlgText(dlg, kIdOnlinePeerCode)), error)) {
        setOnlineStatus(dlg, widen(error));
        return;
    }
    on->myTeam = mine.ufrag < theirs.ufrag ? 0 : 1;
    setConnectReady(dlg, false);  // 二重に押されないように、接続を始めた時点で止める
}

// ラジオ・コンボ・リセットの通知。
void handleSetupCommand(HWND dlg, App& app, int id, int code, HWND src) {
    if (id >= kIdPlayers0 && id < kIdPlayers0 + 3 && code == BN_CLICKED) {
        app.setup.playersChoice = id - kIdPlayers0;
    } else if (id == kIdResetAlloc && code == BN_CLICKED) {
        app.setup.allocation = SetupConfig().allocation;  // 速度30・防御30・攻撃40
        refreshAllocation(dlg, app);
    } else if ((id == kIdOnlineModeCode || id == kIdOnlineModeIp) && code == BN_CLICKED) {
        CheckRadioButton(dlg, kIdOnlineModeCode, kIdOnlineModeIp, id);
        if (id == kIdOnlineModeIp) SetPropW(dlg, L"tdosOnlineIpMode", reinterpret_cast<HANDLE>(1));
        else RemovePropW(dlg, L"tdosOnlineIpMode");
        setOnlineModeTexts(dlg);
        showSetupPage(dlg, app);
    } else if (id == kIdOnlineCopy && code == BN_CLICKED) {
        const std::wstring t = dlgText(dlg, kIdOnlineMyCode);
        if (!t.empty()) setOnlineStatus(dlg, setClipboardText(dlg, t) ? L"コードをコピーしました。友達に送ってください。" : L"コピーできませんでした。コードを選んで Ctrl+C でコピーしてください。");
    } else if (id == kIdOnlinePaste && code == BN_CLICKED) {
        SetDlgItemTextW(dlg, kIdOnlinePeerCode, clipboardText(dlg).c_str());
    } else if (id == kIdOnlineMakeCode && code == BN_CLICKED) {
        if (!isValidAllocation(app.setup.allocation)) {
            setOnlineStatus(dlg, L"ステータスの合計を 100 にしてください");
            return;
        }
        startOnlineCode(dlg, app);
    } else if (id == kIdOnlineStopCode && code == BN_CLICKED) {
        stopOnline(dlg, app);
        setOnlineStatus(dlg, L"");
    } else if (id == kIdOnlineHost && code == BN_CLICKED) {
        startOnline(dlg, app, true);
    } else if (id == kIdOnlineJoin && code == BN_CLICKED) {
        startOnline(dlg, app, false);
    } else if (id == kIdOnlineStop && code == BN_CLICKED) {
        stopOnline(dlg, app);
        setOnlineStatus(dlg, L"");
    } else if (id == kIdCpuAi && code == CBN_SELCHANGE) {
        int sel = static_cast<int>(SendMessageW(src, CB_GETCURSEL, 0, 0));
        if (sel < 0 || sel >= kAiCount) return;
        setCpuLevel(app.setup, sel);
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
        case WM_TIMER:
            if (app && wp == kOnlineTimerId) pollOnline(dlg, *app);
            return TRUE;
        case WM_RBUTTONDOWN:
            if (app) stopOnline(dlg, *app);
            EndDialog(dlg, IDCANCEL);  // 右クリックでタイトルへ戻る
            return TRUE;
        case WM_CLOSE:
            if (app) stopOnline(dlg, *app);
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        case WM_COMMAND: {
            const int id = static_cast<int>(LOWORD(wp));
            if (id == IDOK) {
                HWND tab = GetDlgItem(dlg, kIdSetupTab);
                if (tab && TabCtrl_GetCurSel(tab) != 0) {
                    connectOnline(dlg, *app);  // ONLINE ページの「出撃」は、かんたん接続の「つなぐ」
                } else if (isValidAllocation(app->setup.allocation)) {
                    EndDialog(dlg, IDOK);
                }
                return TRUE;
            }
            if (id == IDCANCEL) {
                stopOnline(dlg, *app);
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
// cy は文字の縦中心（em の真ん中）、align は TA_LEFT か TA_CENTER。hk はハイライトの強さ（1.0 が強さ 90）。
void drawGlowText(HDC dc, const wchar_t* text, int emPx, int x, int cy, UINT align, int spacing, int clientW, double hk) {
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
        const double alpha = 0.55 * hk * (1.0 - static_cast<double>(y - (cy - 30)) / 34.0);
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
    const double hk = effectiveFilterStrength(app.settings.titleFilter.highlight, app.settings.titleFilter.master) / 90.0;  // ハイライトの強さ（1.0 が既定の強さ 90）
    // ロゴ: 「THE DAY OF」は左上、「SAGITTARIUS」は左右中央
    drawGlowText(dc, L"THE DAY OF", 40, clientW * 13 / 100, clientH * 235 / 1000, TA_LEFT, 1, clientW, hk);
    drawGlowText(dc, L"SAGITTARIUS", 70, clientW / 2, clientH * 325 / 1000, TA_CENTER, 2, clientW, hk);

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
            return t < 0.5 ? lerpColor(lerpColor(RGB(217, 168, 78), RGB(255, 240, 184), hk), RGB(217, 168, 78), t * 2.0)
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
            fillRow(dc, p.left, p.right, y, lerpColor(kTitlePanelColor, RGB(255, 255, 255), 0.22 * hk * (1.0 - static_cast<double>(y - p.top) / hh)));
        RestoreDC(dc, -1);
        DeleteObject(rg);
        fillRow(dc, p.left + 8, p.right - 8, p.top + 1, lerpColor(kTitlePanelColor, RGB(255, 255, 255), 0.35 * hk));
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

// フィルターをかけ終えた絵を、光るボタンごとに（なし・START・LOAD・EXIT）1 枚ずつ作って使い回す。
HBITMAP titleVariant(HDC ref, const App& app, int w, int h) {
    static HBITMAP cache[4] = {};
    static int cw = 0, chh = 0;
    static FilterSet cachedFilter;
    const FilterSet& fs = app.settings.titleFilter;
    if (cw != w || chh != h || !filterEqual(cachedFilter, fs)) {
        for (HBITMAP& b : cache) {
            if (b) DeleteObject(b);
            b = nullptr;
        }
        cw = w;
        chh = h;
        cachedFilter = fs;
    }
    const int hot = app.hotButton;
    const int idx = hot == kIdStart ? 1 : (hot == kIdLoad ? 2 : (hot == kIdExit ? 3 : 0));
    if (cache[idx]) return cache[idx];
    void* bits = nullptr;
    HBITMAP bmp = createDibSection32(ref, w, h, &bits);
    if (!bmp) return nullptr;
    HDC mem = CreateCompatibleDC(ref);
    HGDIOBJ old = SelectObject(mem, bmp);
    drawTitleScene(mem, app, w, h, hot);
    GdiFlush();
    if (fs.enabled) applyTitleFilter(static_cast<unsigned int*>(bits), w, h, fs);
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

SetupResult showSetupDialog(HWND owner, App& app) {
    app.online.reset();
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
    const INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, setupDialogProc,
                                              reinterpret_cast<LPARAM>(&app));
    if (r == kSetupOnlineStarted && app.online && app.online->handshake && app.online->handshake->done())
        return SetupResult::Online;
    app.online.reset();
    return r == IDOK ? SetupResult::Offline : SetupResult::Cancel;
}

}  // namespace win
}  // namespace tdos
