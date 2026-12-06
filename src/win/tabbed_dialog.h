#pragma once
#include "app.h"

namespace tdos {
namespace win {

// 「設定」と「開発」で共通の、タブ付きモーダルダイアログの部品。中身は WM_INITDIALOG で作る。
struct TabbedDialog {
    HFONT font = nullptr;
    HWND tab = nullptr;
    std::vector<std::vector<HWND>> pages;  // ページごとの子ウィンドウ
};

constexpr int kIdTab = 401;

// 子ウィンドウを作る。page が 0 以上ならそのページに属させ、負ならいつも表示する。
HWND mk(HWND dlg, TabbedDialog& d, int page, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w,
        int h, int id);

// ダイアログのフォントを覚え、タブを作る。戻り値はページの中身を置く矩形。
RECT buildTabs(HWND dlg, TabbedDialog& d, const wchar_t* const* names, int count);

// 下の OK / キャンセル。
void buildOkCancel(HWND dlg, TabbedDialog& d);

void showPage(TabbedDialog& d, int page);

// タブの切り替え（WM_NOTIFY から）。
void onTabNotify(TabbedDialog& d, LPARAM lp);

// TORPID の間隔のスライダー。値は 10 分の 1 秒単位（0..200）、位置は 0.5 秒単位（0..40）。0 は「なし」。
int intervalFromPos(int pos);
void refreshIntervalSlider(HWND track, HWND label, int tenths);

// 部品 0 個のテンプレートを作ってモーダルで開く。lp は WM_INITDIALOG に渡る。
INT_PTR runTabbedDialog(HWND owner, const wchar_t* title, DLGPROC proc, LPARAM lp);

}  // namespace win
}  // namespace tdos
