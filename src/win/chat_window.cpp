#include "chat_window.h"

#include "dialog_template.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdChatInput = 411;
constexpr int kChatMaxChars = 120;  // 入力欄の上限（送る前に sanitizeChat でさらに整える）
// 窓の寸法はピクセルで決める（ダイアログ単位だと、画面の拡大率で上下左右の余白がそろわなくなるため）。
constexpr int kChatMargin = 12;     // 入力欄のまわりの余白（上下左右とも同じ）
constexpr int kChatClientW = 440;   // クライアント領域の幅
constexpr int kChatEditH = 26;      // 入力欄の高さ

struct ChatData {
    std::wstring text;
};

HFONT g_chatFont = nullptr;
HWND g_chatDialog = nullptr;  // 開いているチャット窓（なければ null。closeChatWindow が外から閉じる）

INT_PTR CALLBACK chatProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            g_chatDialog = dlg;
            // クライアント領域を固定の大きさにして、親の中央に置く（入力欄の上下左右の余白は同じ）
            RECT rc = {0, 0, kChatClientW, kChatMargin * 2 + kChatEditH};
            AdjustWindowRectEx(&rc, static_cast<DWORD>(GetWindowLongPtrW(dlg, GWL_STYLE)), FALSE, static_cast<DWORD>(GetWindowLongPtrW(dlg, GWL_EXSTYLE)));
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            RECT pr = {0, 0, 0, 0};
            GetWindowRect(GetParent(dlg), &pr);
            SetWindowPos(dlg, nullptr, pr.left + ((pr.right - pr.left) - w) / 2, pr.top + ((pr.bottom - pr.top) - h) / 2, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            NONCLIENTMETRICSW ncm = {};
            ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) g_chatFont = CreateFontIndirectW(&ncm.lfMessageFont);
            HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, kChatMargin, kChatMargin,
                                        kChatClientW - kChatMargin * 2, kChatEditH, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChatInput)),
                                        GetModuleHandleW(nullptr), nullptr);
            CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 0, 0, 0, 0, dlg, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)),
                            GetModuleHandleW(nullptr), nullptr);  // Enter で送るための見えないボタン
            if (edit) {
                if (g_chatFont) SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_chatFont), TRUE);
                SendMessageW(edit, EM_LIMITTEXT, kChatMaxChars, 0);
                SetFocus(edit);
            }
            return FALSE;  // フォーカスは自分で入力欄へ移した
        }
        case WM_DESTROY:
            if (g_chatFont) {
                DeleteObject(g_chatFont);
                g_chatFont = nullptr;
            }
            return FALSE;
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
    t.word(0);  // 部品の数（入力欄と見えない既定ボタンは、WM_INITDIALOG でピクセル指定で作る）
    t.word(0);
    t.word(0);
    t.word(240);
    t.word(22);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"チャット（Enter で送信・Esc で取り消し）");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");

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
