#include "cheat_window.h"

#include "app.h"
#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdInput = 401;
constexpr int kIdMessage = 402;

struct CheatData {
    CheatCommand command = CheatCommand::Unknown;
};

INT_PTR CALLBACK cheatProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            return TRUE;  // 最初の部品（入力欄）にフォーカスが入る
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                wchar_t buf[128] = {};
                GetDlgItemTextW(dlg, kIdInput, buf, 128);
                CheatCommand c = parseCheatCommand(narrow(buf));
                if (c == CheatCommand::Unknown) {
                    SetDlgItemTextW(dlg, kIdMessage, L"不明なコマンド");
                    SendDlgItemMessageW(dlg, kIdInput, EM_SETSEL, 0, -1);
                    SetFocus(GetDlgItem(dlg, kIdInput));
                    return TRUE;
                }
                CheatData* d = reinterpret_cast<CheatData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                d->command = c;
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

bool showCheatWindow(HWND owner, CheatCommand& out) {
    CheatData data;
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(5);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(170);
    t.word(90);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"コマンド入力");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 10, 10, 150, 14, kIdInput, 0x0081, L"");
    t.item(SS_LEFT, 10, 30, 150, 10, -1, 0x0082, L"scan / warp / hack");
    t.item(SS_LEFT, 10, 44, 150, 10, kIdMessage, 0x0082, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 30, 66, 50, 14, IDOK, 0x0080, L"実行");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 90, 66, 50, 14, IDCANCEL, 0x0080, L"閉じる");

    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, cheatProc,
                                        reinterpret_cast<LPARAM>(&data));
    if (r != IDOK) return false;
    out = data.command;
    return true;
}

}  // namespace win
}  // namespace tdos
