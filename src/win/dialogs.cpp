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
constexpr int kIdEndResult = 231;
constexpr int kIdEndInfo = 232;
constexpr int kIdEndStatus = 233;
constexpr int kIdEndRematch = 234;
constexpr int kIdEndSave = 235;
constexpr int kIdEndTitle = 236;

struct EndDialogState {
    const EndDialogInfo* info = nullptr;
    EndChoice choice = EndChoice::Close;
    bool rematchClicked = false;  // ONLINE: 「再戦」を押して、相手の返事を待っている
    std::wstring status;
};

void setEndStatus(HWND dlg, EndDialogState& st, const std::wstring& text) {
    if (text == st.status) return;
    st.status = text;
    SetDlgItemTextW(dlg, kIdEndStatus, text.c_str());
}

INT_PTR CALLBACK endDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    EndDialogState* st = reinterpret_cast<EndDialogState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            st = reinterpret_cast<EndDialogState*>(lp);
            const EndDialogInfo& info = *st->info;
            const wchar_t* result = info.winner == kDrawWinner ? L"引き分け" : (info.winner == info.humanTeam ? L"勝利" : L"敗北");
            SetDlgItemTextW(dlg, kIdEndResult, result);
            if (info.bigFont) SendMessageW(GetDlgItem(dlg, kIdEndResult), WM_SETFONT, reinterpret_cast<WPARAM>(info.bigFont), TRUE);
            std::wstring detail = L"対戦時間 " + widen(elapsedText(info.seconds)) + L"  ・  " + std::to_wstring(info.players) + L"v" +
                                  std::to_wstring(info.players) + L"  ・  " + (info.online ? L"ONLINE" : L"OFFLINE");
            SetDlgItemTextW(dlg, kIdEndInfo, detail.c_str());
            setEndStatus(dlg, *st, info.status);
            EnableWindow(GetDlgItem(dlg, kIdEndRematch), info.canRematch ? TRUE : FALSE);
            EnableWindow(GetDlgItem(dlg, kIdEndSave), info.canSave ? TRUE : FALSE);
            SendMessageW(dlg, DM_SETDEFID, info.canRematch ? kIdEndRematch : kIdEndTitle, 0);
            if (info.poll) SetTimer(dlg, 1, 200, nullptr);
            return TRUE;
        }
        case WM_TIMER:
            if (st && st->info->poll) {
                const EndDialogInfo::Live live = st->info->poll();
                if (live.ready) {
                    st->choice = EndChoice::Rematch;
                    KillTimer(dlg, 1);
                    EndDialog(dlg, IDOK);
                    return TRUE;
                }
                setEndStatus(dlg, *st, live.status);
                EnableWindow(GetDlgItem(dlg, kIdEndRematch), (live.canRematch && !st->rematchClicked) ? TRUE : FALSE);
            }
            return TRUE;
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            if (st && id == kIdEndRematch) {
                if (st->info->onRematchClick) {  // ONLINE: 希望を送って、相手の返事を待つ（揃ったら poll が閉じる）
                    st->rematchClicked = true;
                    st->info->onRematchClick();
                    EnableWindow(GetDlgItem(dlg, kIdEndRematch), FALSE);
                    SendMessageW(dlg, DM_SETDEFID, kIdEndTitle, 0);
                } else {
                    st->choice = EndChoice::Rematch;
                    EndDialog(dlg, IDOK);
                }
                return TRUE;
            }
            if (st && id == kIdEndSave) {
                bool ok = false;
                const std::wstring text = st->info->onSave ? st->info->onSave(ok) : std::wstring();
                st->status.clear();
                setEndStatus(dlg, *st, text);
                if (ok) EnableWindow(GetDlgItem(dlg, kIdEndSave), FALSE);
                return TRUE;
            }
            if (st && id == kIdEndTitle) {
                st->choice = EndChoice::Title;
                if (st->info->poll) KillTimer(dlg, 1);
                EndDialog(dlg, IDOK);
                return TRUE;
            }
            if (id == IDCANCEL) {  // ×・Esc: ウィンドウだけ閉じる（結果の画面を見られる）
                if (st && st->info->poll) KillTimer(dlg, 1);
                EndDialog(dlg, IDCANCEL);
                return TRUE;
            }
            break;
        }
    }
    return FALSE;
}

// 1 つの種類の勝敗の行（例: "OFFLINE   勝 5  負 3  勝率 62%"）。引き分けがあるときだけ「引き分け N」を足す。
std::wstring kindLine(const wchar_t* label, const std::vector<MatchRecord>& all, RecordFilter f) {
    const RecordTotals t = totalsOf(all, f);
    std::wstring line = std::wstring(label) + L"   勝 " + std::to_wstring(t.wins) + L"  負 " + std::to_wstring(t.losses);
    if (t.draws > 0) line += L"  引き分け " + std::to_wstring(t.draws);
    return line + L"  勝率 " + std::to_wstring(t.winPercent()) + L"%";
}

// 出撃数と、OFFLINE・ONLINE の割合（例: "出撃数 12 戦   OFFLINE 67%（8 戦） / ONLINE 33%（4 戦）"）。割合は OFFLINE を四捨五入し、ONLINE は残り。
std::wstring sortieLine(const std::vector<MatchRecord>& all) {
    const int off = totalsOf(all, RecordFilter::Offline).total();
    const int on = totalsOf(all, RecordFilter::Online).total();
    const int total = off + on;
    std::wstring line = L"出撃数 " + std::to_wstring(total) + L" 戦";
    if (total > 0) {
        const int offPercent = (off * 100 + total / 2) / total;
        line += L"   OFFLINE " + std::to_wstring(offPercent) + L"%（" + std::to_wstring(off) + L" 戦） / ONLINE " +
                std::to_wstring(100 - offPercent) + L"%（" + std::to_wstring(on) + L" 戦）";
    }
    return line;
}

INT_PTR CALLBACK recordDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            const std::vector<MatchRecord>& all = *reinterpret_cast<const std::vector<MatchRecord>*>(lp);
            SetDlgItemTextW(dlg, kIdRecordTotals,
                            (sortieLine(all) + L"\r\n" + kindLine(L"OFFLINE", all, RecordFilter::Offline) + L"\r\n" +
                             kindLine(L"ONLINE ", all, RecordFilter::Online))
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

EndChoice showEndDialog(HWND owner, const EndDialogInfo& info) {
    EndDialogState st;
    st.info = &info;
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(6);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(220);
    t.word(134);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"終戦");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(SS_CENTER, 10, 8, 200, 40, kIdEndResult, 0x0082, L"");
    t.item(SS_CENTER, 10, 52, 200, 12, kIdEndInfo, 0x0082, L"");
    t.item(SS_CENTER, 10, 70, 200, 24, kIdEndStatus, 0x0082, L"");
    t.item(BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, 8, 104, 62, 18, kIdEndRematch, 0x0080, L"再戦");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 76, 104, 70, 18, kIdEndSave, 0x0080, L"リプレイを保存");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 152, 104, 60, 18, kIdEndTitle, 0x0080, L"タイトルへ");
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, endDialogProc, reinterpret_cast<LPARAM>(&st));
    return st.choice;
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
