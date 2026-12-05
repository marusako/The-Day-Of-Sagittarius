// 「開発」ウィンドウ（フィルター・武装・効果音の調整）。開発版のビルドだけ。
#ifdef TDOS_DEV_FEATURES

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>

#include "filter.h"
#include "se.h"
#include "tabbed_dialog.h"

namespace tdos {
namespace win {

namespace {

constexpr int kIdInterval = 432;
constexpr int kIdFilterCheck0 = 440;  // 440 = タイトル、441 = 戦闘の ON/OFF
constexpr int kIdFilterReset0 = 442;  // 442 = タイトル、443 = 戦闘の初期値ボタン
constexpr int kIdTuneTrack0 = 470;    // 470..480 が 武装の調整 11 項目
constexpr int kIdTuneReset = 490;
constexpr int kIdTuneExport = 491;
constexpr int kIdFilterTrack0 = 500;  // 画面ごとに 16 個ずつ（500.. = タイトル、516.. = 戦闘）。0 番目が「全体」、1.. が各項目
constexpr int kFilterScreens = 2;     // 0 = タイトル、1 = 戦闘
constexpr int kFilterRows = 9;        // 全体 + 8 項目（戦闘はハイライトが無いので 8 行）
constexpr int kTuneItems = 11;
constexpr int kPageCount = 4;  // フィルター(タイトル)・フィルター(戦闘)・武装・音
constexpr int kSoundPage = 3;
constexpr int kIdSoundKind = 420;
constexpr int kIdSoundWave = 421;
constexpr int kIdSoundPlay = 422;
constexpr int kIdSoundReset = 423;
constexpr int kIdSoundExport = 424;
constexpr int kSoundSliders = 8;
struct SoundRow {
    const wchar_t* label;
    int SoundTune::*field;
    int lo;
    int hi;
    int page;  // 溝をクリックしたときの増減
};
const SoundRow kSoundRows[kSoundSliders] = {{L"波長（%・長いと低い）", &SoundTune::wavelength, 50, 200, 10},
                                            {L"振幅（%・音の大きさ）", &SoundTune::volume, 0, 200, 10},
                                            {L"範囲の始まり（%）", &SoundTune::start, 0, 99, 5},
                                            {L"範囲の終わり（%）", &SoundTune::end, 1, 100, 5},
                                            {L"低い成分を削る（Hz）", &SoundTune::lowCut, 0, 2000, 100},
                                            {L"高い成分を削る（Hz）", &SoundTune::highCut, 200, 20000, 1000},
                                            {L"揺れの速さ（回/秒）", &SoundTune::wobbleRate, 0, 30, 2},
                                            {L"揺れの深さ（%）", &SoundTune::wobbleDepth, 0, 100, 10}};
const SoundId kSoundIds[kSoundKinds] = {SoundId::MissileFired, SoundId::CannonFired, SoundId::Hit, SoundId::Destroyed,
                                         SoundId::FleetDestroyed};
constexpr int kTunePage = 2;

struct DevState : TabbedDialog {
    Settings* target = nullptr;
    Settings work;  // このダイアログが書き戻すのはフィルター・武装の調整値・ミサイル間隔だけ
    FilterSet savedFilter[kFilterScreens];  // 開いたときのフィルター設定。キャンセルで戻す
    WeaponTuning savedTune;        // 開いたときの調整値。キャンセルで live に渡して戻す
    int savedMissileInterval = 0;  // 同じく開いたときのミサイル間隔（10 分の 1 秒）
    std::function<void(const WeaponTuning&, int)> live;  // 武装・間隔の調整のたびに呼ぶ（なければ空）
    HWND filterCheck[kFilterScreens] = {};
    HWND filterTrack[kFilterScreens][kFilterRows] = {};  // 0 番目が「全体」
    HWND filterValue[kFilterScreens][kFilterRows] = {};
    HWND tuneTrack[kTuneItems] = {};
    HWND tuneValue[kTuneItems] = {};
    HWND intervalTrack = nullptr;
    HWND intervalLabel = nullptr;
    HWND soundKind = nullptr;
    HWND soundWave = nullptr;
    HWND soundTrack[kSoundSliders] = {};
    HWND soundValue[kSoundSliders] = {};
    int kind = 0;  // 調整中の音（0..3）
};

// i = 0 が「全体」、1..8 が 8 項目（ぼかし … ハイライト）。
int& filterRef(FilterSet& f, int i) {
    switch (i) {
        case 0: return f.master;
        case 1: return f.blur;
        case 2: return f.shift;
        case 3: return f.block;
        case 4: return f.grain;
        case 5: return f.dirt;
        case 6: return f.scan;
        case 7: return f.vignette;
        default: return f.highlight;
    }
}

FilterSet& filterOf(Settings& s, int scr) { return scr == 0 ? s.titleFilter : s.battleFilter; }
int filterRowCount(int scr) { return scr == 0 ? kFilterRows : kFilterRows - 1; }  // 戦闘はハイライトなし

// 武装の調整項目。範囲は core/settings.cpp の kTuneItems と同じにする（lo・hi は WeaponTuning の内部値の単位）。
// 単位: Plain = 内部値そのまま、Cells = 半径 int を「直径のマス数」（0.5 刻み）で扱う、Times = 整数倍（位置 = 値）。
enum class TuneUnit { Plain, Cells, Times };
struct TuneRow {
    const wchar_t* label;
    int WeaponTuning::*field;
    int lo;
    int hi;
    int page;  // スライダーのページ送りの幅（スライダー位置の単位）
    TuneUnit unit = TuneUnit::Plain;
};
const TuneRow kTuneRows[kTuneItems] = {
    {L"レーザー火力の倍率（×）", &WeaponTuning::laserMultiplier, 1, 100, 10, TuneUnit::Times},
    {L"レーザー射程（直径・マス）", &WeaponTuning::laserRange, 300, 2500, 4, TuneUnit::Cells},
    {L"ミサイル射程（直径・マス）", &WeaponTuning::missileRange, 300, 2500, 4, TuneUnit::Cells},
    {L"ミサイル速度", &WeaponTuning::missileSpeed, 50, 1000, 50},
    {L"ミサイル総弾数", &WeaponTuning::missilesPerFullFleet, 0, 100, 10},
    {L"艦隊円（直径・マス）", &WeaponTuning::fleetCircleRadius, 50, 400, 2, TuneUnit::Cells},
    {L"艦隊視界円 最小（直径・マス）", &WeaponTuning::fleetSearchMin, 100, 1000, 2, TuneUnit::Cells},
    {L"艦隊視界円 最大（直径・マス）", &WeaponTuning::fleetSearchMax, 100, 1000, 2, TuneUnit::Cells},
    {L"分隊視界円（直径・マス）", &WeaponTuning::squadSearchRadius, 100, 1000, 2, TuneUnit::Cells},
    {L"分隊の速力", &WeaponTuning::squadSpeed, 1, kMaxSquadSpeed, 1},
    {L"最大ロック分隊数", &WeaponTuning::lockSquadMax, 0, 5, 1},
};

// 内部値とスライダー位置の変換（Cells は 0.5 マス刻み = 位置はマス × 2）。
int tunePosFromValue(const TuneRow& r, int v) {
    return r.unit == TuneUnit::Cells ? static_cast<int>(std::lround(cellsFromRadius(v) * 2.0)) : v;
}
int tuneValueFromPos(const TuneRow& r, int pos) {
    const int v = r.unit == TuneUnit::Cells ? radiusFromCells(pos / 2.0) : pos;
    return std::max(r.lo, std::min(r.hi, v));
}

std::wstring tuneText(const TuneRow& r, int v) {
    wchar_t buf[32];
    switch (r.unit) {
        case TuneUnit::Cells: swprintf(buf, 32, L"%.1f マス", cellsFromRadius(v)); return buf;
        case TuneUnit::Times: return L"×" + std::to_wstring(v);
        default: return std::to_wstring(v);
    }
}

void refreshTune(DevState& st) {
    for (int i = 0; i < kTuneItems; ++i) {
        const int v = st.work.tune.*kTuneRows[i].field;
        const int pos = tunePosFromValue(kTuneRows[i], v);
        if (static_cast<int>(SendMessageW(st.tuneTrack[i], TBM_GETPOS, 0, 0)) != pos)
            SendMessageW(st.tuneTrack[i], TBM_SETPOS, TRUE, pos);
        SetWindowTextW(st.tuneValue[i], tuneText(kTuneRows[i], v).c_str());
    }
    refreshIntervalSlider(st.intervalTrack, st.intervalLabel, st.work.missileInterval);
}

void pushTune(DevState& st) {
    if (st.live) st.live(st.work.tune, st.work.missileInterval);
}

void refreshFilter(DevState& st, int scr) {
    FilterSet& f = filterOf(st.work, scr);
    SendMessageW(st.filterCheck[scr], BM_SETCHECK, f.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    for (int i = 0; i < filterRowCount(scr); ++i) {
        const int v = filterRef(f, i);
        if (static_cast<int>(SendMessageW(st.filterTrack[scr][i], TBM_GETPOS, 0, 0)) != v)
            SendMessageW(st.filterTrack[scr][i], TBM_SETPOS, TRUE, v);
        SetWindowTextW(st.filterValue[scr][i], std::to_wstring(v).c_str());
    }
}

// 本体の画面（タイトル・戦闘）を描き直させる。
void redrawOwner(HWND dlg) {
    HWND owner = GetWindow(dlg, GW_OWNER);
    if (owner) RedrawWindow(owner, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

// 変更を画面にすぐ反映する（保存は OK のとき）。
void pushFilter(HWND dlg, DevState& st) {
    st.target->titleFilter = st.work.titleFilter;
    st.target->battleFilter = st.work.battleFilter;
    redrawOwner(dlg);
}

// text をクリップボードへ Unicode でコピーする（改行は CRLF にする）。
bool copyToClipboard(HWND owner, const std::string& text) {
    std::wstring w;
    for (wchar_t c : widen(text)) {
        if (c == L'\n') w += L'\r';
        w += c;
    }
    const size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem) return false;
    void* p = GlobalLock(mem);
    if (!p) {
        GlobalFree(mem);
        return false;
    }
    std::memcpy(p, w.c_str(), bytes);
    GlobalUnlock(mem);
    bool ok = false;
    if (OpenClipboard(owner)) {
        ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        CloseClipboard();
    }
    if (!ok) GlobalFree(mem);  // 成功したときはシステムが持ち主になる
    return ok;
}

// 現在の調整値を、既定値にするための行としてコピーする（設定は変えない）。
void exportTune(HWND dlg, const DevState& st) {
    if (copyToClipboard(dlg, formatTuneLines(st.work.tune, st.work.missileInterval)))
        MessageBoxW(dlg, L"コピーしました", L"開発", MB_OK | MB_ICONINFORMATION);
    else
        MessageBoxW(dlg, L"クリップボードへコピーできませんでした。", L"開発", MB_OK | MB_ICONWARNING);
}

// 選んでいる音のスライダーを表示に合わせる。
void refreshSound(DevState& st) {
    const SoundTune& t = st.work.sound[st.kind];
    for (int i = 0; i < kSoundSliders; ++i) {
        const SoundRow& row = kSoundRows[i];
        const int v = t.*row.field;
        SendMessageW(st.soundTrack[i], TBM_SETPOS, TRUE, v);
        const bool off = (row.field == &SoundTune::lowCut && v == 0) || (row.field == &SoundTune::highCut && v == row.hi);
        SetWindowTextW(st.soundValue[i], off ? L"なし" : std::to_wstring(v).c_str());
    }
    InvalidateRect(st.soundWave, nullptr, FALSE);
}

// 調整後の波形（緑）を、元の音（灰）に重ねて描く。横軸は両者の長いほうに合わせる。
void drawSoundWave(const DevState& st, const DRAWITEMSTRUCT& item) {
    const WavData& before = soundSample(kSoundIds[st.kind]);
    const WavData after = shapeSample(before, st.work.sound[st.kind]);
    const RECT& rc = item.rcItem;
    FillRect(item.hDC, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    const int width = static_cast<int>(rc.right - rc.left);
    const int mid = static_cast<int>(rc.top + rc.bottom) / 2;
    const int half = static_cast<int>(rc.bottom - rc.top) / 2 - 2;
    auto framesOf = [](const WavData& w) { return w.samples.size() / static_cast<size_t>(std::max(1, w.channels)); };
    const size_t total = std::max(framesOf(before), framesOf(after));
    HGDIOBJ oldPen = SelectObject(item.hDC, GetStockObject(DC_PEN));
    auto plot = [&](const WavData& w, COLORREF color) {
        SetDCPenColor(item.hDC, color);
        const std::vector<WavePeak> peaks = waveformPeaks(w, width, total);
        for (int x = 0; x < width; ++x) {
            const WavePeak& p = peaks[static_cast<size_t>(x)];
            MoveToEx(item.hDC, rc.left + x, mid - static_cast<int>(p.hi * half), nullptr);
            LineTo(item.hDC, rc.left + x, mid - static_cast<int>(p.lo * half) + 1);
        }
    };
    plot(before, RGB(90, 90, 90));
    plot(after, RGB(80, 220, 120));
    SelectObject(item.hDC, oldPen);
    const int rate = std::max(1, before.sampleRate);
    wchar_t text[64];
    swprintf(text, 64, L"元 %.2f 秒（灰） → 調整後 %.2f 秒（緑）", static_cast<double>(framesOf(before)) / rate,
             static_cast<double>(framesOf(after)) / rate);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, RGB(255, 255, 255));
    HGDIOBJ oldFont = SelectObject(item.hDC, st.font);
    TextOutW(item.hDC, rc.left + 4, rc.top + 2, text, lstrlenW(text));
    SelectObject(item.hDC, oldFont);
}

void playPreview(const DevState& st) {
    previewSound(kSoundIds[st.kind], effectiveVolumePercent(st.work.masterVolume, st.work.seVolume), st.work.sound[st.kind]);
}

void applyDev(HWND dlg, DevState& st) {
    for (int k = 0; k < kSoundKinds; ++k) st.target->sound[k] = st.work.sound[k];
    st.target->titleFilter = st.work.titleFilter;
    st.target->battleFilter = st.work.battleFilter;
    st.target->tune = st.work.tune;
    st.target->missileInterval = st.work.missileInterval;
    if (!saveSettings(*st.target)) {
        MessageBoxW(dlg, L"設定ファイルを保存できませんでした。", L"開発", MB_OK | MB_ICONWARNING);
    }
}

// すぐ反映していたフィルター・調整値・間隔を、開いたときの値へ戻す。
void revertDev(HWND dlg, DevState& st) {
    if (!filterEqual(st.target->titleFilter, st.savedFilter[0]) ||
        !filterEqual(st.target->battleFilter, st.savedFilter[1])) {
        st.target->titleFilter = st.savedFilter[0];
        st.target->battleFilter = st.savedFilter[1];
        redrawOwner(dlg);
    }
    if (st.live) st.live(st.savedTune, st.savedMissileInterval);
}

void buildDialog(HWND dlg, DevState& st) {
    const wchar_t* tabNames[kPageCount] = {L"フィルター(タイトル)", L"フィルター(戦闘)", L"武装", L"音"};
    const RECT pr = buildTabs(dlg, st, tabNames, kPageCount);
    const int px = static_cast<int>(pr.left);
    const int py = static_cast<int>(pr.top);
    const int pw = static_cast<int>(pr.right - pr.left);
    const int ph = static_cast<int>(pr.bottom - pr.top);

    // ページ 0・1: 時代フィルターの調整（0 = タイトル、1 = 戦闘）
    const wchar_t* filterChecks[kFilterScreens] = {L"タイトル画面にかける", L"戦闘画面にかける"};
    const wchar_t* filterNames[kFilterRows] = {L"全体",           L"ぼかし",
                                               L"色ずれ",         L"ブロック劣化",
                                               L"ざらつき・色の段差", L"汚れ（シミ・ほこり）",
                                               L"走査線",         L"四隅の暗がり",
                                               L"ハイライト"};
    for (int scr = 0; scr < kFilterScreens; ++scr) {
        st.filterCheck[scr] = mk(dlg, st, scr, L"BUTTON", filterChecks[scr], BS_AUTOCHECKBOX | WS_TABSTOP, px + 10,
                                 py + 8, 200, 22, kIdFilterCheck0 + scr);
        for (int i = 0; i < filterRowCount(scr); ++i) {
            const int y = py + 38 + i * 26 + (i > 0 ? 6 : 0);  // 「全体」だけ少し離す
            mk(dlg, st, scr, L"STATIC", filterNames[i], SS_LEFT, px + 10, y + 4, 190, 20, 0);
            st.filterTrack[scr][i] = mk(dlg, st, scr, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP,
                                        px + 205, y, pw - 205 - 50, 24, kIdFilterTrack0 + scr * 16 + i);
            SendMessageW(st.filterTrack[scr][i], TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st.filterTrack[scr][i], TBM_SETPAGESIZE, 0, 10);
            st.filterValue[scr][i] = mk(dlg, st, scr, L"STATIC", L"", SS_LEFT, px + pw - 42, y + 4, 36, 20, 0);
        }
        mk(dlg, st, scr, L"BUTTON", L"初期値に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 34, 120, 26,
           kIdFilterReset0 + scr);
    }

    // ページ 2: 武装（OK で次の戦闘・対戦中の戦闘にも反映。開発モードの対戦中は動かすとすぐ反映）
    for (int i = 0; i < kTuneItems; ++i) {
        const int y = py + 4 + i * 22;
        mk(dlg, st, kTunePage, L"STATIC", kTuneRows[i].label, SS_LEFT, px + 10, y + 3, 225, 18, 0);
        st.tuneTrack[i] = mk(dlg, st, kTunePage, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, px + 240,
                             y, pw - 240 - 66, 20, kIdTuneTrack0 + i);
        SendMessageW(st.tuneTrack[i], TBM_SETRANGE, TRUE,
                     MAKELONG(tunePosFromValue(kTuneRows[i], kTuneRows[i].lo),
                              tunePosFromValue(kTuneRows[i], kTuneRows[i].hi)));
        SendMessageW(st.tuneTrack[i], TBM_SETPAGESIZE, 0, kTuneRows[i].page);
        st.tuneValue[i] = mk(dlg, st, kTunePage, L"STATIC", L"", SS_LEFT, px + pw - 60, y + 3, 56, 18, 0);
    }
    {  // 最後の行: ミサイルの攻撃間隔（Settings::missileInterval は tune の外なので専用の行）
        const int y = py + 4 + kTuneItems * 22;
        mk(dlg, st, kTunePage, L"STATIC", L"ミサイルの攻撃間隔", SS_LEFT, px + 10, y + 3, 225, 18, 0);
        st.intervalTrack = mk(dlg, st, kTunePage, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, px + 240,
                              y, pw - 240 - 66, 20, kIdInterval);
        SendMessageW(st.intervalTrack, TBM_SETRANGE, TRUE, MAKELONG(0, 20));
        SendMessageW(st.intervalTrack, TBM_SETPAGESIZE, 0, 2);
        st.intervalLabel = mk(dlg, st, kTunePage, L"STATIC", L"", SS_LEFT, px + pw - 60, y + 3, 56, 18, 0);
    }
    mk(dlg, st, kTunePage, L"STATIC", L"開発モードの対戦中は動かすとすぐ反映（OK で保存・反映）", SS_LEFT, px + 10,
       py + ph - 60, pw - 20, 20, 0);
    mk(dlg, st, kTunePage, L"BUTTON", L"初期値に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 34, 120, 26,
       kIdTuneReset);
    mk(dlg, st, kTunePage, L"BUTTON", L"既定値として書き出す", BS_PUSHBUTTON | WS_TABSTOP, px + 140, py + ph - 34, 180,
       26, kIdTuneExport);

    // ページ 3: 効果音（波形を見ながら調整して試聴する。OK で保存・反映）
    mk(dlg, st, kSoundPage, L"STATIC", L"音の種類", SS_LEFT, px + 10, py + 12, 120, 20, 0);
    st.soundKind = mk(dlg, st, kSoundPage, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, px + 140, py + 8, 180, 160,
                      kIdSoundKind);
    for (const wchar_t* name : {L"ミサイル発射", L"レーザー", L"艦隊への命中", L"分隊の撃破", L"艦隊の撃破"})
        SendMessageW(st.soundKind, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    SendMessageW(st.soundKind, CB_SETCURSEL, 0, 0);
    // 波形グラフは、スライダーと下のボタンを置いた残りの高さを使う
    const int waveHeight = std::max(60, ph - 34 - kSoundSliders * 23 - 52);
    st.soundWave = mk(dlg, st, kSoundPage, L"STATIC", L"", SS_OWNERDRAW, px + 10, py + 36, pw - 20, waveHeight,
                      kIdSoundWave);
    for (int i = 0; i < kSoundSliders; ++i) {
        const int y = py + 42 + waveHeight + i * 23;
        mk(dlg, st, kSoundPage, L"STATIC", kSoundRows[i].label, SS_LEFT, px + 10, y + 3, 150, 18, 0);
        st.soundTrack[i] = mk(dlg, st, kSoundPage, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, px + 162, y,
                              pw - 162 - 50, 22, 0);
        SendMessageW(st.soundTrack[i], TBM_SETRANGE, TRUE, MAKELONG(kSoundRows[i].lo, kSoundRows[i].hi));
        SendMessageW(st.soundTrack[i], TBM_SETPAGESIZE, 0, kSoundRows[i].page);
        st.soundValue[i] = mk(dlg, st, kSoundPage, L"STATIC", L"", SS_LEFT, px + pw - 44, y + 3, 40, 18, 0);
    }
    mk(dlg, st, kSoundPage, L"BUTTON", L"試聴", BS_PUSHBUTTON | WS_TABSTOP, px + 10, py + ph - 34, 90, 26, kIdSoundPlay);
    mk(dlg, st, kSoundPage, L"BUTTON", L"初期値に戻す", BS_PUSHBUTTON | WS_TABSTOP, px + 108, py + ph - 34, 120, 26,
       kIdSoundReset);
    mk(dlg, st, kSoundPage, L"BUTTON", L"既定値として書き出す", BS_PUSHBUTTON | WS_TABSTOP, px + 236, py + ph - 34, 180,
       26, kIdSoundExport);

    buildOkCancel(dlg, st);
    refreshSound(st);

    refreshFilter(st, 0);
    refreshFilter(st, 1);
    refreshTune(st);
    TabCtrl_SetCurSel(st.tab, 0);
    showPage(st, 0);
}

INT_PTR CALLBACK devProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    DevState* st = reinterpret_cast<DevState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dlg, DWLP_USER, lp);
            buildDialog(dlg, *reinterpret_cast<DevState*>(lp));
            return TRUE;
        case WM_NOTIFY:
            if (st) onTabNotify(*st, lp);
            return TRUE;
        case WM_HSCROLL: {
            if (!st) return FALSE;
            HWND src = reinterpret_cast<HWND>(lp);
            const int pos = static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0));
            for (int i = 0; i < kSoundSliders; ++i) {
                if (src == st->soundTrack[i]) {
                    SoundTune& t = st->work.sound[st->kind];
                    t.*kSoundRows[i].field = pos;
                    t = clampSoundTune(t);  // 範囲の始まりと終わりが入れ替わらないようにする
                    refreshSound(*st);
                }
            }
            if (src == st->intervalTrack) {
                st->work.missileInterval = intervalFromPos(pos);
                refreshTune(*st);
                pushTune(*st);
            }
            for (int i = 0; i < kTuneItems; ++i) {
                if (src == st->tuneTrack[i]) {
                    st->work.tune.*kTuneRows[i].field = tuneValueFromPos(kTuneRows[i], pos);
                    refreshTune(*st);
                    pushTune(*st);
                }
            }
            for (int scr = 0; scr < kFilterScreens; ++scr) {
                for (int i = 0; i < filterRowCount(scr); ++i) {
                    if (src == st->filterTrack[scr][i]) {
                        filterRef(filterOf(st->work, scr), i) = std::max(0, std::min(100, pos));
                        refreshFilter(*st, scr);
                        pushFilter(dlg, *st);
                    }
                }
            }
            return TRUE;
        }
        case WM_DRAWITEM: {
            if (!st || wp != static_cast<WPARAM>(kIdSoundWave)) return FALSE;
            drawSoundWave(*st, *reinterpret_cast<const DRAWITEMSTRUCT*>(lp));
            return TRUE;
        }
        case WM_COMMAND: {
            if (!st) return FALSE;
            const int id = static_cast<int>(LOWORD(wp));
            if (id == IDOK) {
                applyDev(dlg, *st);
                EndDialog(dlg, IDOK);
            } else if (id == IDCANCEL) {
                revertDev(dlg, *st);
                EndDialog(dlg, IDCANCEL);
            } else if (id >= kIdFilterCheck0 && id < kIdFilterCheck0 + kFilterScreens) {
                const bool on = SendMessageW(reinterpret_cast<HWND>(lp), BM_GETCHECK, 0, 0) == BST_CHECKED;
                filterOf(st->work, id - kIdFilterCheck0).enabled = on;
                pushFilter(dlg, *st);
            } else if (id >= kIdFilterReset0 && id < kIdFilterReset0 + kFilterScreens) {
                const int scr = id - kIdFilterReset0;
                filterOf(st->work, scr) = scr == 0 ? defaultTitleFilter() : defaultBattleFilter();
                refreshFilter(*st, scr);
                pushFilter(dlg, *st);
            } else if (id == kIdTuneReset) {
                st->work.tune = gameDefaultTuning();
                st->work.missileInterval = defaultSettings().missileInterval;
                refreshTune(*st);
                pushTune(*st);
            } else if (id == kIdSoundKind && HIWORD(wp) == CBN_SELCHANGE) {
                st->kind = std::max(0, static_cast<int>(SendMessageW(st->soundKind, CB_GETCURSEL, 0, 0)));
                refreshSound(*st);
            } else if (id == kIdSoundPlay) {
                playPreview(*st);
            } else if (id == kIdSoundReset) {
                st->work.sound[st->kind] = defaultSoundTune(kSoundIds[st->kind]);
                refreshSound(*st);
            } else if (id == kIdSoundExport) {
                if (copyToClipboard(dlg, formatSoundLines(st->work.sound)))
                    MessageBoxW(dlg, L"コピーしました", L"開発", MB_OK | MB_ICONINFORMATION);
                else
                    MessageBoxW(dlg, L"クリップボードへコピーできませんでした。", L"開発", MB_OK | MB_ICONWARNING);
            } else if (id == kIdTuneExport) {
                exportTune(dlg, *st);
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

bool showDevDialog(HWND owner, Settings& settings,
                   std::function<void(const WeaponTuning&, int missileIntervalTenths)> live) {
    DevState st;
    st.target = &settings;
    st.work = settings;
    st.live = std::move(live);
    st.savedFilter[0] = settings.titleFilter;
    st.savedFilter[1] = settings.battleFilter;
    st.savedTune = settings.tune;
    st.savedMissileInterval = settings.missileInterval;
    return runTabbedDialog(owner, L"開発", devProc, reinterpret_cast<LPARAM>(&st)) == IDOK;
}

}  // namespace win
}  // namespace tdos

#endif  // TDOS_DEV_FEATURES
