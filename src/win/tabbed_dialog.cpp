#include "tabbed_dialog.h"

#include <algorithm>

#include "dialog_template.h"

namespace tdos {
namespace win {

HWND mk(HWND dlg, TabbedDialog& d, int page, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w,
        int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, dlg,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr),
                             nullptr);
    if (c) {
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(d.font), TRUE);
        if (page >= 0) d.pages[static_cast<size_t>(page)].push_back(c);
    }
    return c;
}

RECT buildTabs(HWND dlg, TabbedDialog& d, const wchar_t* const* names, int count) {
    HFONT f = reinterpret_cast<HFONT>(SendMessageW(dlg, WM_GETFONT, 0, 0));
    d.font = f ? f : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    d.pages.assign(static_cast<size_t>(count), std::vector<HWND>());

    RECT rc;
    GetClientRect(dlg, &rc);
    RECT area = {8, 8, rc.right - 8, rc.bottom - 52};
    d.tab = mk(dlg, d, -1, WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS, area.left, area.top,
               area.right - area.left, area.bottom - area.top, kIdTab);
    for (int i = 0; i < count; ++i) {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(names[i]);
        TabCtrl_InsertItem(d.tab, i, &item);
    }
    TabCtrl_AdjustRect(d.tab, FALSE, &area);
    return area;
}

void buildOkCancel(HWND dlg, TabbedDialog& d) {
    RECT rc;
    GetClientRect(dlg, &rc);
    const int cw = static_cast<int>(rc.right);
    const int by = static_cast<int>(rc.bottom) - 38;
    mk(dlg, d, -1, L"BUTTON", L"キャンセル", BS_PUSHBUTTON | WS_TABSTOP, cw - 8 - 90, by, 90, 28, IDCANCEL);
    mk(dlg, d, -1, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, cw - 8 - 90 * 2 - 8, by, 90, 28, IDOK);
}

void showPage(TabbedDialog& d, int page) {
    for (size_t p = 0; p < d.pages.size(); ++p)
        for (HWND c : d.pages[p]) ShowWindow(c, static_cast<int>(p) == page ? SW_SHOW : SW_HIDE);
}

void onTabNotify(TabbedDialog& d, LPARAM lp) {
    const NMHDR* h = reinterpret_cast<const NMHDR*>(lp);
    if (h->idFrom == static_cast<UINT_PTR>(kIdTab) && h->code == TCN_SELCHANGE) showPage(d, TabCtrl_GetCurSel(d.tab));
}

int intervalFromPos(int pos) { return std::max(0, std::min(40, pos)) * 5; }

void refreshIntervalSlider(HWND track, HWND label, int tenths) {
    const int pos = std::max(0, std::min(40, (tenths + 2) / 5));
    if (static_cast<int>(SendMessageW(track, TBM_GETPOS, 0, 0)) != pos) SendMessageW(track, TBM_SETPOS, TRUE, pos);
    std::wstring t = pos == 0 ? std::wstring(L"なし") : std::to_wstring(pos / 2) + L"." + (pos % 2 ? L"5" : L"0") + L" 秒";
    SetWindowTextW(label, t.c_str());
}

INT_PTR runTabbedDialog(HWND owner, const wchar_t* title, DLGPROC proc, LPARAM lp) {
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(0);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(380);  // ダイアログ単位（幅）
    t.word(300);  // 高さ（武装タブの 12 行と下のボタンが入る大きさ）
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(title);
    t.word(9);
    t.str(L"MS Shell Dlg");
    t.alignDword();
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, proc, lp);
}

}  // namespace win
}  // namespace tdos
