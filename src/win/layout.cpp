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

    const int statusH = 104;
    const int commandMinH = 300;    // COMMAND の部品が収まる高さ
    const int condMinH = 60;
    const int commandPad = 6;       // COMMAND の枠の左右と中身の間
    const int minimapMargin = 8;    // LOCATION の枠の左右とミニマップの間
    const int locationExtraH = 30;  // LOCATION の高さのうち、見出しと余白
    const int wayPadW = 74;         // 十字パッドの幅。中身はこれより狭くしない
    // COMMAND の幅は中身で決め、残りの LOCATION の幅にミニマップ（幅 : 高さ = 1 : 2）を合わせる。
    // CONDITION が潰れるほど高くなるときは、ミニマップを小さくする（その分 COMMAND が広がる）。
    const int commandW = std::max(commandInnerW, wayPadW) + 2 * commandPad;
    const int maxAreaH = vpH - statusH - condMinH;
    int mmW = std::min(panelW - commandW - 2 * minimapMargin, (maxAreaH - locationExtraH) / 2);
    mmW = std::max(5, mmW);
    const int areaH = std::max(commandMinH, mmW * 2 + locationExtraH);  // COMMAND と LOCATION の高さ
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

    // COMMAND: 見出し 18・ボタン 22・間隔 3 で上から並べる。見出しは幅いっぱい、ボタンは狭く中央寄せ。
    const int cl = lay.command.left + commandPad;
    const int cr = lay.command.right - commandPad;
    const int bl = cl + kButtonInset;
    const int br = cr - kButtonInset;
    int cy = lay.command.top + 22;
    lay.attackHeader = makeRect(cl, cy, cr, cy + 18);
    cy += 19;
    lay.laserButton = makeRect(bl, cy, br, cy + 22);
    cy += 25;
    lay.torpidButton = makeRect(bl, cy, br, cy + 22);
    cy += 25 + 1;
    lay.scoutHeader = makeRect(cl, cy, cr, cy + 18);
    cy += 19;
    lay.deployButton = makeRect(bl, cy, br, cy + 22);
    cy += 25;
    lay.changeButton = makeRect(bl, cy, br, cy + 22);
    cy += 25 + 1;
    lay.moveHeader = makeRect(cl, cy, cr, cy + 18);
    cy += 19;
    lay.speedLabelX = cl;
    lay.speedLabelY = cy;
    cy += 19;
    // SPEED: 5 つを隙間なく横に並べる。
    const int sw = std::max(8, (cr - cl) / 5);
    const int sl = cl + std::max(0, (cr - cl - 5 * sw) / 2);
    for (int i = 0; i < 5; ++i) lay.speedButton[i] = makeRect(sl + i * sw, cy, sl + (i + 1) * sw, cy + 24);
    cy += 24 + 4;
    // WAY: 小見出しの下に横長の十字（幅 74・高さ 50）。矢印の先端は中心の近くに寄せる。
    const int mid = (cl + cr) / 2;
    const int halfW = 11;  // 上下のキーの幅の半分
    const int sideW = 30;  // 左右のキーの幅
    lay.wayLabel = makeRect(cl, cy, cr, cy + 18);
    cy += 18;
    lay.wayButton[0] = makeRect(mid - halfW, cy, mid + halfW, cy + 22);
    lay.wayButton[1] = makeRect(mid - halfW, cy + 28, mid + halfW, cy + 50);
    const int sideTip = halfW - 4;  // 左右の先端の中心からの距離
    lay.wayButton[2] = makeRect(mid - sideTip - sideW, cy + 16, mid - sideTip, cy + 34);
    lay.wayButton[3] = makeRect(mid + sideTip, cy + 16, mid + sideTip + sideW, cy + 34);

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
