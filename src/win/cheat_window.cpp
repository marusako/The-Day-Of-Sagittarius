#include "cheat_window.h"

#include "app.h"
#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdInput = 401;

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
                    MessageBeep(MB_ICONEXCLAMATION);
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
    t.word(2);  // 部品の数（入力欄と、見えない既定ボタン）
    t.word(0);
    t.word(0);
    t.word(120);
    t.word(22);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"コマンド入力");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 4, 4, 112, 12, kIdInput, 0x0081, L"");
    t.item(BS_DEFPUSHBUTTON, 0, 0, 0, 0, IDOK, 0x0080, L"");  // Enter で実行するための見えないボタン

    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, cheatProc,
                                        reinterpret_cast<LPARAM>(&data));
    if (r != IDOK) return false;
    out = data.command;
    return true;
}

}  // namespace win
}  // namespace tdos
