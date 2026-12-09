#include <algorithm>

#include "core/version.h"
#include "se.h"
#include "tabbed_dialog.h"
#include "updater.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdList = 410;
constexpr int kIdChange = 411;
constexpr int kIdReset = 412;
constexpr int kIdVolume0 = 420;  // 420..426 が マスター / BGM / SE / SE の種類ごと 4 本（TORPID・レーザー・分隊の撃破・艦隊の撃破）
constexpr int kVolumeRows = 3 + kSoundKinds;
constexpr int kIdName = 430;
constexpr int kIdUpdate = 431;
constexpr int kIdArmy = 433;
constexpr int kIdChatFilter = 434;
#ifndef TDOS_DEV_FEATURES
#endif
constexpr int kPageCount = 4;

// 背景、勝ち負け、用語、操作の順。EDIT 欄の改行は CR+LF。
const wchar_t kGameDescription[] =
    L"【背景】\r\n"
    L"時は途方も無く先の未来。宇宙への進出が当たり前となった時代に起きたとある恒星間での領地争いを舞台としている。\r\n"
    L"\r\n"
    L"【勝ち負け】\r\n"
    L"チームの1人目の艦隊（★1-1）を撃破すれば勝ち、撃破されると負けです。制限時間は10分で、時間切れのときは、1人目の艦隊の隻数が多いほうの勝ちです（同じなら引き分け）。経過時間と残り時間は、MAP左上に「経過/残り」（00:00/00:00）の形で出ます。\r\n"
    L"\r\n"
    L"【用語】\r\n"
    L"・艦隊: 自分の本体（旗艦）です。レーザーとTORPIDを撃てます。艦隊を操縦中は、MAP左上のズームの右に「＊」が付きます。\r\n"
    L"・分隊: 艦隊から出す小さな偵察部隊です。武器はありません。\r\n"
    L"・視界（索敵）: 艦隊と分隊のまわりの明るい範囲です。敵は味方の視界の中にいるときだけ見えます。\r\n"
    L"・速度: 艦隊は0〜4の5段階です（0は停止）。速いほどレーザーの火力が少し下がります（0が1.0倍、2が0.8倍、4が0.6倍）。対戦は2速で始まります。分隊の速度は決まっていて、ふだんは艦隊の最速と同じ、集合中は1.5倍になります。\r\n"
    L"・能力配分: 出撃前に、速度・防御・攻撃へポイントを割り振ります。\r\n"
    L"・ロックオン: 狙う敵を決めることです。\r\n"
    L"・？: 敵を見失った位置に、しばらく表示されます。\r\n"
    L"・CPU Lv1〜4（敵味方で同じレベル）: Lv1〜3は、Lvが高いほどCPUが使う分隊が多くなります（艦隊と合わせて10・15・20）。Lv4はLv3と同じ数で、分隊への指示に制限がありません。\r\n"
    L"\r\n"
    L"【攻撃】\r\n"
    L"・レーザー（右クリック）: 敵の艦隊を撃ちます。ONにすると、射程内の見える敵艦隊を自動で撃ちます（最初はOFF）。当てている間、隻数が減り続けます。見えていた敵の艦隊がすべて視界から外れるとOFFに戻ります。Shift+右クリックで「固定」ONになり、見えなくなってもOFFに戻らず、敵が見えたら自動で撃ち直します（ONの状態でShift+右クリックでも固定になります）。ONも固定も、解除は右クリックです。レーザーはマウスだけで操作します（キーはありません）。\r\n"
    L"・TORPID（E）: 敵の分隊を撃ち、当たると撃破します。射程内の見える敵分隊すべてへ、1発ずつ飛びます（分隊はロックオンできません）。発動できる回数は決まっていて（最初は10回）、補充はありません。残りの回数は、MAP左上に出ます。\r\n"
    L"・迎撃: TORPIDが敵の艦隊円（艦隊の周りの小さな円）に入ると、迎撃されて消えます（小さな爆発が出ます。音は分隊の撃破と同じです）。艦隊円の中にいる分隊には、TORPIDが届きません。\r\n"
    L"\r\n"
    L"【分隊の操作】\r\n"
    L"・R（CHANGE）: 分隊設定のウィンドウを開き、次に発艦する分隊の数を選びます。\r\n"
    L"・F（DEPLOY）: 分隊設定で選んだ数の分隊を発艦して、操作をその分隊に移します（2つ以上のときは同時操作）。分隊を操作中に押したときは、その分隊の艦隊から発艦します。撃破された分隊の枠は、20秒たつまで発艦に使えません（MAP左上の「発艦中/20(発艦中+発艦可能)」で分かります）。\r\n"
    L"・Tab: 艦隊と分隊を切り替えます。\r\n"
    L"・Q: 分隊を艦隊へ集合させます。集合中は少し速くなります。集合中の分隊（艦隊を選んでいるときはその全分隊）にもう一度押すとキャンセルして、集合前の指示・行動に戻ります。\r\n"
    L"\r\n"
    L"【移動と視点】\r\n"
    L"・艦隊や分隊を左クリックで選び、空いている場所を左クリックすると目的地を指定できます。\r\n"
    L"・Shiftを押しながら味方の分隊を左クリックすると、複数操作に加える・外すができます（艦隊は加えられず、艦隊を選んでいるときは艦隊の選択が外れます）。選んだ分隊に、移動地点（左クリック）・集合（Q）を同時に指示でき、命令を1つ出すと解除されて親の艦隊の操作に戻ります。\r\n"
    L"・敵の艦隊を左クリックするとロックオン、もう一度で解除します（敵の分隊はロックオンできません）。\r\n"
    L"・速度: 数字キー、SPEEDのボタン、Shift+マウスホイール（上で速く、下で遅く）で変えます。\r\n"
    L"・視点: WASD・矢印キー、WAYボタン（押している間）、ミニマップのクリックで動かします。マウスホイールで拡大・縮小します。\r\n"
    L"・敵の艦隊円の中にも入れます。ただし艦隊の本体は他の艦隊・分隊と重なりません。分隊は、止まっている分隊どうしは重なりませんが、動いている分隊は他の分隊と重なって通り抜けます。\r\n"
    L"・C: 視点を操作中の艦隊に固定します。\r\n"
    L"・X: 自分の分隊の移動線を表示・非表示にします。\r\n"
    L"・Esc: 一時停止します。\r\n"
    L"\r\n"
    L"【ログとチャット】\r\n"
    L"・MAP左下に、開戦・終戦、艦隊の轟沈、敵艦隊の発見が出ます。敵艦隊の発見は、最後に見えてから30秒以上たって見つけたときだけ出ます。各行は20秒（チャットは30秒）で薄くなって消え、同時に出るのは6行までです。ONLINEで相手が送ったチャットは赤で出ます（自分のチャットは緑）。\r\n"
    L"・Enter: チャットの入力ウィンドウを出します（OFFLINEでもONLINEでも使えます）。入力してEnterで送り、ONLINEでは相手にも届きます。何も入力せずにEnter、またはEscで取り消します。ウィンドウを開いている間も時間は進みます。ウィンドウを開いている間は、ゲームのキーやマウスは使えません。過去のログもまとめて表示されます。\r\n"
    L"・チャットに含まれる不適切な言葉は「*」で隠れます（自分の画面に出る自分の発言も隠れます。相手の画面では、相手の設定で隠れるかが決まります）。「設定」の「その他」で、隠すかどうかを切り替えられます（初期設定は隠す）。\r\n"
    L"\r\n"
    L"（キーは初期設定の場合です）\r\n";

