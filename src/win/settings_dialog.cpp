#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>

#include "core/version.h"
#include "filter.h"
#include "updater.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdTab = 401;
constexpr int kIdList = 410;
constexpr int kIdChange = 411;
constexpr int kIdReset = 412;
constexpr int kIdVolume0 = 420;  // 420..422 が マスター / BGM / SE
constexpr int kIdName = 430;
constexpr int kIdUpdate = 431;
constexpr int kIdInterval = 432;
#ifdef TDOS_DEV_FEATURES
constexpr int kIdFilterCheck0 = 440;  // 440 = タイトル、441 = 戦闘の ON/OFF
constexpr int kIdFilterReset0 = 442;  // 442 = タイトル、443 = 戦闘の初期値ボタン
constexpr int kIdTuneTrack0 = 470;    // 470..481 が 武装の調整 12 項目
constexpr int kIdTuneReset = 490;
constexpr int kIdFilterTrack0 = 500;  // 画面ごとに 16 個ずつ（500.. = タイトル、516.. = 戦闘）。0 番目が「全体」、1.. が各項目
constexpr int kFilterScreens = 2;     // 0 = タイトル、1 = 戦闘
constexpr int kFilterRows = 9;        // 全体 + 8 項目（戦闘はハイライトが無いので 8 行）
constexpr int kTuneItems = 12;
constexpr int kPageCount = 7;  // 5〜7 つ目の「フィルター(タイトル)」「フィルター(戦闘)」「武装」は開発版のビルドだけ
#else
constexpr int kPageCount = 4;
#endif

struct DlgState {
    Settings* target = nullptr;
    Settings work;
    int initialTab = 0;
    HFONT font = nullptr;
    HWND tab = nullptr;
    HWND list = nullptr;
    HWND trackbar[3] = {nullptr, nullptr, nullptr};
    HWND valueLabel[3] = {nullptr, nullptr, nullptr};
    HWND effectiveLabel = nullptr;
    HWND nameEdit = nullptr;
    HWND intervalTrack = nullptr;  // ミサイルの攻撃間隔（0.5 秒刻み、位置 0..20 が なし..10.0 秒）。開発版は武装タブ、それ以外は「その他」タブ
    HWND intervalLabel = nullptr;
    HWND mouseNote = nullptr;  // キー配置ページの灰色の説明行
    std::vector<HWND> pages[kPageCount];
#ifdef TDOS_DEV_FEATURES
    FilterSet savedFilter[kFilterScreens];  // 最後に保存した（開いたときの）フィルター設定。キャンセルで戻す
    HWND filterCheck[kFilterScreens] = {};
    HWND filterTrack[kFilterScreens][kFilterRows] = {};  // 0 番目が「全体」
    HWND filterValue[kFilterScreens][kFilterRows] = {};
    WeaponTuning savedTune;  // 最後に保存した（開いたときの）調整値。キャンセルで live に渡して戻す
    int savedMissileInterval = 0;  // 同じく開いたときのミサイル間隔（10 分の 1 秒）
    std::function<void(const WeaponTuning&, int)> live;  // 武装・間隔の調整のたびに呼ぶ（なければ空）
    HWND tuneTrack[kTuneItems] = {};
    HWND tuneValue[kTuneItems] = {};
#endif
};

// ---- キー入力の受付（「変更」を押したあと、次に押したキーを取る小さなウィンドウ） ----

const wchar_t kCaptureClass[] = L"TdosKeyCapture";

struct CaptureState {
    int vk = 0;  // 0 は取り消し
    bool done = false;
    HFONT font = nullptr;
    std::wstring prompt;
};

bool isModifierKey(int vk) {
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN ||
           vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU ||
           vk == VK_RMENU || vk == VK_CAPITAL;
}

