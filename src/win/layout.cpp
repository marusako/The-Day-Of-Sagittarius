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
    lay.map = makeRect(0, 0, mapRight, vpH);

    const int statusH = 110;
    int condH = std::max(60, std::min(190, vpH - statusH - 150));
    int y = 0;
    lay.status = makeRect(px, y, vpW, y + statusH);
    y += statusH;
    lay.condition = makeRect(px, y, vpW, y + condH);
    y += condH;
    // 残りの高さを左右に分ける。左が COMMAND、右が LOCATION。
    const int midX = px + panelW / 2;
    const int bottom = std::max(y + 40, vpH);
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

    // LOCATION: 縦長（幅 : 高さ = 1 : 2）のミニマップを枠の中に収めて中央に置く。
    int locW = static_cast<int>(lay.location.right - lay.location.left);
    int availH = std::max(10, static_cast<int>(lay.location.bottom - lay.location.top) - 30);
    int availW = std::max(10, locW - 12);
    int mmH = std::min(availH, availW * 2);
    int mmW = std::max(5, mmH / 2);
    int mx = lay.location.left + (locW - mmW) / 2;
    int my = lay.location.top + 24;
    lay.minimap = makeRect(mx, my, mx + mmW, my + mmH);
    return lay;
}

RECT conditionRowRect(const Layout& lay, int i, int total) {
    const int rowH = 16;
    const int top = lay.condition.top + 26;
    int perCol = (lay.condition.bottom - top - 4) / rowH;
    if (perCol < 1 || i < 0) return makeRect(0, 0, 0, 0);
    const int fullW = lay.condition.right - lay.condition.left - 16;
    if (total <= perCol) {
        if (i >= total) return makeRect(0, 0, 0, 0);
        int t = top + i * rowH;
        return makeRect(lay.condition.left + 8, t, lay.condition.left + 8 + fullW, t + rowH);
    }
    int col = i / perCol;
    int row = i % perCol;
    int colW = fullW / 2;
    if (col >= 2) return makeRect(0, 0, 0, 0);
    int l = lay.condition.left + 8 + col * colW;
    int t = top + row * rowH;
    return makeRect(l, t, l + colW - 4, t + rowH);
}

}  // namespace win
}  // namespace tdos
