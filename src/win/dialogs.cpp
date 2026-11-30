#include "app.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdShips = 201;
constexpr int kIdCount = 202;

struct DialogData {
    int shipsEach;
    int count;
};

// DLGTEMPLATE をメモリ上に組み立てるための小道具。すべて WORD 単位で積む。
class TemplateBuilder {
public:
    void word(unsigned v) { buf_.push_back(static_cast<WORD>(v & 0xFFFFu)); }
    void dword(DWORD v) {
        word(v & 0xFFFFu);
        word((v >> 16) & 0xFFFFu);
    }
    void str(const wchar_t* s) {
        for (; *s; ++s) word(static_cast<unsigned>(*s));
        word(0);
    }
    void alignDword() {
        if (buf_.size() % 2 != 0) word(0);
    }
    void item(DWORD style, int x, int y, int cx, int cy, int id, unsigned classAtom, const wchar_t* title) {
        alignDword();
        dword(style | WS_CHILD | WS_VISIBLE);
        dword(0);
        word(static_cast<unsigned>(x));
        word(static_cast<unsigned>(y));
        word(static_cast<unsigned>(cx));
        word(static_cast<unsigned>(cy));
        word(static_cast<unsigned>(id));
        word(0xFFFFu);
        word(classAtom);
        str(title);
        word(0);  // 作成データなし
    }
    const DLGTEMPLATE* data() const { return reinterpret_cast<const DLGTEMPLATE*>(buf_.data()); }

private:
    std::vector<WORD> buf_;
};

INT_PTR CALLBACK dialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            const DialogData* d = reinterpret_cast<const DialogData*>(lp);
            SetDlgItemInt(dlg, kIdShips, static_cast<UINT>(d->shipsEach), FALSE);
            SetDlgItemInt(dlg, kIdCount, static_cast<UINT>(d->count), FALSE);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                BOOL ok1 = FALSE;
                BOOL ok2 = FALSE;
                UINT ships = GetDlgItemInt(dlg, kIdShips, &ok1, FALSE);
                UINT count = GetDlgItemInt(dlg, kIdCount, &ok2, FALSE);
                if (!ok1 || !ok2 || ships > 1000000u || count > 1000u) {
                    MessageBoxW(dlg, L"隻数と数には、0 以上の整数を入力してください。", L"分隊の設定",
                                MB_OK | MB_ICONWARNING);
                    return TRUE;
                }
                DialogData* d = reinterpret_cast<DialogData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                d->shipsEach = static_cast<int>(ships);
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

bool showSquadronDialog(HWND owner, int& shipsEach, int& count) {
    DialogData data = {shipsEach, count};
    TemplateBuilder t;
    // DLGTEMPLATE: style, exStyle, cdit, x, y, cx, cy（ダイアログ単位）
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(6);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(150);
    t.word(75);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"分隊の設定");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(SS_LEFT, 10, 12, 50, 10, -1, 0x0082, L"隻数");
    t.item(ES_NUMBER | ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 65, 10, 70, 14, kIdShips, 0x0081, L"");
    t.item(SS_LEFT, 10, 32, 50, 10, -1, 0x0082, L"数");
    t.item(ES_NUMBER | ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 65, 30, 70, 14, kIdCount, 0x0081, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 20, 54, 50, 14, IDOK, 0x0080, L"OK");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 80, 54, 50, 14, IDCANCEL, 0x0080, L"キャンセル");

    INT_PTR r = DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, dialogProc,
                                        reinterpret_cast<LPARAM>(&data));
    if (r != IDOK) return false;
    shipsEach = data.shipsEach;
    count = data.count;
    return true;
}

}  // namespace win
}  // namespace tdos
