#include <string>

#include "app.h"
#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdCount = 202;
constexpr int kIdNote = 203;

struct DialogData {
    int count;
    int available;  // 今出せる最大数（kMaxFleets − 現在の艦隊数）
};

INT_PTR CALLBACK dialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            const DialogData* d = reinterpret_cast<const DialogData*>(lp);
            SetDlgItemInt(dlg, kIdCount, static_cast<UINT>(d->count), FALSE);
            const std::wstring note = L"発艦する分隊の数（1〜" + std::to_wstring(kMaxFleets - 1) +
                                      L"）。今は最大 " + std::to_wstring(d->available) + L" 個まで出せます。";
            SetDlgItemTextW(dlg, kIdNote, note.c_str());
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                BOOL ok = FALSE;
                UINT count = GetDlgItemInt(dlg, kIdCount, &ok, FALSE);
                if (!ok || count < 1u || count > static_cast<UINT>(kMaxFleets - 1)) {
                    const std::wstring msg = L"数には、1〜" + std::to_wstring(kMaxFleets - 1) + L" の整数を入力してください。";
                    MessageBoxW(dlg, msg.c_str(), L"分隊の設定", MB_OK | MB_ICONWARNING);
                    return TRUE;
                }
                DialogData* d = reinterpret_cast<DialogData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                d->count = static_cast<int>(count);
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

constexpr int kIdFullscreen = 211;
constexpr int kIdWindowed = 212;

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

bool showSquadronDialog(HWND owner, int& count, int available) {
    DialogData data = {count, available};
    TemplateBuilder t;
    // DLGTEMPLATE: style, exStyle, cdit, x, y, cx, cy（ダイアログ単位）
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(5);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(170);
    t.word(78);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"分隊の設定");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(SS_LEFT, 10, 8, 150, 20, kIdNote, 0x0082, L"");  // 説明（2 行まで。WM_INITDIALOG で文を入れる）
    t.item(SS_LEFT, 10, 36, 50, 10, -1, 0x0082, L"数");
    t.item(ES_NUMBER | ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 65, 34, 70, 14, kIdCount, 0x0081, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 30, 57, 50, 14, IDOK, 0x0080, L"OK");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 90, 57, 50, 14, IDCANCEL, 0x0080, L"キャンセル");

    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, dialogProc,
                                        reinterpret_cast<LPARAM>(&data));
    if (r != IDOK) return false;
    count = data.count;
    return true;
}

}  // namespace win
}  // namespace tdos