struct DlgState : TabbedDialog {
    Settings* target = nullptr;
    Settings work;
    int initialTab = 0;
    HWND list = nullptr;
    HWND trackbar[kVolumeRows] = {};
    HWND valueLabel[kVolumeRows] = {};
    HWND effectiveLabel = nullptr;
    HWND armyEdit = nullptr;
    HWND nameEdit = nullptr;
    HWND chatFilterCheck = nullptr;  // 「不適切な言葉を * で隠す」
#ifndef TDOS_DEV_FEATURES
#endif
    HWND mouseNote = nullptr;  // キー配置ページの灰色の説明行
};

// ---- キー入力の受付（「変更」を押したあと、次に押したキーを取る小さなウィンドウ） ----

const wchar_t kCaptureClass[] = L"TdosKeyCapture";

struct CaptureState {
    int vk = 0;  // 0 は取り消し
    bool done = false;
    HFONT font = nullptr;
    std::wstring prompt;
};

bool isModifierKey(int vk) {
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN ||
           vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU ||
           vk == VK_RMENU || vk == VK_CAPITAL;
}

LRESULT CALLBACK captureProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    CaptureState* cs = reinterpret_cast<CaptureState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            const CREATESTRUCTW* c = reinterpret_cast<const CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(c->lpCreateParams));
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (cs) {
                int vk = static_cast<int>(wp);
                if (isModifierKey(vk)) return 0;
                cs->vk = (vk == VK_ESCAPE) ? 0 : vk;
                cs->done = true;
            }
            return 0;
        case WM_SYSCHAR:
            return 0;
        case WM_CLOSE:
            if (cs) {
                cs->vk = 0;
                cs->done = true;
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (cs) {
                HGDIOBJ old = SelectObject(dc, cs->font ? cs->font : GetStockObject(DEFAULT_GUI_FONT));
                SetBkMode(dc, TRANSPARENT);
                DrawTextW(dc, cs->prompt.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
                SelectObject(dc, old);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 押されたキーの仮想キーコード。Esc・閉じるで 0（取り消し）。
int captureKey(HWND owner, HFONT font, const std::wstring& actionName) {
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = captureProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
        wc.lpszClassName = kCaptureClass;
        if (!RegisterClassExW(&wc)) return 0;
        registered = true;
    }
    CaptureState cs;
    cs.font = font;
    cs.prompt = L"「" + actionName + L"」に割り当てるキーを押してください。\n（Esc で取り消し）";

    RECT orc;
    GetWindowRect(owner, &orc);
    const int w = 380;
    const int h = 130;
    int x = static_cast<int>(orc.left) + (static_cast<int>(orc.right - orc.left) - w) / 2;
    int y = static_cast<int>(orc.top) + (static_cast<int>(orc.bottom - orc.top) - h) / 2;
    EnableWindow(owner, FALSE);
    HWND cap = CreateWindowExW(WS_EX_DLGMODALFRAME, kCaptureClass, L"キーの割り当て",
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, w, h, owner, nullptr, inst,
                               &cs);
    if (!cap) {
        EnableWindow(owner, TRUE);
        return 0;
    }
    SetForegroundWindow(cap);
    SetFocus(cap);
    MSG m;
    while (!cs.done) {
        BOOL r = GetMessageW(&m, nullptr, 0, 0);
        if (r == 0) {
            PostQuitMessage(static_cast<int>(m.wParam));  // アプリ終了の要求は取りこぼさない
            break;
        }
        if (r < 0) break;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    EnableWindow(owner, TRUE);
    DestroyWindow(cap);
    SetActiveWindow(owner);
    return cs.vk;
}

std::wstring keyName(int vk) {
    UINT sc = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    LONG lparam = static_cast<LONG>(sc << 16);
    switch (vk) {
        case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
        case VK_END: case VK_HOME: case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
            lparam |= (1L << 24);  // 拡張キー
            break;
        default:
            break;
    }
    wchar_t buf[64] = {};
    int n = GetKeyNameTextW(lparam, buf, 64);
    if (n > 0 && sc != 0) return std::wstring(buf, static_cast<size_t>(n));
    wchar_t hex[16];
    wsprintfW(hex, L"VK 0x%02X", vk);
    return hex;
}

// ---- 設定ダイアログ本体 ----

// 変えられない固定のキー（一覧の下に「（固定）」で並べる）。対戦中の操作と、リプレイ再生中の操作。
struct FixedKey {
    const wchar_t* name;
    const wchar_t* key;
};
const FixedKey kFixedKeys[] = {
    {L"視点移動", L"↑ ↓ ← →（設定のキーと併用）"},
    {L"一時停止（OFFLINE）", L"Esc"},
    {L"移動線の表示", L"X（割り当てた操作が優先）"},
    {L"チャット", L"Enter（空なら取り消し）"},
    {L"速度 0〜4", L"テンキー 0〜4"},
    {L"分隊の発艦", L"テンキー 5"},
    {L"分隊設定", L"テンキー 6"},
    {L"リプレイ 再生/停止", L"Space"},
    {L"リプレイ 速度", L"1・2・3・4（×1・×2・×4・×8）"},
    {L"リプレイ 10 秒", L"J 戻る・L 進む"},
    {L"リプレイ 視界", L"V（自分・相手・全体）"},
    {L"リプレイ 終了", L"Esc"},
};
constexpr int kFixedKeyCount = static_cast<int>(sizeof(kFixedKeys) / sizeof(kFixedKeys[0]));

void refreshKeyList(DlgState& st) {
    LRESULT sel = SendMessageW(st.list, LB_GETCURSEL, 0, 0);
    SendMessageW(st.list, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < kActionCount; ++i) {
        std::wstring line = widen(actionLabel(static_cast<Action>(i))) + L"\t" + keyName(st.work.keys[i]);
        SendMessageW(st.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    for (const FixedKey& f : kFixedKeys) {
        const std::wstring line = std::wstring(f.name) + L"（固定）\t" + f.key;
        SendMessageW(st.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    if (sel != LB_ERR) SendMessageW(st.list, LB_SETCURSEL, static_cast<WPARAM>(sel), 0);
}

int& volumeRef(Settings& s, int i) {
    if (i >= 3) return s.seKindVolume[i - 3];
    return i == 0 ? s.masterVolume : (i == 1 ? s.bgmVolume : s.seVolume);
}

const SoundId kKindIds[kSoundKinds] = {SoundId::MissileFired, SoundId::CannonFired, SoundId::Destroyed, SoundId::FleetDestroyed};

// 種類 k の音を、いまの音量で 1 回鳴らす（スライダーを動かしたときの試聴）。
void previewKind(const Settings& s, int k) {
#ifdef TDOS_DEV_FEATURES
    const SoundTune& tune = s.sound[k];
#else
    const SoundTune tune = defaultSettings().sound[k];
#endif
    previewSound(kKindIds[k], effectiveSeKindPercent(s.masterVolume, s.seVolume, s.seKindVolume[k]), tune);
}

void refreshVolume(DlgState& st) {
    for (int i = 0; i < kVolumeRows; ++i) {
        int v = volumeRef(st.work, i);
        if (static_cast<int>(SendMessageW(st.trackbar[i], TBM_GETPOS, 0, 0)) != v)
            SendMessageW(st.trackbar[i], TBM_SETPOS, TRUE, v);
        SetWindowTextW(st.valueLabel[i], (std::to_wstring(v) + L" / 10").c_str());
    }
    int bgm = effectiveVolumePercent(st.work.masterVolume, st.work.bgmVolume);
    int se = effectiveVolumePercent(st.work.masterVolume, st.work.seVolume);
    std::wstring t = L"実際の大きさ: BGM " + std::to_wstring(bgm) + L" %  SE " + std::to_wstring(se) +
                     L" %（マスター × 各音量）\nSE の種類ごと: TORPID " +
                     std::to_wstring(effectiveSeKindPercent(st.work.masterVolume, st.work.seVolume, st.work.seKindVolume[0])) +
                     L" %  レーザー " +
                     std::to_wstring(effectiveSeKindPercent(st.work.masterVolume, st.work.seVolume, st.work.seKindVolume[1])) +
                     L" %  分隊の撃破 " +
                     std::to_wstring(effectiveSeKindPercent(st.work.masterVolume, st.work.seVolume, st.work.seKindVolume[2])) +
                     L" %  艦隊の撃破 " +
                     std::to_wstring(effectiveSeKindPercent(st.work.masterVolume, st.work.seVolume, st.work.seKindVolume[3])) + L" %";
    SetWindowTextW(st.effectiveLabel, t.c_str());
}

void changeSelectedKey(HWND dlg, DlgState& st) {
    int sel = static_cast<int>(SendMessageW(st.list, LB_GETCURSEL, 0, 0));
    if (sel >= kActionCount && sel < kActionCount + kFixedKeyCount) {
        MessageBoxW(dlg, L"「（固定）」のキーは変更できません。", L"キー配置", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (sel < 0 || sel >= kActionCount) {
        MessageBoxW(dlg, L"変更する操作を一覧から選んでください。", L"キー配置", MB_OK | MB_ICONINFORMATION);
        return;
    }
    Action a = static_cast<Action>(sel);
    int vk = captureKey(dlg, st.font, widen(actionLabel(a)));
    if (vk > 0) rebindKey(st.work, a, vk);
    refreshKeyList(st);
    SendMessageW(st.list, LB_SETCURSEL, static_cast<WPARAM>(sel), 0);
}

void applySettings(HWND dlg, DlgState& st) {
    wchar_t buf[128] = {};
    GetWindowTextW(st.armyEdit, buf, 128);
    st.work.armyName = clampArmyName(narrow(buf));
    SetWindowTextW(st.armyEdit, widen(st.work.armyName).c_str());
    GetWindowTextW(st.nameEdit, buf, 128);
    st.work.fleetName = clampFleetName(narrow(buf));
    SetWindowTextW(st.nameEdit, widen(st.work.fleetName).c_str());
    st.work.chatFilter = SendMessageW(st.chatFilterCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    *st.target = st.work;
    if (!saveSettings(*st.target)) {
        MessageBoxW(dlg, L"設定ファイルを保存できませんでした。", L"設定", MB_OK | MB_ICONWARNING);
    }
}

void buildDialog(HWND dlg, DlgState& st) {
    const wchar_t* tabNames[kPageCount] = {L"キー配置", L"音量", L"その他", L"クレジット"};
    const RECT pr = buildTabs(dlg, st, tabNames, kPageCount);
    const int px = static_cast<int>(pr.left);
    const int py = static_cast<int>(pr.top);
    const int pw = static_cast<int>(pr.right - pr.left);
    const int ph = static_cast<int>(pr.bottom - pr.top);

    // ページ 0: キー配置
    mk(dlg, st, 0, L"STATIC", L"操作を選んで「変更」を押し、割り当てるキーを押してください。", SS_LEFT, px + 8,
       py + 8, pw - 16, 34, 0);
    st.list = mk(dlg, st, 0, L"LISTBOX", L"",
                 WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_USETABSTOPS | LBS_NOINTEGRALHEIGHT | WS_TABSTOP,
                 px + 8, py + 46, pw - 16, ph - 46 - 66 - 38, kIdList);
    int tabStop = 130;  // ダイアログ単位
    SendMessageW(st.list, LB_SETTABSTOPS, 1, reinterpret_cast<LPARAM>(&tabStop));
    st.mouseNote = mk(dlg, st, 0, L"STATIC", L"マウス（変更不可）: 左クリック=選択・移動・敵艦隊のロックオン／解除、右クリック=レーザー（Shift+右クリック=固定）、"
                      L"ホイール=拡大・縮小、Shift+ホイール=速度、Shift+左クリックの味方の分隊=複数操作に追加／解除\n"
                      L"一覧の「（固定）」は変えられないキーです。リプレイの再生中は、マウスの命令は使えません。",
                      SS_LEFT, px + 8, py + ph - 40 - 62, pw - 16, 62, 0);
    mk(dlg, st, 0, L"BUTTON", L"変更", BS_PUSHBUTTON | WS_TABSTOP, px + 8, py + ph - 36, 100, 26, kIdChange);
    mk(dlg, st, 0, L"BUTTON", L"初期設定に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 118, py + ph - 36, 140, 26,
       kIdReset);

    // ページ 1: 音量（マスター・BGM・SE の 3 本と、その下に SE の種類ごとの 4 本）
    const wchar_t* volNames[kVolumeRows] = {L"マスター", L"BGM", L"SE", L"TORPID", L"レーザー", L"分隊の撃破", L"艦隊の撃破"};
    mk(dlg, st, 1, L"STATIC", L"SE の種類ごと（SE の音量に掛かります）", SS_LEFT, px + 10, py + 12 + 3 * 34 + 6, pw - 20, 18, 0);
    for (int i = 0; i < kVolumeRows; ++i) {
        const bool kind = i >= 3;
        const int y = kind ? py + 12 + 3 * 34 + 28 + (i - 3) * 30 : py + 12 + i * 34;
        mk(dlg, st, 1, L"STATIC", volNames[i], SS_LEFT, px + (kind ? 24 : 10), y + 6, kind ? 90 : 80, 20, 0);
        const int labelW = kind ? 100 : 80;
        st.trackbar[i] = mk(dlg, st, 1, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, px + 15 + labelW, y,
                            pw - 15 - labelW - 80, kind ? 28 : 32, kIdVolume0 + i);
        SendMessageW(st.trackbar[i], TBM_SETRANGE, TRUE, MAKELONG(0, 10));
        SendMessageW(st.trackbar[i], TBM_SETTICFREQ, 1, 0);
        st.valueLabel[i] = mk(dlg, st, 1, L"STATIC", L"", SS_LEFT, px + pw - 70, y + 6, 60, 20, 0);
    }
    st.effectiveLabel = mk(dlg, st, 1, L"STATIC", L"", SS_LEFT, px + 10, py + 12 + 3 * 34 + 28 + kSoundKinds * 30 + 6, pw - 20, 40, 0);

    // ページ 2: その他
    mk(dlg, st, 2, L"STATIC", L"軍隊名", SS_LEFT, px + 10, py + 16, 70, 20, 0);
    st.armyEdit = mk(dlg, st, 2, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, px + 85, py + 12, 200, 24,
                     kIdArmy);
    mk(dlg, st, 2, L"STATIC", L"（10 文字まで・空欄可）", SS_LEFT, px + 295, py + 16, pw - 300, 20, 0);
    mk(dlg, st, 2, L"STATIC", L"艦隊名", SS_LEFT, px + 10, py + 46, 70, 20, 0);
    st.nameEdit = mk(dlg, st, 2, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, px + 85, py + 42, 200, 24,
                     kIdName);
    mk(dlg, st, 2, L"STATIC", L"（10 文字まで）", SS_LEFT, px + 295, py + 46, pw - 300, 20, 0);
    // 10 文字がすべてサロゲートペアでも入る長さ。文字数の丸めは OK のときに行う
    SendMessageW(st.armyEdit, EM_LIMITTEXT, 20, 0);
    SendMessageW(st.nameEdit, EM_LIMITTEXT, 20, 0);
    // 長いので、スクロールできる読み取り専用の欄にする
    st.chatFilterCheck = mk(dlg, st, 2, L"BUTTON", L"不適切な言葉を * で隠す（チャット）", BS_AUTOCHECKBOX | WS_TABSTOP, px + 10, py + 72, pw - 20, 22,
                            kIdChatFilter);
    const int aboutTop = py + 100;  // 攻撃間隔のスライダーは段階 134 で廃止（TORPID は発動回数制）
    mk(dlg, st, 2, L"STATIC", L"ゲームの説明", SS_LEFT, px + 10, aboutTop, 120, 18, 0);
    mk(dlg, st, 2, L"EDIT", kGameDescription, WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY, px + 10, aboutTop + 20,
       pw - 20, py + ph - 74 - (aboutTop + 20), 0);
    mk(dlg, st, 2, L"STATIC", (L"バージョンアップデート  現在の版数: " + widen(kVersionString)).c_str(), SS_LEFT,
       px + 10, py + ph - 66, pw - 20, 20, 0);
    mk(dlg, st, 2, L"BUTTON", L"更新を確認", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 38, 120, 28, kIdUpdate);

    // ページ 3: クレジット
    mk(dlg, st, 3, L"STATIC",
       L"The Day Of Sagittarius\n\n"
       L"原作『涼宮ハルヒの暴走』にちなんだ、非公式のファンメイド作品です。"
       L"原作の権利者・関係者とは一切関係ありません。\n\n"
       L"原作\n"
       L"谷川流『涼宮ハルヒの暴走』収録「射手座の日」\n"
       L"イラスト: いとうのいぢ\n"
       L"角川スニーカー文庫（KADOKAWA）\n\n"
       L"テレビアニメ『涼宮ハルヒの憂鬱』\n"
       L"制作: 京都アニメーション\n\n"
       L"制作: marusako\n\n"
       L"使用ツール\n"
       L"C++17、Win32 API、CMake、MSVC、GitHub Actions、Claude Code",
       SS_LEFT, px + 10, py + 20, pw - 20, ph - 30, 0);

    buildOkCancel(dlg, st);

    SetWindowTextW(st.armyEdit, widen(st.work.armyName).c_str());
    SetWindowTextW(st.nameEdit, widen(st.work.fleetName).c_str());
    SendMessageW(st.chatFilterCheck, BM_SETCHECK, st.work.chatFilter ? BST_CHECKED : BST_UNCHECKED, 0);
    refreshKeyList(st);
    refreshVolume(st);
    const int tab = std::max(0, std::min(kPageCount - 1, st.initialTab));
    TabCtrl_SetCurSel(st.tab, tab);
    showPage(st, tab);
}

INT_PTR CALLBACK settingsProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    DlgState* st = reinterpret_cast<DlgState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            buildDialog(dlg, *reinterpret_cast<DlgState*>(lp));
            return TRUE;
        case WM_CTLCOLORSTATIC:
            if (st && reinterpret_cast<HWND>(lp) == st->mouseNote) {
                HDC cdc = reinterpret_cast<HDC>(wp);
                SetTextColor(cdc, RGB(110, 110, 110));
                SetBkMode(cdc, TRANSPARENT);
                return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_BTNFACE));
            }
            return FALSE;
        case WM_NOTIFY:
            if (st) onTabNotify(*st, lp);
            return TRUE;
        case WM_HSCROLL: {
            if (!st) return FALSE;
            HWND src = reinterpret_cast<HWND>(lp);
            for (int i = 0; i < kVolumeRows; ++i) {
                if (src == st->trackbar[i]) {
                    int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
                    const int v = std::max(0, std::min(10, pos));
                    volumeRef(st->work, i) = v;
                    refreshVolume(*st);
                    // 種類ごとのスライダーは、動かし終わったとき（マウスを離す・キーを離す）に、その音を 1 回鳴らす
                    if (i >= 3 && LOWORD(wp) == TB_ENDTRACK) previewKind(st->work, i - 3);
                }
            }
            return TRUE;
        }
        case WM_COMMAND: {
            if (!st) return FALSE;
            int id = static_cast<int>(LOWORD(wp));
            int code = static_cast<int>(HIWORD(wp));
            if (id == IDOK) {
                applySettings(dlg, *st);
                EndDialog(dlg, IDOK);
            } else if (id == IDCANCEL) {
                EndDialog(dlg, IDCANCEL);
            } else if (id == kIdUpdate) {
                HWND mainWnd = GetWindow(dlg, GW_OWNER);
                if (manualUpdateCheck(dlg, mainWnd ? mainWnd : dlg)) EndDialog(dlg, IDCANCEL);  // 再起動する
            } else if (id == kIdChange) {
                changeSelectedKey(dlg, *st);
            } else if (id == kIdList && code == LBN_DBLCLK) {
                changeSelectedKey(dlg, *st);
            } else if (id == kIdReset) {
                // キー配置だけを初期値に戻す（音量・軍隊名・艦隊名は残す）。
                Settings d = defaultSettings();
                for (int i = 0; i < kActionCount; ++i) st->work.keys[i] = d.keys[i];
                refreshKeyList(*st);
            } else {
                return FALSE;
            }
            return TRUE;
        }
        default:
            return FALSE;
    }
}

}  // namespace

bool showSettingsDialog(HWND owner, Settings& settings, int initialTab) {
    DlgState st;
    st.initialTab = initialTab;
    st.target = &settings;
    st.work = settings;
    return runTabbedDialog(owner, L"設定", settingsProc, reinterpret_cast<LPARAM>(&st)) == IDOK;
}

}  // namespace win
}  // namespace tdos
