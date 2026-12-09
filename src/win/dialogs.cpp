#include <string>

#include "app.h"
#include "core/record.h"
#include "core/view.h"
#include "dialog_template.h"
#include "replay_io.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdFullscreen = 211;
constexpr int kIdWindowed = 212;
constexpr int kIdRecordTotals = 221;   // 出撃数（上の中央）
constexpr int kIdRecordList = 222;     // 戦歴（新しい順の一覧）
constexpr int kIdRecordRatio = 223;    // offline・online の割合（上の中央・2 行目）
constexpr int kIdRecordOffline = 224;  // 左の列（OFFLINE の勝数・負数・勝率）
constexpr int kIdRecordOnline = 225;   // 右の列（ONLINE の勝数・負数・勝率）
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

// 1 つの種類の列（例: "OFFLINE\r\n勝数：5\r\n負数：3\r\n勝率：62%"）。引き分けがあるときだけ「引き分け：N」を、負数の次の行に足す。
std::wstring kindColumn(const wchar_t* label, const std::vector<MatchRecord>& all, RecordFilter f) {
    const RecordTotals t = totalsOf(all, f);
    std::wstring col = std::wstring(label) + L"\r\n勝数：" + std::to_wstring(t.wins) + L"\r\n負数：" + std::to_wstring(t.losses);
    if (t.draws > 0) col += L"\r\n引き分け：" + std::to_wstring(t.draws);
    return col + L"\r\n勝率：" + std::to_wstring(t.winPercent()) + L"%";
}

// 出撃数（例: "出撃数：12戦"）。
std::wstring sortieCountLine(const std::vector<MatchRecord>& all) {
    const int total = totalsOf(all, RecordFilter::Offline).total() + totalsOf(all, RecordFilter::Online).total();
    return L"出撃数：" + std::to_wstring(total) + L"戦";
}

// offline と online の割合（例: "offline67%（8戦）／online33%（4戦）"）。割合は offline を四捨五入し、online は残り。0 戦のときは空。
std::wstring sortieRatioLine(const std::vector<MatchRecord>& all) {
    const int off = totalsOf(all, RecordFilter::Offline).total();
    const int on = totalsOf(all, RecordFilter::Online).total();
    const int total = off + on;
    if (total == 0) return std::wstring();
    const int offPercent = (off * 100 + total / 2) / total;
    return L"offline" + std::to_wstring(offPercent) + L"%（" + std::to_wstring(off) + L"戦）／online" +
           std::to_wstring(100 - offPercent) + L"%（" + std::to_wstring(on) + L"戦）";
}

INT_PTR CALLBACK recordDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            const std::vector<MatchRecord>& all = *reinterpret_cast<const std::vector<MatchRecord>*>(lp);
            SetDlgItemTextW(dlg, kIdRecordTotals, sortieCountLine(all).c_str());
            SetDlgItemTextW(dlg, kIdRecordRatio, sortieRatioLine(all).c_str());
            SetDlgItemTextW(dlg, kIdRecordOffline, kindColumn(L"OFFLINE", all, RecordFilter::Offline).c_str());
            SetDlgItemTextW(dlg, kIdRecordOnline, kindColumn(L"ONLINE", all, RecordFilter::Online).c_str());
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

constexpr int kIdReplayList = 241;
constexpr int kIdReplayPlay = 242;
constexpr int kIdReplayNote = 243;

struct ReplayListState {
    ReplayData* out = nullptr;
    std::vector<ReplayData> datas;
    std::vector<char> playable;
};

