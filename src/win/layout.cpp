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

Viewport viewportOf(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    return fitViewport(static_cast<int>(rc.right - rc.left), static_cast<int>(rc.bottom - rc.top));
}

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
    // 右列は Viewport 幅の約 27%（小さすぎる場合の下限あり）。
    int panelW = std::min(std::max(vpW * 27 / 100, 180), std::max(0, vpW - 100));
    int mapRight = vpW - panelW;
    int px = mapRight;
    lay.map = makeRect(0, 0, mapRight, vpH);

    const int statusH = 130;
    const int commandH = 100;
    int condH = std::max(60, std::min(190, (vpH - statusH - commandH) / 2));
    int y = 0;
    lay.status = makeRect(px, y, vpW, y + statusH);
    y += statusH;
    lay.condition = makeRect(px, y, vpW, y + condH);
    y += condH;
    lay.command = makeRect(px, y, vpW, y + commandH);
    y += commandH;
    lay.location = makeRect(px, y, vpW, std::max(y + 40, vpH));

    // COMMAND: 速度ボタン 5 個と TORPID ボタン。
    int bx = px + 10;
    int by = lay.command.top + 28;
    int bw = std::max(10, (panelW - 20 - 4 * 6) / 5);
    for (int i = 0; i < 5; ++i) {
        int l = bx + i * (bw + 6);
        lay.speedButton[i] = makeRect(l, by, l + bw, by + 26);
    }
    lay.torpidButton = makeRect(bx, by + 34, px + panelW - 10, by + 60);

    // LOCATION: 縦長（幅 : 高さ = 1 : 2）のミニマップを中央に置く。
    int availH = std::max(10, static_cast<int>(lay.location.bottom - lay.location.top) - 36);
    int availW = std::max(10, panelW - 20);
    int mmH = std::min(availH, availW * 2);
    int mmW = std::max(5, mmH / 2);
    int mx = px + (panelW - mmW) / 2;
    int my = lay.location.top + 28;
    lay.minimap = makeRect(mx, my, mx + mmW, my + mmH);
    return lay;
}

RECT conditionRowRect(const Layout& lay, int i) {
    const int rowH = 16;
    const int top = lay.condition.top + 26;
    int perCol = (lay.condition.bottom - top - 4) / rowH;
    if (perCol < 1 || i < 0) return makeRect(0, 0, 0, 0);
    int col = i / perCol;
    int row = i % perCol;
    int colW = (lay.condition.right - lay.condition.left - 16) / 2;
    if (col >= 2) return makeRect(0, 0, 0, 0);
    int l = lay.condition.left + 8 + col * colW;
    int t = top + row * rowH;
    return makeRect(l, t, l + colW - 4, t + rowH);
}

}  // namespace win
}  // namespace tdos