LRESULT CALLBACK captureProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    CaptureState* cs = reinterpret_cast<CaptureState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            const CREATESTRUCTW* c = reinterpret_cast<const CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(c->lpCreateParams));
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (cs) {
                int vk = static_cast<int>(wp);
                if (isModifierKey(vk)) return 0;
                cs->vk = (vk == VK_ESCAPE) ? 0 : vk;
                cs->done = true;
            }
            return 0;
        case WM_SYSCHAR:
            return 0;
        case WM_CLOSE:
            if (cs) {
                cs->vk = 0;
                cs->done = true;
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (cs) {
                HGDIOBJ old = SelectObject(dc, cs->font ? cs->font : GetStockObject(DEFAULT_GUI_FONT));
                SetBkMode(dc, TRANSPARENT);
                DrawTextW(dc, cs->prompt.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
                SelectObject(dc, old);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 押されたキーの仮想キーコード。Esc・閉じるで 0（取り消し）。
int captureKey(HWND owner, HFONT font, const std::wstring& actionName) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = captureProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
        wc.lpszClassName = kCaptureClass;
        if (!RegisterClassExW(&wc)) return 0;
        registered = true;
    }
    CaptureState cs;
    cs.font = font;
    cs.prompt = L"「" + actionName + L"」に割り当てるキーを押してください。\n（Esc で取り消し）";

    RECT orc;
    GetWindowRect(owner, &orc);
    const int w = 380;
    const int h = 130;
    int x = static_cast<int>(orc.left) + (static_cast<int>(orc.right - orc.left) - w) / 2;
    int y = static_cast<int>(orc.top) + (static_cast<int>(orc.bottom - orc.top) - h) / 2;
    EnableWindow(owner, FALSE);
    HWND cap = CreateWindowExW(WS_EX_DLGMODALFRAME, kCaptureClass, L"キーの割り当て",
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, w, h, owner, nullptr, inst,
                               &cs);
    if (!cap) {
        EnableWindow(owner, TRUE);
        return 0;
    }
    SetForegroundWindow(cap);
    SetFocus(cap);
    MSG m;
    while (!cs.done) {
        BOOL r = GetMessageW(&m, nullptr, 0, 0);
        if (r == 0) {
            PostQuitMessage(static_cast<int>(m.wParam));  // アプリ終了の要求は取りこぼさない
            break;
        }
        if (r < 0) break;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(owner, TRUE);
    DestroyWindow(cap);
    SetActiveWindow(owner);
    return cs.vk;
}

std::wstring keyName(int vk) {
    UINT sc = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    LONG lparam = static_cast<LONG>(sc << 16);
    switch (vk) {
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
        case VK_END: case VK_HOME: case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
            lparam |= (1L << 24);  // 拡張キー
            break;
        default:
            break;
    }
    wchar_t buf[64] = {};
    int n = GetKeyNameTextW(lparam, buf, 64);
    if (n > 0 && sc != 0) return std::wstring(buf, static_cast<size_t>(n));
    wchar_t hex[16];
    wsprintfW(hex, L"VK 0x%02X", vk);
    return hex;
}

// ---- 設定ダイアログ本体 ----

HWND mk(HWND dlg, DlgState& st, int page, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y,
        int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, dlg,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr),
                             nullptr);
    if (c) {
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(st.font), TRUE);
        if (page >= 0) st.pages[page].push_back(c);
    }
    return c;
}

void showPage(DlgState& st, int page) {
    for (int p = 0; p < kPageCount; ++p)
        for (HWND c : st.pages[p]) ShowWindow(c, p == page ? SW_SHOW : SW_HIDE);
}

