#include "layout.h"

#include <algorithm>

namespace tdos {
namespace win {

namespace {

RECT makeRect(int l, int t, int r, int b) {
    RECT rc;
    rc.left = l;
    rc.top = t;
    rc.right = r;
    rc.bottom = b;
    return rc;
}

// COMMAND の縦の寸法。
constexpr int kCommandTitleH = 28;   // 枠の上端から最初の見出しまで（題字の帯と触れないように空ける）
constexpr int kButtonH = 22;
constexpr int kRowGap = 3;           // ボタンの下の空き
constexpr int kGroupGap = 1;         // 見出しの下と、組の間の空き
constexpr int kSubLabelH = 18;       // 小見出し「WAY」の高さ
constexpr int kSpeedLabelH = 19;     // 小見出し「SPEED」の行
constexpr int kSpeedH = 24;
constexpr int kSpeedGap = 3;         // SPEED のキーの間
constexpr int kWaySpacing = 4;       // SPEED と WAY の間の最小の空き
constexpr int kWayPadW = 88;         // 十字パッドの外形
constexpr int kWayPadH = 44;
constexpr int kWayBottomMargin = 8;  // 十字パッドと枠の下端の間
// 見出し 3 つ・ボタン 4 つ・SPEED・WAY が重ならずに収まる高さ。
constexpr int kCommandMinH = kCommandTitleH + 3 * (kHeaderHeight + kGroupGap) + 4 * (kButtonH + kRowGap) + 2 * kGroupGap +
                             kSpeedLabelH + kSpeedH + kWaySpacing + kSubLabelH + kWayPadH + kWayBottomMargin;

}  // namespace

Layout computeLayout(int vpW, int vpH, int commandInnerW) {
    Layout lay;
    // 右列は 画面幅の 34%（小さすぎる場合の下限、マップが残る上限あり）。
    int panelW = std::min(std::max(vpW * 34 / 100, 180), std::max(0, vpW - 100));
    int mapRight = vpW - panelW;
    int px = mapRight;
    // MAP は枠つき。見出し帯の下・左右下の線の内側が描画領域。
    lay.mapFrame = makeRect(0, 0, mapRight, vpH);
    lay.map = makeRect(5, 24, std::max(6, mapRight - 5), std::max(25, vpH - 5));

    const int statusH = 156;  // 段階 108: STATUS の文字を 1.5 倍にして 4 行にした
    const int condMinH = 60;
    const int commandPad = 6;       // COMMAND の枠の左右と中身の間
    const int minimapMargin = 8;    // LOCATION の枠の左右とミニマップの間
    const int locationExtraH = 30;  // LOCATION の高さのうち、見出しと余白
    // COMMAND の幅は中身で決め、残りの LOCATION の幅にミニマップ（幅 : 高さ = 1 : 2）を合わせる。
    // CONDITION が潰れるほど高くなるときは、ミニマップを小さくする（その分 COMMAND が広がる）。
    const int commandW = std::max(commandInnerW, kWayPadW) + 2 * commandPad;  // 中身は十字パッドより狭くしない
    const int maxAreaH = vpH - statusH - condMinH;
    int mmW = std::min(panelW - commandW - 2 * minimapMargin, (maxAreaH - locationExtraH) / 2);
    mmW = std::max(5, mmW);
    const int areaH = std::max(kCommandMinH, mmW * 2 + locationExtraH);  // COMMAND と LOCATION の高さ
    const int condH = std::max(condMinH, vpH - statusH - areaH);
    int y = 0;
    lay.status = makeRect(px, y, vpW, y + statusH);
    y += statusH;
    lay.condition = makeRect(px, y, vpW, y + condH);
    y += condH;
    // 残りの高さを左右に分ける。左が COMMAND、右が LOCATION。
    const int bottom = std::max(y + 40, vpH);
    const int midX = vpW - (mmW + 2 * minimapMargin);
    lay.command = makeRect(px, y, midX, bottom);
    lay.location = makeRect(midX, y, vpW, bottom);

    // COMMAND: 見出し・ボタン・SPEED は上から並べ、WAY は下端に付ける。見出しは幅いっぱい、ボタンは狭く中央寄せ。
    const int cl = lay.command.left + commandPad;
    const int cr = lay.command.right - commandPad;
    const int bl = cl + kButtonInset;
    const int br = cr - kButtonInset;
    int cy = lay.command.top + kCommandTitleH;
    auto header = [&](RECT& r) {
        r = makeRect(cl, cy, cr, cy + kHeaderHeight);
        cy += kHeaderHeight + kGroupGap;
    };
    auto button = [&](RECT& r) {
        r = makeRect(bl, cy, br, cy + kButtonH);
        cy += kButtonH + kRowGap;
    };
    header(lay.attackHeader);
    button(lay.laserButton);
    button(lay.torpidButton);
    cy += kGroupGap;
    header(lay.scoutHeader);
    button(lay.deployButton);
    button(lay.changeButton);
    cy += kGroupGap;
    header(lay.moveHeader);
    lay.speedLabelX = cl;
    lay.speedLabelY = cy;
    cy += kSpeedLabelH;
    // SPEED: 艦隊の速度 0〜4 の 5 つを間を空けて横に並べる。
    constexpr int kSpeedCount = 5;
    const int sw = std::max(8, (cr - cl - (kSpeedCount - 1) * kSpeedGap) / kSpeedCount);
    const int sl = cl + std::max(0, (cr - cl - kSpeedCount * sw - (kSpeedCount - 1) * kSpeedGap) / 2);
    for (int i = 0; i < kSpeedCount; ++i) {
        const int x = sl + i * (sw + kSpeedGap);
        lay.speedButton[i] = makeRect(x, cy, x + sw, cy + kSpeedH);
    }
    // WAY: 小見出しの下に平たい十字。矢印の先端は中心へ向ける。
    const int mid = (cl + cr) / 2;
    const int wayTop = lay.command.bottom - kWayBottomMargin - kWayPadH;
    const int wayMidY = wayTop + kWayPadH / 2;
    const int halfW = 19;    // 上下のキーの幅の半分
    const int vertH = 19;    // 上下のキーの高さ
    const int sideW = 33;    // 左右のキーの幅
    const int sideHalfH = 9;   // 左右のキーの高さの半分
    const int sideTip = 11;  // 左右の先端の中心からの距離
    lay.wayLabel = makeRect(cl, wayTop - kSubLabelH, cr, wayTop);
    lay.wayButton[0] = makeRect(mid - halfW, wayTop, mid + halfW, wayTop + vertH);
    lay.wayButton[1] = makeRect(mid - halfW, wayTop + kWayPadH - vertH, mid + halfW, wayTop + kWayPadH);
    lay.wayButton[2] = makeRect(mid - sideTip - sideW, wayMidY - sideHalfH, mid - sideTip, wayMidY + sideHalfH);
    lay.wayButton[3] = makeRect(mid + sideTip, wayMidY - sideHalfH, mid + sideTip + sideW, wayMidY + sideHalfH);

    // LOCATION: 縦長のミニマップ。枠の大きさは上でミニマップに合わせてある。
    const int mx = lay.location.left + minimapMargin;
    const int my = lay.location.top + 24;
    lay.minimap = makeRect(mx, my, mx + mmW, my + mmW * 2);
    return lay;
}

RECT conditionRowRect(const Layout& lay, int i) {
    constexpr int kRows = 4;
    if (i < 0 || i >= kRows) return makeRect(0, 0, 0, 0);
    const int top = lay.condition.top + 26;
    const int rowH = (lay.condition.bottom - top - 4) / kRows;
    const int t = top + i * rowH;
    return makeRect(lay.condition.left + 8, t, lay.condition.right - 8, t + rowH);
}

}  // namespace win
}  // namespace tdos