INT_PTR CALLBACK replayListProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    ReplayListState* st = reinterpret_cast<ReplayListState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG: {
            st = reinterpret_cast<ReplayListState*>(lp);
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            const HWND list = GetDlgItem(dlg, kIdReplayList);
            const std::vector<std::wstring> names = listReplayFiles();
            for (const std::wstring& n : names) {
                std::wstring label = n.size() > 6 ? n.substr(0, n.size() - 6) : n;  // 拡張子 .tdosr を除く
                for (wchar_t& c : label)
                    if (c == L'_') c = L' ';
                ReplayData d;
                std::string text, err;
                std::wstring why;
                bool ok = false;
                if (!readReplayFile(n, text) || !parseReplay(text, d, &err)) {
                    why = L"読めません";
                } else {
                    if (d.simVersion != kSimVersion) {
                        why = L"ルールの版が違うため再生できません";
                    } else {
                        ok = true;
                        const RecordResult r = recordResultFor(d.winner, d.humanTeam);
                        label += r == RecordResult::Win ? L"  勝利" : (r == RecordResult::Lose ? L"  敗北" : L"  引き分け");
                        label += L"  " + widen(elapsedText(d.ticks / kTicksPerSec));
                    }
                }
                if (!ok) label += L"  （" + why + L"）";
                st->datas.push_back(ok ? d : ReplayData());
                st->playable.push_back(ok ? 1 : 0);
                SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            }
            if (names.empty()) SetDlgItemTextW(dlg, kIdReplayNote, L"まだリプレイがありません。対戦が終わったら、終戦のウィンドウで「リプレイを保存」を押すと、ここに並びます。");
            EnableWindow(GetDlgItem(dlg, kIdReplayPlay), FALSE);
            return TRUE;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wp);
            const HWND list = GetDlgItem(dlg, kIdReplayList);
            if (id == kIdReplayList && HIWORD(wp) == LBN_SELCHANGE) {
                const int sel = static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0));
                EnableWindow(GetDlgItem(dlg, kIdReplayPlay), sel >= 0 && sel < static_cast<int>(st->playable.size()) && st->playable[static_cast<size_t>(sel)]);
                return TRUE;
            }
            if (id == kIdReplayPlay || (id == kIdReplayList && HIWORD(wp) == LBN_DBLCLK)) {
                const int sel = static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && sel < static_cast<int>(st->playable.size()) && st->playable[static_cast<size_t>(sel)]) {
                    *st->out = st->datas[static_cast<size_t>(sel)];
                    EndDialog(dlg, IDOK);
                }
                return TRUE;
            }
            if (id == IDCANCEL) {
                EndDialog(dlg, IDCANCEL);
                return TRUE;
            }
            break;
        }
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
    // 配置は、ユーザーの図（上に出撃数と割合、その下に OFFLINE・ONLINE の 2 列、その下に戦歴の一覧）
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(7);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(300);
    t.word(222);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"戦績");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(SS_CENTER, 10, 8, 280, 12, kIdRecordTotals, 0x0082, L"");
    t.item(SS_CENTER, 10, 22, 280, 12, kIdRecordRatio, 0x0082, L"");
    t.item(SS_LEFT, 24, 44, 120, 52, kIdRecordOffline, 0x0082, L"");
    t.item(SS_LEFT, 164, 44, 120, 52, kIdRecordOnline, 0x0082, L"");
    t.item(SS_LEFT, 10, 102, 60, 10, 0, 0x0082, L"戦歴");
    t.item(ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 10, 114, 280, 84,
           kIdRecordList, 0x0081, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 125, 203, 50, 14, IDOK, 0x0080, L"閉じる");
    DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, recordDialogProc,
                            reinterpret_cast<LPARAM>(&records));
}

bool showReplayListDialog(HWND owner, ReplayData& out) {
    ReplayListState st;
    st.out = &out;
    TemplateBuilder t;
    t.dword(DS_MODALFRAME | DS_CENTER | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    t.dword(0);
    t.word(4);  // 部品の数
    t.word(0);
    t.word(0);
    t.word(300);
    t.word(196);
    t.word(0);  // メニューなし
    t.word(0);  // 既定のダイアログクラス
    t.str(L"リプレイ");
    t.word(9);  // フォントの大きさ
    t.str(L"MS Shell Dlg");
    t.item(LBS_NOTIFY | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 10, 10, 280, 140, kIdReplayList, 0x0083, L"");
    t.item(SS_LEFT, 10, 154, 280, 22, kIdReplayNote, 0x0082, L"");
    t.item(BS_DEFPUSHBUTTON | WS_TABSTOP | WS_GROUP, 90, 178, 50, 14, kIdReplayPlay, 0x0080, L"再生");
    t.item(BS_PUSHBUTTON | WS_TABSTOP, 160, 178, 50, 14, IDCANCEL, 0x0080, L"閉じる");
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.data(), owner, replayListProc, reinterpret_cast<LPARAM>(&st)) == IDOK;
}

}  // namespace win
}  // namespace tdos