void refreshKeyList(DlgState& st) {
    LRESULT sel = SendMessageW(st.list, LB_GETCURSEL, 0, 0);
    SendMessageW(st.list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < kActionCount; ++i) {
        std::wstring line = widen(actionLabel(static_cast<Action>(i))) + L"\t" + keyName(st.work.keys[i]);
        SendMessageW(st.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    if (sel != LB_ERR) SendMessageW(st.list, LB_SETCURSEL, static_cast<WPARAM>(sel), 0);
}

int& volumeRef(Settings& s, int i) { return i == 0 ? s.masterVolume : (i == 1 ? s.bgmVolume : s.seVolume); }

void refreshVolume(DlgState& st) {
    for (int i = 0; i < 3; ++i) {
        int v = volumeRef(st.work, i);
        if (static_cast<int>(SendMessageW(st.trackbar[i], TBM_GETPOS, 0, 0)) != v)
            SendMessageW(st.trackbar[i], TBM_SETPOS, TRUE, v);
        SetWindowTextW(st.valueLabel[i], (std::to_wstring(v) + L" / 10").c_str());
    }
    int bgm = effectiveVolumePercent(st.work.masterVolume, st.work.bgmVolume);
    int se = effectiveVolumePercent(st.work.masterVolume, st.work.seVolume);
    std::wstring t = L"実際の大きさ: BGM " + std::to_wstring(bgm) + L" %  SE " + std::to_wstring(se) +
                     L" %（マスター × 各音量）";
    SetWindowTextW(st.effectiveLabel, t.c_str());
}

// missileInterval は 10 分の 1 秒単位（0..100）。スライダーの位置は 0.5 秒単位（0..20）。0 は「なし」。
void refreshInterval(DlgState& st) {
    const int pos = std::max(0, std::min(20, (st.work.missileInterval + 2) / 5));
    if (static_cast<int>(SendMessageW(st.intervalTrack, TBM_GETPOS, 0, 0)) != pos)
        SendMessageW(st.intervalTrack, TBM_SETPOS, TRUE, pos);
    std::wstring t = pos == 0 ? std::wstring(L"なし") : std::to_wstring(pos / 2) + L"." + (pos % 2 ? L"5" : L"0") + L" 秒";
    SetWindowTextW(st.intervalLabel, t.c_str());
}

void changeSelectedKey(HWND dlg, DlgState& st) {
    int sel = static_cast<int>(SendMessageW(st.list, LB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= kActionCount) {
        MessageBoxW(dlg, L"変更する操作を一覧から選んでください。", L"キー配置", MB_OK | MB_ICONINFORMATION);
        return;
    }
    Action a = static_cast<Action>(sel);
    int vk = captureKey(dlg, st.font, widen(actionLabel(a)));
    if (vk > 0) rebindKey(st.work, a, vk);
    refreshKeyList(st);
    SendMessageW(st.list, LB_SETCURSEL, static_cast<WPARAM>(sel), 0);
}

#ifdef TDOS_DEV_FEATURES
// i = 0 が「全体」、1..8 が 8 項目（ぼかし … ハイライト）。
int& filterRef(FilterSet& f, int i) {
    switch (i) {
        case 0: return f.master;
        case 1: return f.blur;
        case 2: return f.shift;
        case 3: return f.block;
        case 4: return f.grain;
        case 5: return f.dirt;
        case 6: return f.scan;
        case 7: return f.vignette;
        default: return f.highlight;
    }
}

FilterSet& filterOf(Settings& s, int scr) { return scr == 0 ? s.titleFilter : s.battleFilter; }
int filterRowCount(int scr) { return scr == 0 ? kFilterRows : kFilterRows - 1; }  // 戦闘はハイライトなし

// 武装の調整項目。範囲は core/settings.cpp の kTuneItems と同じにする（lo・hi は WeaponTuning の内部値の単位）。
// 単位: Plain = 内部値そのまま、Cells = 半径 int を「直径のマス数」（0.5 刻み）で扱う、Ratio = 10 分の 1 単位の倍率（0.5 刻み）、Times = 整数倍（位置 = 値）。
enum class TuneUnit { Plain, Cells, Ratio, Times };
struct TuneRow {
    const wchar_t* label;
    int WeaponTuning::*field;
    int lo;
    int hi;
    int page;  // スライダーのページ送りの幅（スライダー位置の単位）
    TuneUnit unit = TuneUnit::Plain;
};
const TuneRow kTuneRows[kTuneItems] = {
    {L"レーザー火力の倍率（×）", &WeaponTuning::laserMultiplier, 1, 100, 10, TuneUnit::Times},
    {L"レーザー射程（直径・マス）", &WeaponTuning::laserRange, 300, 2500, 4, TuneUnit::Cells},
    {L"ミサイル火力（レーザー毎秒の何倍）", &WeaponTuning::missileDamageRatio, 1, 200, 2, TuneUnit::Ratio},
    {L"ミサイル射程（直径・マス）", &WeaponTuning::missileRange, 300, 2500, 4, TuneUnit::Cells},
    {L"ミサイル速度", &WeaponTuning::missileSpeed, 50, 1000, 50},
    {L"ミサイル当たり判定", &WeaponTuning::missileHitRadius, 1, 50, 5},
    {L"ミサイル総弾数", &WeaponTuning::missilesPerFullFleet, 0, 100, 10},
    {L"艦隊円（直径・マス）", &WeaponTuning::fleetCircleRadius, 50, 400, 2, TuneUnit::Cells},
    {L"艦隊視界円 最小（直径・マス）", &WeaponTuning::fleetSearchMin, 100, 1000, 2, TuneUnit::Cells},
    {L"艦隊視界円 最大（直径・マス）", &WeaponTuning::fleetSearchMax, 100, 1000, 2, TuneUnit::Cells},
    {L"分隊視界円（直径・マス）", &WeaponTuning::squadSearchRadius, 100, 1000, 2, TuneUnit::Cells},
    {L"最大ロック分隊数", &WeaponTuning::lockSquadMax, 0, 5, 1},
};

// 内部値とスライダー位置の変換（Cells は 0.5 マス刻み = 位置はマス × 2、Ratio は 0.5 倍刻み = 位置は内部値 / 5）。
int tunePosFromValue(const TuneRow& r, int v) {
    switch (r.unit) {
        case TuneUnit::Cells: return static_cast<int>(std::lround(cellsFromRadius(v) * 2.0));
        case TuneUnit::Ratio: return std::max(1, (v + 2) / 5);
        default: return v;
    }
}
int tuneValueFromPos(const TuneRow& r, int pos) {
    int v = pos;
    switch (r.unit) {
        case TuneUnit::Cells: v = radiusFromCells(pos / 2.0); break;
        case TuneUnit::Ratio: v = pos * 5; break;
        default: break;
    }
    return std::max(r.lo, std::min(r.hi, v));
}
int tuneMinPos(const TuneRow& r) { return r.unit == TuneUnit::Ratio ? 1 : tunePosFromValue(r, r.lo); }
int tuneMaxPos(const TuneRow& r) { return tunePosFromValue(r, r.hi); }

std::wstring tuneText(const TuneRow& r, int v) {
    wchar_t buf[32];
    switch (r.unit) {
        case TuneUnit::Cells: swprintf(buf, 32, L"%.1f マス", cellsFromRadius(v)); return buf;
        case TuneUnit::Ratio: swprintf(buf, 32, L"%.1f 倍", v / 10.0); return buf;
        case TuneUnit::Times: return L"×" + std::to_wstring(v);
        default: return std::to_wstring(v);
    }
}

void refreshTune(DlgState& st) {
    for (int i = 0; i < kTuneItems; ++i) {
        const int v = st.work.tune.*kTuneRows[i].field;
        const int pos = tunePosFromValue(kTuneRows[i], v);
        if (static_cast<int>(SendMessageW(st.tuneTrack[i], TBM_GETPOS, 0, 0)) != pos)
            SendMessageW(st.tuneTrack[i], TBM_SETPOS, TRUE, pos);
        SetWindowTextW(st.tuneValue[i], tuneText(kTuneRows[i], v).c_str());
    }
}

void refreshFilter(DlgState& st, int scr) {
    FilterSet& f = filterOf(st.work, scr);
    SendMessageW(st.filterCheck[scr], BM_SETCHECK, f.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    for (int i = 0; i < filterRowCount(scr); ++i) {
        const int v = filterRef(f, i);
        if (static_cast<int>(SendMessageW(st.filterTrack[scr][i], TBM_GETPOS, 0, 0)) != v)
            SendMessageW(st.filterTrack[scr][i], TBM_SETPOS, TRUE, v);
        SetWindowTextW(st.filterValue[scr][i], std::to_wstring(v).c_str());
    }
}

// 本体の画面（タイトル・戦闘）を描き直させる。
void redrawOwner(HWND dlg) {
    HWND owner = GetWindow(dlg, GW_OWNER);
    if (owner) RedrawWindow(owner, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

// 変更を画面にすぐ反映する（保存は OK のとき）。
void pushFilter(HWND dlg, DlgState& st) {
    st.target->titleFilter = st.work.titleFilter;
    st.target->battleFilter = st.work.battleFilter;
    redrawOwner(dlg);
}
#endif

void applySettings(HWND dlg, DlgState& st) {
    wchar_t buf[128] = {};
    GetWindowTextW(st.nameEdit, buf, 128);
    st.work.fleetName = clampFleetName(narrow(buf));
    SetWindowTextW(st.nameEdit, widen(st.work.fleetName).c_str());
    *st.target = st.work;
#ifdef TDOS_DEV_FEATURES
    st.savedFilter[0] = st.work.titleFilter;
    st.savedFilter[1] = st.work.battleFilter;
    st.savedTune = st.work.tune;
    st.savedMissileInterval = st.work.missileInterval;
#endif
    if (!saveSettings(*st.target)) {
        MessageBoxW(dlg, L"設定ファイルを保存できませんでした。", L"設定", MB_OK | MB_ICONWARNING);
    }
}

void buildDialog(HWND dlg, DlgState& st) {
    HFONT f = reinterpret_cast<HFONT>(SendMessageW(dlg, WM_GETFONT, 0, 0));
    st.font = f ? f : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    RECT rc;
    GetClientRect(dlg, &rc);
    const int cw = static_cast<int>(rc.right);
    const int ch = static_cast<int>(rc.bottom);

    RECT tabRect;
    tabRect.left = 8;
    tabRect.top = 8;
    tabRect.right = cw - 8;
    tabRect.bottom = ch - 52;
    st.tab = mk(dlg, st, -1, WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, tabRect.left, tabRect.top,
                tabRect.right - tabRect.left, tabRect.bottom - tabRect.top, kIdTab);
    const wchar_t* tabNames[kPageCount] = {L"キー配置", L"音量", L"その他", L"クレジット"
#ifdef TDOS_DEV_FEATURES
                                           ,
                                           L"フィルター(タイトル)", L"フィルター(戦闘)", L"武装"
#endif
    };
    for (int i = 0; i < kPageCount; ++i) {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(tabNames[i]);
        TabCtrl_InsertItem(st.tab, i, &item);
    }
    RECT pr = tabRect;
    TabCtrl_AdjustRect(st.tab, FALSE, &pr);
    const int px = static_cast<int>(pr.left);
    const int py = static_cast<int>(pr.top);
    const int pw = static_cast<int>(pr.right - pr.left);
    const int ph = static_cast<int>(pr.bottom - pr.top);

    // ページ 0: キー配置
    mk(dlg, st, 0, L"STATIC", L"操作を選んで「変更」を押し、割り当てるキーを押してください。", SS_LEFT, px + 8,
       py + 8, pw - 16, 34, 0);
    st.list = mk(dlg, st, 0, L"LISTBOX", L"",
                 WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_USETABSTOPS | LBS_NOINTEGRALHEIGHT | WS_TABSTOP,
                 px + 8, py + 46, pw - 16, ph - 46 - 44 - 38, kIdList);
    int tabStop = 110;  // ダイアログ単位
    SendMessageW(st.list, LB_SETTABSTOPS, 1, reinterpret_cast<LPARAM>(&tabStop));
    st.mouseNote = mk(dlg, st, 0, L"STATIC", L"マウス: 左クリック=ロックオン／解除（艦隊 1＋分隊は上限まで同時）・移動・選択（変更不可）", SS_LEFT,
                      px + 8, py + ph - 40 - 34, pw - 16, 34, 0);
    mk(dlg, st, 0, L"BUTTON", L"変更", BS_PUSHBUTTON | WS_TABSTOP, px + 8, py + ph - 36, 100, 26, kIdChange);
    mk(dlg, st, 0, L"BUTTON", L"初期設定に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 118, py + ph - 36, 140, 26,
       kIdReset);

    // ページ 1: 音量
    const wchar_t* volNames[3] = {L"マスター", L"BGM", L"SE"};
    for (int i = 0; i < 3; ++i) {
        int y = py + 20 + i * 44;
        mk(dlg, st, 1, L"STATIC", volNames[i], SS_LEFT, px + 10, y + 6, 80, 20, 0);
        st.trackbar[i] = mk(dlg, st, 1, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, px + 95, y,
                            pw - 95 - 80, 32, kIdVolume0 + i);
        SendMessageW(st.trackbar[i], TBM_SETRANGE, TRUE, MAKELONG(0, 10));
        SendMessageW(st.trackbar[i], TBM_SETTICFREQ, 1, 0);
        st.valueLabel[i] = mk(dlg, st, 1, L"STATIC", L"", SS_LEFT, px + pw - 70, y + 6, 60, 20, 0);
    }
    st.effectiveLabel = mk(dlg, st, 1, L"STATIC", L"", SS_LEFT, px + 10, py + 20 + 3 * 44 + 10, pw - 20, 40, 0);

    // ページ 2: その他
    mk(dlg, st, 2, L"STATIC", L"艦隊名", SS_LEFT, px + 10, py + 24, 70, 20, 0);
    st.nameEdit = mk(dlg, st, 2, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, px + 85, py + 20, 200, 24,
                     kIdName);
    SendMessageW(st.nameEdit, EM_LIMITTEXT, 32, 0);
    mk(dlg, st, 2, L"STATIC", L"（16 文字まで）", SS_LEFT, px + 295, py + 24, 120, 20, 0);
#ifndef TDOS_DEV_FEATURES
    mk(dlg, st, 2, L"STATIC", L"ミサイルの攻撃間隔", SS_LEFT, px + 10, py + 62, 130, 20, 0);
    st.intervalTrack = mk(dlg, st, 2, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, px + 145, py + 54,
                          pw - 145 - 80, 32, kIdInterval);
    SendMessageW(st.intervalTrack, TBM_SETRANGE, TRUE, MAKELONG(0, 20));
    SendMessageW(st.intervalTrack, TBM_SETTICFREQ, 2, 0);
    st.intervalLabel = mk(dlg, st, 2, L"STATIC", L"", SS_LEFT, px + pw - 70, py + 62, 60, 20, 0);
#endif
    mk(dlg, st, 2, L"STATIC",
       L"ゲームの説明\n"
       L"艦隊を動かして敵の艦隊を全滅させれば勝ちです。艦隊を左クリックで選び、空いている場所を左クリックして目的地を指定します。"
       L"速度は 0〜4 の 5 段階です。敵の艦隊・分隊を左クリックするとロックオンし、もう一度左クリックすると解除します（艦隊 1＋分隊は上限まで同時）。ミサイルは分隊だけを撃ち、キーかボタンを押すたびに 1 発ずつ飛びます。敵の分隊が自分の艦隊円の中に入ると、狙っているミサイルは迎撃されて消えます。レーザーは艦隊だけを撃ち、キーかボタンで ON にすると射程内の敵艦隊を自動で撃ちます（初期は OFF）。射程はどちらも 9 マスです。R で分隊を 1 個切り離し、F で 1 個発艦して操作を移せます。",
       SS_LEFT, px + 10, py + 100, pw - 20, ph - 180, 0);
    mk(dlg, st, 2, L"STATIC", (L"バージョンアップデート  現在の版数: " + widen(kVersionString)).c_str(), SS_LEFT,
       px + 10, py + ph - 66, pw - 20, 20, 0);
    mk(dlg, st, 2, L"BUTTON", L"更新を確認", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 38, 120, 28, kIdUpdate);

    // ページ 3: クレジット
    mk(dlg, st, 3, L"STATIC",
       L"The Day Of Sagittarius\n\n"
       L"原作『涼宮ハルヒの暴走』にちなんだ、非公式のファンメイド作品です。"
       L"原作の権利者・関係者とは一切関係ありません。",
       SS_LEFT, px + 10, py + 20, pw - 20, ph - 30, 0);

#ifdef TDOS_DEV_FEATURES
    // ページ 4・5: 時代フィルターの調整（4 = タイトル、5 = 戦闘）
    const wchar_t* filterChecks[kFilterScreens] = {L"タイトル画面にかける", L"戦闘画面にかける"};
    const wchar_t* filterNames[kFilterRows] = {L"全体",           L"ぼかし",
                                               L"色ずれ",         L"ブロック劣化",
                                               L"ざらつき・色の段差", L"汚れ（シミ・ほこり）",
                                               L"走査線",         L"四隅の暗がり",
                                               L"ハイライト"};
    for (int scr = 0; scr < kFilterScreens; ++scr) {
        const int page = 4 + scr;
        st.filterCheck[scr] = mk(dlg, st, page, L"BUTTON", filterChecks[scr], BS_AUTOCHECKBOX | WS_TABSTOP, px + 10,
                                 py + 8, 200, 22, kIdFilterCheck0 + scr);
        for (int i = 0; i < filterRowCount(scr); ++i) {
            const int y = py + 38 + i * 26 + (i > 0 ? 6 : 0);  // 「全体」だけ少し離す
            mk(dlg, st, page, L"STATIC", filterNames[i], SS_LEFT, px + 10, y + 4, 190, 20, 0);
            st.filterTrack[scr][i] = mk(dlg, st, page, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
                                        px + 205, y, pw - 205 - 50, 24, kIdFilterTrack0 + scr * 16 + i);
            SendMessageW(st.filterTrack[scr][i], TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st.filterTrack[scr][i], TBM_SETPAGESIZE, 0, 10);
            st.filterValue[scr][i] = mk(dlg, st, page, L"STATIC", L"", SS_LEFT, px + pw - 42, y + 4, 36, 20, 0);
        }
        mk(dlg, st, page, L"BUTTON", L"初期値に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 34, 120, 26,
           kIdFilterReset0 + scr);
    }

    // ページ 6: 武装（OK で次の戦闘・対戦中の戦闘にも反映。開発モードの対戦中は動かすとすぐ反映）
    for (int i = 0; i < kTuneItems; ++i) {
        const int y = py + 4 + i * 22;
        mk(dlg, st, 6, L"STATIC", kTuneRows[i].label, SS_LEFT, px + 10, y + 3, 225, 18, 0);
        st.tuneTrack[i] = mk(dlg, st, 6, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, px + 240, y,
                             pw - 240 - 66, 20, kIdTuneTrack0 + i);
        SendMessageW(st.tuneTrack[i], TBM_SETRANGE, TRUE, MAKELONG(tuneMinPos(kTuneRows[i]), tuneMaxPos(kTuneRows[i])));
        SendMessageW(st.tuneTrack[i], TBM_SETPAGESIZE, 0, kTuneRows[i].page);
        st.tuneValue[i] = mk(dlg, st, 6, L"STATIC", L"", SS_LEFT, px + pw - 60, y + 3, 56, 18, 0);
    }
    {  // 13 行目: ミサイルの攻撃間隔（Settings::missileInterval は tune の外なので専用の行）
        const int y = py + 4 + kTuneItems * 22;
        mk(dlg, st, 6, L"STATIC", L"ミサイルの攻撃間隔", SS_LEFT, px + 10, y + 3, 225, 18, 0);
        st.intervalTrack = mk(dlg, st, 6, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, px + 240, y,
                              pw - 240 - 66, 20, kIdInterval);
        SendMessageW(st.intervalTrack, TBM_SETRANGE, TRUE, MAKELONG(0, 20));
        SendMessageW(st.intervalTrack, TBM_SETPAGESIZE, 0, 2);
        st.intervalLabel = mk(dlg, st, 6, L"STATIC", L"", SS_LEFT, px + pw - 60, y + 3, 56, 18, 0);
    }
    mk(dlg, st, 6, L"BUTTON", L"初期値に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 34, 120, 26,
       kIdTuneReset);
    mk(dlg, st, 6, L"STATIC", L"開発モードの対戦中は動かすとすぐ反映（OK で保存・反映）", SS_LEFT, px + 140,
       py + ph - 30, pw - 150, 20, 0);
#endif

    // 下のボタン
    const int by = ch - 38;
    mk(dlg, st, -1, L"BUTTON", L"キャンセル", BS_PUSHBUTTON | WS_TABSTOP, cw - 8 - 90, by, 90, 28, IDCANCEL);
    mk(dlg, st, -1, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, cw - 8 - 90 * 2 - 8, by, 90, 28, IDOK);

    SetWindowTextW(st.nameEdit, widen(st.work.fleetName).c_str());
    refreshKeyList(st);
    refreshVolume(st);
    refreshInterval(st);
#ifdef TDOS_DEV_FEATURES
    refreshFilter(st, 0);
    refreshFilter(st, 1);
    refreshTune(st);
#endif
    const int tab = std::max(0, std::min(kPageCount - 1, st.initialTab));
    TabCtrl_SetCurSel(st.tab, tab);
    showPage(st, tab);
}

INT_PTR CALLBACK settingsProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    DlgState* st = reinterpret_cast<DlgState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            buildDialog(dlg, *reinterpret_cast<DlgState*>(lp));
            return TRUE;
        case WM_CTLCOLORSTATIC:
            if (st && reinterpret_cast<HWND>(lp) == st->mouseNote) {
                HDC cdc = reinterpret_cast<HDC>(wp);
                SetTextColor(cdc, RGB(110, 110, 110));
                SetBkMode(cdc, TRANSPARENT);
                return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_BTNFACE));
            }
            return FALSE;
        case WM_NOTIFY: {
            const NMHDR* h = reinterpret_cast<const NMHDR*>(lp);
            if (st && h->idFrom == static_cast<UINT_PTR>(kIdTab) && h->code == TCN_SELCHANGE) {
                showPage(*st, TabCtrl_GetCurSel(st->tab));
            }
            return TRUE;
        }
        case WM_HSCROLL: {
            if (!st) return FALSE;
            HWND src = reinterpret_cast<HWND>(lp);
            if (src == st->intervalTrack) {
                int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
                st->work.missileInterval = std::max(0, std::min(20, pos)) * 5;
                refreshInterval(*st);
#ifdef TDOS_DEV_FEATURES
                if (st->live) st->live(st->work.tune, st->work.missileInterval);
#endif
            }
#ifdef TDOS_DEV_FEATURES
            for (int scr = 0; scr < kFilterScreens; ++scr) {
                for (int i = 0; i < filterRowCount(scr); ++i) {
                    if (src == st->filterTrack[scr][i]) {
                        int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
                        filterRef(filterOf(st->work, scr), i) = std::max(0, std::min(100, pos));
                        refreshFilter(*st, scr);
                        pushFilter(dlg, *st);
                    }
                }
            }
            for (int i = 0; i < kTuneItems; ++i) {
                if (src == st->tuneTrack[i]) {
                    int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
                    st->work.tune.*kTuneRows[i].field = tuneValueFromPos(kTuneRows[i], pos);
                    refreshTune(*st);
                    if (st->live) st->live(st->work.tune, st->work.missileInterval);
                }
            }
#endif
            for (int i = 0; i < 3; ++i) {
                if (src == st->trackbar[i]) {
                    int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
                    volumeRef(st->work, i) = std::max(0, std::min(10, pos));
                    refreshVolume(*st);
                }
            }
            return TRUE;
        }
        case WM_COMMAND: {
            if (!st) return FALSE;
            int id = static_cast<int>(LOWORD(wp));
            int code = static_cast<int>(HIWORD(wp));
            if (id == IDOK) {
                applySettings(dlg, *st);
                EndDialog(dlg, IDOK);
            } else if (id == IDCANCEL) {
#ifdef TDOS_DEV_FEATURES
                if (!filterEqual(st->target->titleFilter, st->savedFilter[0]) ||
                    !filterEqual(st->target->battleFilter, st->savedFilter[1])) {
                    st->target->titleFilter = st->savedFilter[0];  // 試しに反映していた分を戻す
                    st->target->battleFilter = st->savedFilter[1];
                    redrawOwner(dlg);
                }
                if (st->live) st->live(st->savedTune, st->savedMissileInterval);  // すぐ反映していた調整値・間隔を戻す
#endif
                EndDialog(dlg, IDCANCEL);
#ifdef TDOS_DEV_FEATURES
            } else if (id >= kIdFilterCheck0 && id < kIdFilterCheck0 + kFilterScreens) {
                const bool on = SendMessageW(reinterpret_cast<HWND>(lp), BM_GETCHECK, 0, 0) == BST_CHECKED;
                filterOf(st->work, id - kIdFilterCheck0).enabled = on;
                pushFilter(dlg, *st);
            } else if (id >= kIdFilterReset0 && id < kIdFilterReset0 + kFilterScreens) {
                const int scr = id - kIdFilterReset0;
                filterOf(st->work, scr) = defaultFilterSet();
                refreshFilter(*st, scr);
                pushFilter(dlg, *st);
            } else if (id == kIdTuneReset) {
                st->work.tune = defaultWeaponTuning();
                st->work.missileInterval = defaultSettings().missileInterval;
                refreshTune(*st);
                refreshInterval(*st);
                if (st->live) st->live(st->work.tune, st->work.missileInterval);
#endif
            } else if (id == kIdUpdate) {
                HWND mainWnd = GetWindow(dlg, GW_OWNER);
                if (manualUpdateCheck(dlg, mainWnd ? mainWnd : dlg)) EndDialog(dlg, IDCANCEL);  // 再起動する
            } else if (id == kIdChange) {
                changeSelectedKey(dlg, *st);
            } else if (id == kIdList && code == LBN_DBLCLK) {
                changeSelectedKey(dlg, *st);
            } else if (id == kIdReset) {
                // キー配置だけを初期値に戻す（音量・艦隊名は残す）。
                Settings d = defaultSettings();
                for (int i = 0; i < kActionCount; ++i) st->work.keys[i] = d.keys[i];
                refreshKeyList(*st);
            } else {
                return FALSE;
            }
            return TRUE;
        }
        default:
            return FALSE;
    }
}

// DLGTEMPLATE（部品は 0 個。中身は WM_INITDIALOG で作る）。
std::vector<DWORD> makeTemplate() {
    std::vector<WORD> w;
    auto word = [&](unsigned v) { w.push_back(static_cast<WORD>(v & 0xFFFFu)); };
    auto dword = [&](DWORD v) {
        word(v & 0xFFFFu);
        word((v >> 16) & 0xFFFFu);
    };
    auto str = [&](const wchar_t* s) {
        for (; *s; ++s) word(static_cast<unsigned>(*s));
        word(0);
    };
    dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    dword(0);
    word(0);  // 部品の数
    word(0);
    word(0);
    word(380);  // ダイアログ単位（幅。タブ 7 つが全部見える広さ）
    word(300);  // 高さ（武装タブの 13 行が入る大きさ）
    word(0);  // メニューなし
    word(0);  // 既定のダイアログクラス
    str(L"設定");
    word(9);
    str(L"MS Shell Dlg");
    if (w.size() % 2 != 0) word(0);
    std::vector<DWORD> d(w.size() / 2);
    for (size_t i = 0; i < d.size(); ++i) d[i] = static_cast<DWORD>(w[i * 2]) | (static_cast<DWORD>(w[i * 2 + 1]) << 16);
    return d;
}

}  // namespace

bool showSettingsDialog(HWND owner, Settings& settings, int initialTab,
                        std::function<void(const WeaponTuning&, int missileIntervalTenths)> live) {
    DlgState st;
    st.initialTab = initialTab;
    st.target = &settings;
    st.work = settings;
#ifdef TDOS_DEV_FEATURES
    st.live = std::move(live);
    st.savedFilter[0] = settings.titleFilter;
    st.savedFilter[1] = settings.battleFilter;
    st.savedTune = settings.tune;
    st.savedMissileInterval = settings.missileInterval;
#endif
#ifndef TDOS_DEV_FEATURES
    (void)live;
#endif
    std::vector<DWORD> tmpl = makeTemplate();
    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), reinterpret_cast<const DLGTEMPLATE*>(tmpl.data()),
                                        owner, settingsProc, reinterpret_cast<LPARAM>(&st));
    return r == IDOK;
}

}  // namespace win
}  // namespace tdos
