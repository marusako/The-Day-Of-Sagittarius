#include "squad_window.h"

#include <string>

#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdCombo = 501;

struct SquadData {
    int limit = 1;
    int count = 1;
};

INT_PTR CALLBACK squadProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            SquadData* d = reinterpret_cast<SquadData*>(lp);
            HWND combo = GetDlgItem(dlg, kIdCombo);
            for (int i = 1; i <= d->limit; ++i) {
                const std::wstring s = std::to_wstring(i) + L" 隻";
                SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
            }
            const int sel = d->count < 1 ? 1 : (d->count > d->limit ? d->limit : d->count);
            SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(sel - 1), 0);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                SquadData* d = reinterpret_cast<SquadData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                const LRESULT sel = SendDlgItemMessageW(dlg, kIdCombo, CB_GETCURSEL, 0, 0);
                if (sel != CB_ERR) d->count = static_cast<int>(sel) + 1;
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

bool showSquadWindow(HWND owner, int limit, int& count) {
    if (limit < 1) return false;
    SquadData data;
    data.limit = limit;
    data.count = count;
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(4);  // 部品の数（説明・選択・OK・キャンセル）
    t.word(0);
    t.word(0);
    t.word(150);
    t.word(62);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"分隊設定");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(SS_LEFT, 8, 8, 134, 10, -1, 0x0082, L"次に発艦する分隊の数");
    t.item(CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 8, 22, 70, 120, kIdCombo, 0x0085, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 32, 42, 50, 14, IDOK, 0x0080, L"OK");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 90, 42, 50, 14, IDCANCEL, 0x0080, L"キャンセル");
    const INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, squadProc,
                                              reinterpret_cast<LPARAM>(&data));
    if (r != IDOK) return false;
    count = data.count;
    return true;
}

}  // namespace win
}  // namespace tdos
