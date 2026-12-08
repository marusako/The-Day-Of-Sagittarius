#include <string>

#include "app.h"
#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdFullscreen = 211;
constexpr int kIdWindowed = 212;
constexpr int kIdRecordTotals = 221;
constexpr int kIdRecordList = 222;

// 通算 1 行（例: "全体    12 戦  7 勝  4 敗  1 引き分け  勝率 58%"）。
std::wstring totalsLine(const wchar_t* label, const std::vector<MatchRecord>& all, RecordFilter f) {
    const RecordTotals t = totalsOf(all, f);
    return std::wstring(label) + L"  " + std::to_wstring(t.total()) + L" 戦  " + std::to_wstring(t.wins) + L" 勝  " +
           std::to_wstring(t.losses) + L" 敗  " + std::to_wstring(t.draws) + L" 引き分け  勝率 " +
           std::to_wstring(t.winPercent()) + L"%";
}

INT_PTR CALLBACK recordDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            const std::vector<MatchRecord>& all = *reinterpret_cast<const std::vector<MatchRecord>*>(lp);
            SetDlgItemTextW(dlg, kIdRecordTotals,
                            (totalsLine(L"全体   ", all, RecordFilter::All) + L"\r\n" +
                             totalsLine(L"OFFLINE", all, RecordFilter::Offline) + L"\r\n" +
                             totalsLine(L"ONLINE ", all, RecordFilter::Online))
                                .c_str());
            std::wstring list;
            if (all.empty()) list = L"まだ記録がありません。対戦が終わると、ここに残ります。";
            for (size_t i = all.size(); i-- > 0;) list += widen(formatRecordLine(all[i])) + L"\r\n";  // 新しい順
            SetDlgItemTextW(dlg, kIdRecordList, list.c_str());
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
                EndDialog(dlg, IDOK);
                return TRUE;
            }
            break;
    }
    return FALSE;
}

INT_PTR CALLBACK displayDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            const bool* fullscreen = reinterpret_cast<const bool*>(lp);
            CheckRadioButton(dlg, kIdFullscreen, kIdWindowed, *fullscreen ? kIdFullscreen : kIdWindowed);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                bool* fullscreen = reinterpret_cast<bool*>(GetWindowLongPtrW(dlg, DWLP_USER));
                *fullscreen = IsDlgButtonChecked(dlg, kIdFullscreen) == BST_CHECKED;
                EndDialog(dlg, IDOK);
                return TRUE;
            }
            if (LOWORD(wp) == IDCANCEL) {
                EndDialog(dlg, IDCANCEL);
                return TRUE;
            }
            return FALSE;
        default:
            return FALSE;
    }
}

}  // namespace

bool showDisplayDialog(HWND owner, bool& fullscreen) {
    bool value = fullscreen;
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(4);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(150);
    t.word(80);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"ウィンドウ");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 20, 12, 110, 12, kIdFullscreen, 0x0080, L"フルスクリーン");
    t.item(BS_AUTORADIOBUTTON | WS_TABSTOP, 20, 30, 110, 12, kIdWindowed, 0x0080, L"標準ウィンドウ");
    t.item(BS_DEFPUSHBUTTON | WS_GROUP | WS_TABSTOP, 20, 56, 50, 14, IDOK, 0x0080, L"OK");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 80, 56, 50, 14, IDCANCEL, 0x0080, L"キャンセル");

    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, displayDialogProc,
                                        reinterpret_cast<LPARAM>(&value));
    if (r != IDOK) return false;
    fullscreen = value;
    return true;
}

void showRecordDialog(HWND owner, const std::vector<MatchRecord>& records) {
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(3);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(260);
    t.word(200);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"戦績");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(SS_LEFT, 10, 8, 240, 36, kIdRecordTotals, 0x0082, L"");
    t.item(ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 10, 50, 240, 120,
           kIdRecordList, 0x0081, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 105, 178, 50, 14, IDOK, 0x0080, L"閉じる");
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, recordDialogProc,
                            reinterpret_cast<LPARAM>(&records));
}

}  // namespace win
}  // namespace tdos
