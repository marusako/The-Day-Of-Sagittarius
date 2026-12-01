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

SetupFrames setupFrames(int vpW, int vpH) {
    const int ox = std::max(0, (vpW - kSetupW) / 2);
    const int oy = std::max(0, (vpH - kSetupH) / 2);
    SetupFrames f;
    f.prep = makeRect(ox, oy, ox + kSetupW, oy + 190);
    f.status = makeRect(ox, oy + 200, ox + kSetupW, oy + 200 + 160);
    return f;
}

Layout computeLayout(int vpW, int vpH) {
    Layout lay;
    // 右列は 画面幅の 34%（小さすぎる場合の下限、マップが残る上限あり）。
    int panelW = std::min(std::max(vpW * 34 / 100, 180), std::max(0, vpW - 100));
    int mapRight = vpW - panelW;
    int px = mapRight;
    // MAP は枠つき。見出し帯の下・左右下の線の内側が描画領域。
    lay.mapFrame = makeRect(0, 0, mapRight, vpH);
    lay.map = makeRect(5, 24, std::max(6, mapRight - 5), std::max(25, vpH - 5));

    const int statusH = 104;
    const int commandMinH = 302;  // COMMAND の部品が収まる高さ
    int condH = std::max(60, std::min(190, vpH - statusH - commandMinH));
    int y = 0;
    lay.status = makeRect(px, y, vpW, y + statusH);
    y += statusH;
    lay.condition = makeRect(px, y, vpW, y + condH);
    y += condH;
    // 残りの高さを左右に分ける。右が LOCATION（ミニマップがちょうど収まる幅）、余りが左の COMMAND。
    const int bottom = std::max(y + 40, vpH);
    const int minCommandW = 110;
    const int minimapMargin = 8;  // LOCATION の枠の左右とミニマップの間
    int mmW = std::min((bottom - y - 30) / 2, std::max(60, panelW - minCommandW) - 2 * minimapMargin);
    mmW = std::max(5, mmW);
    const int locW = mmW + 2 * minimapMargin;
    const int midX = vpW - locW;
    lay.command = makeRect(px, y, midX, bottom);
    lay.location = makeRect(midX, y, vpW, bottom);

    // COMMAND: 見出し 18・ボタン 22・間隔 3 で上から並べる。
    const int cl = lay.command.left + 6;
    const int cr = lay.command.right - 6;
    int cy = lay.command.top + 22;
    lay.attackHeader = makeRect(cl, cy, cr, cy + 18);
    cy += 19;
    lay.laserButton = makeRect(cl, cy, cr, cy + 22);
    cy += 25;
    lay.torpidButton = makeRect(cl, cy, cr, cy + 22);
    cy += 25 + 1;
    lay.scoutHeader = makeRect(cl, cy, cr, cy + 18);
    cy += 19;
    lay.deployButton = makeRect(cl, cy, cr, cy + 22);
    cy += 25;
    lay.changeButton = makeRect(cl, cy, cr, cy + 22);
    cy += 25 + 1;
    lay.moveHeader = makeRect(cl, cy, cr, cy + 18);
    cy += 19;
    lay.speedLabelX = cl;
    lay.speedLabelY = cy;
    cy += 19;
    const int gap = 3;
    int bw = std::max(8, (cr - cl - 4 * gap) / 5);
    for (int i = 0; i < 5; ++i) {
        int l = cl + i * (bw + gap);
        lay.speedButton[i] = makeRect(l, cy, l + bw, cy + 22);
    }
    cy += 22 + 6;
    // WAY: 3x3 の十字。左上のマスに文字、上・左・右・下にボタン。
    const int cw = 24;
    const int ch = 20;
    int padW = 3 * cw + 2 * gap;
    int padL = lay.command.left + std::max(0, static_cast<int>(lay.command.right - lay.command.left) - padW) / 2;
    auto cell = [&](int col, int row) {
        int l = padL + col * (cw + gap);
        int t = cy + row * (ch + gap);
        return makeRect(l, t, l + cw, t + ch);
    };
    lay.wayLabel = cell(0, 0);
    lay.wayButton[0] = cell(1, 0);
    lay.wayButton[1] = cell(1, 2);
    lay.wayButton[2] = cell(0, 1);
    lay.wayButton[3] = cell(2, 1);

    // LOCATION: 縦長（幅 : 高さ = 1 : 2）のミニマップ。枠の幅は上でミニマップに合わせてある。
    const int mx = lay.location.left + minimapMargin;
    const int my = lay.location.top + 24;
    lay.minimap = makeRect(mx, my, mx + mmW, my + mmW * 2);
    return lay;
}

namespace {

// 行の高さの標準と下限。艦隊が多いときは下限まで詰める。
constexpr int kCondRowH = 16;
constexpr int kCondRowHMin = 12;

struct CondGeometry {
    int rowH;
    int perCol;
    int capacity;  // 表示できる行の総数（total が収まらないときは「…ほか N」の行も含む）
};

CondGeometry condGeometry(const Layout& lay, int total) {
    const int top = lay.condition.top + 26;
    const int avail = lay.condition.bottom - top - 4;
    CondGeometry g = {kCondRowH, 0, 0};
    for (int h = kCondRowH; h >= kCondRowHMin; --h) {
        g.rowH = h;
        g.perCol = avail / h;
        g.capacity = g.perCol < 1 ? 0 : (total <= g.perCol ? g.perCol : g.perCol * 2);
        if (total <= g.capacity) break;
    }
    return g;
}

}  // namespace

int conditionShownCount(const Layout& lay, int total) {
    const CondGeometry g = condGeometry(lay, total);
    if (total <= g.capacity) return total;
    return std::max(0, g.capacity - 1);  // 最後の 1 行は「…ほか N」に使う
}

RECT conditionRowRect(const Layout& lay, int i, int total) {
    const CondGeometry g = condGeometry(lay, total);
    const int top = lay.condition.top + 26;
    if (g.perCol < 1 || i < 0 || i >= g.capacity) return makeRect(0, 0, 0, 0);
    const int fullW = lay.condition.right - lay.condition.left - 16;
    if (total <= g.perCol) {
        if (i >= total) return makeRect(0, 0, 0, 0);
        int t = top + i * g.rowH;
        return makeRect(lay.condition.left + 8, t, lay.condition.left + 8 + fullW, t + g.rowH);
    }
    int col = i / g.perCol;
    int row = i % g.perCol;
    int colW = fullW / 2;
    int l = lay.condition.left + 8 + col * colW;
    int t = top + row * g.rowH;
    return makeRect(l, t, l + colW - 4, t + g.rowH);
}

}  // namespace win
}  // namespace tdos
