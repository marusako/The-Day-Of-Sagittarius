#include "chat_window.h"

#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdChatInput = 411;
constexpr int kChatMaxChars = 120;  // 入力欄の上限（送る前に sanitizeChat でさらに整える）

struct ChatData {
    std::wstring text;
};

HWND g_chatDialog = nullptr;  // 開いているチャット窓（なければ null。closeChatWindow が外から閉じる）

INT_PTR CALLBACK chatProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            g_chatDialog = dlg;
            SendDlgItemMessageW(dlg, kIdChatInput, EM_LIMITTEXT, kChatMaxChars, 0);
            return TRUE;  // 最初の部品（入力欄）にフォーカスが入る
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                wchar_t buf[kChatMaxChars + 8] = {};
                GetDlgItemTextW(dlg, kIdChatInput, buf, kChatMaxChars + 8);
                ChatData* d = reinterpret_cast<ChatData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                d->text = buf;
                if (d->text.empty()) {
                    EndDialog(dlg, IDCANCEL);  // 何も入力せずに Enter: 取り消し
                    return TRUE;
                }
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

bool showChatWindow(HWND owner, std::wstring& out) {
    ChatData data;
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(2);  // 部品の数（入力欄と、見えない既定ボタン）
    t.word(0);
    t.word(0);
    t.word(240);
    t.word(22);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"チャット（Enter で送信・Esc で取り消し）");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 4, 4, 232, 12, kIdChatInput, 0x0081, L"");
    t.item(BS_DEFPUSHBUTTON, 0, 0, 0, 0, IDOK, 0x0080, L"");  // Enter で送るための見えないボタン

    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, chatProc, reinterpret_cast<LPARAM>(&data));
    g_chatDialog = nullptr;
    if (r != IDOK) return false;
    out = data.text;
    return true;
}

void closeChatWindow() {
    if (g_chatDialog) PostMessageW(g_chatDialog, WM_COMMAND, IDCANCEL, 0);
}

}  // namespace win
}  // namespace tdos
