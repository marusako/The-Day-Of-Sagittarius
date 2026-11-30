#include <algorithm>
#include <cmath>

#include "app.h"

namespace tdos {
namespace win {

namespace {

const COLORREF kNavy = RGB(10, 20, 60);
const COLORREF kWhite = RGB(255, 255, 255);
const COLORREF kBlue = RGB(80, 140, 255);
const COLORREF kAllyAi = RGB(110, 150, 190);  // 味方 AI の艦隊（薄い青）
const COLORREF kRed = RGB(255, 70, 70);
const COLORREF kYellow = RGB(255, 230, 0);
const COLORREF kGray = RGB(90, 90, 110);
const COLORREF kGridCyan = RGB(0, 90, 110);    // マップのグリッド
const COLORREF kMiniGrid = RGB(50, 60, 90);    // ミニマップの薄いグリッド
const COLORREF kSearchBlue = RGB(70, 100, 170);  // 味方の索敵円
const COLORREF kLabelBlue = RGB(130, 160, 220);  // 「A-B」ラベル（味方）
const COLORREF kLabelRed = RGB(220, 140, 140);   // 同じく敵
const double kGridStep = 200.0;                // グリッドの間隔（ワールド座標）
const int kFleetIconSize = 9;                  // 艦隊アイコン（円錐）の大きさ（画面上で固定）

int roundi(double v) { return static_cast<int>(std::lround(v)); }

void text(HDC dc, int x, int y, const std::wstring& s, COLORREF color) {
    SetTextColor(dc, color);
    TextOutW(dc, x, y, s.c_str(), static_cast<int>(s.size()));
}

void textCentered(HDC dc, const RECT& r, const std::wstring& s, COLORREF color) {
    SetTextColor(dc, color);
    RECT rc = r;
    DrawTextW(dc, s.c_str(), static_cast<int>(s.size()), &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
}

void circle(HDC dc, int cx, int cy, int r) { Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1); }

// 枠線のみ・見出しを中央寄せで描く。背景は濃紺。
void drawPanel(HDC dc, const RECT& r, const wchar_t* title) {
    HBRUSH bg = CreateSolidBrush(kNavy);
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, kWhite);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    RECT head = r;
    head.bottom = head.top + 22;
    textCentered(dc, head, title, kWhite);
}

void frameRect(HDC dc, const RECT& r, COLORREF color, int width) {
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

// 中心 (x, y)・半径 r の三角形（円錐）。先端が heading（ラジアン。右が 0、下が +π/2）を向く。
// 現在のペンとブラシで塗る。
void cone(HDC dc, int x, int y, int r, double heading) {
    const double dx = std::cos(heading);
    const double dy = std::sin(heading);
    const double bx = x - dx * r * 0.75;  // 底辺の中心
    const double by = y - dy * r * 0.75;
    const double px = -dy * r * 0.75;     // 底辺方向（進行方向に直角）
    const double py = dx * r * 0.75;
    POINT pts[3];
    pts[0].x = roundi(x + dx * r);
    pts[0].y = roundi(y + dy * r);
    pts[1].x = roundi(bx + px);
    pts[1].y = roundi(by + py);
    pts[2].x = roundi(bx - px);
    pts[2].y = roundi(by - py);
    Polygon(dc, pts, 3);
}

// 暗くした色（押し込んだボタンの塗り用）。
COLORREF darker(COLORREF c) { return RGB(GetRValue(c) / 2, GetGValue(c) / 2, GetBValue(c) / 2); }

bool inGroup(const App& app, int id) { return std::find(app.group.begin(), app.group.end(), id) != app.group.end(); }

void fillRectColor(HDC dc, const RECT& r, COLORREF color) {
    HBRUSH b = CreateSolidBrush(color);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

// pressed なら、くぼんだ見た目（暗い塗り・枠を内側へ 1px・文字を 1px ずらす）。
void drawButton(HDC dc, const RECT& r, const wchar_t* label, COLORREF fill, bool pressed = false) {
    if (!pressed) {
        fillRectColor(dc, r, fill);
        frameRect(dc, r, kWhite, 1);
        textCentered(dc, r, label, kWhite);
        return;
    }
    fillRectColor(dc, r, darker(fill));
    RECT in = {r.left + 1, r.top + 1, r.right - 1, r.bottom - 1};
    frameRect(dc, in, kWhite, 1);
    RECT t = r;
    OffsetRect(&t, 1, 1);
    textCentered(dc, t, label, kWhite);
}

void drawFleet(HDC dc, const Camera& cam, const Fleet& f, bool selected, bool grouped, bool enemy, bool human,
               bool target, HFONT labelFont, HFONT normalFont) {
    Vec2 s = worldToScreen(cam, f.pos);
    int x = roundi(s.x);
    int y = roundi(s.y);
    COLORREF col = enemy ? kRed : (human ? kBlue : kAllyAi);

    // 索敵円（選択中の味方の 1 本の実線と、中心を通る十字の細線。円の内側だけ）
    HPEN solid = CreatePen(PS_SOLID, 1, kSearchBlue);
    HGDIOBJ oldPen = SelectObject(dc, solid);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    if (!enemy && selected) {
        int r = roundi(searchRadiusFor(f.speedLevel) * cam.zoom);
        circle(dc, x, y, r);
        MoveToEx(dc, x - r, y, nullptr);
        LineTo(dc, x + r + 1, y);
        MoveToEx(dc, x, y - r, nullptr);
        LineTo(dc, x, y + r + 1);
    }
    // 移動先
    if (human && f.hasDest) {
        Vec2 d = worldToScreen(cam, f.dest);
        MoveToEx(dc, x, y, nullptr);
        LineTo(dc, roundi(d.x), roundi(d.y));
        circle(dc, roundi(d.x), roundi(d.y), 4);
    }
    SelectObject(dc, oldPen);
    DeleteObject(solid);

    const bool framed = selected || grouped;  // 操作対象（主選択とグループ）は黄枠
    HPEN pen = CreatePen(PS_SOLID, framed ? 3 : 1, framed ? kYellow : col);
    HBRUSH brush = CreateSolidBrush(col);
    oldPen = SelectObject(dc, pen);
    SelectObject(dc, brush);
    cone(dc, x, y, kFleetIconSize, f.heading);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    DeleteObject(brush);

    if (target) {
        // 攻撃対象に選んだ敵の赤い二重丸
        HPEN ring = CreatePen(PS_SOLID, 2, RGB(255, 0, 0));
        oldPen = SelectObject(dc, ring);
        oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        circle(dc, x, y, 13);
        circle(dc, x, y, 18);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(ring);
    }

    // 画面外では文字を描かない
    if (x < 0 || y < 0 || x > cam.viewW || y > cam.viewH) return;
    std::string label = fleetLabel(f.player, f.index);
    if (isFlagship(f.index)) label += " (旗艦)";
    SelectObject(dc, labelFont);
    text(dc, x + 12, y - 8, widen(label), enemy ? kLabelRed : kLabelBlue);
    SelectObject(dc, normalFont);
    text(dc, x + 12, y + 8, std::to_wstring(f.ships), col);
}

void drawMap(HDC dc, const App& app, const Layout& lay) {
    int saved = SaveDC(dc);
    const RECT& m = lay.map;
    IntersectClipRect(dc, m.left, m.top, m.right, m.bottom);
    SetViewportOrgEx(dc, m.left, m.top, nullptr);

    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));  // マップの暗い背景
    RECT all;
    all.left = 0;
    all.top = 0;
    all.right = m.right - m.left;
    all.bottom = m.bottom - m.top;
    FillRect(dc, &all, black);

    // グリッド（ワールド座標で 200 ごと。マップの範囲の中だけ）
    {
        HPEN grid = CreatePen(PS_SOLID, 1, kGridCyan);
        HGDIOBJ oldGrid = SelectObject(dc, grid);
        for (double gx = 0.0; gx <= kMapWidth; gx += kGridStep) {
            Vec2 a = worldToScreen(app.cam, Vec2{gx, 0.0});
            Vec2 b = worldToScreen(app.cam, Vec2{gx, kMapHeight});
            MoveToEx(dc, roundi(a.x), roundi(a.y), nullptr);
            LineTo(dc, roundi(b.x), roundi(b.y));
        }
        for (double gy = 0.0; gy <= kMapHeight; gy += kGridStep) {
            Vec2 a = worldToScreen(app.cam, Vec2{0.0, gy});
            Vec2 b = worldToScreen(app.cam, Vec2{kMapWidth, gy});
            MoveToEx(dc, roundi(a.x), roundi(a.y), nullptr);
            LineTo(dc, roundi(b.x), roundi(b.y));
        }
        SelectObject(dc, oldGrid);
        DeleteObject(grid);
    }

    // マップの外枠
    Vec2 tl = worldToScreen(app.cam, Vec2{0.0, 0.0});
    Vec2 br = worldToScreen(app.cam, Vec2{kMapWidth, kMapHeight});
    RECT edge;
    edge.left = roundi(tl.x);
    edge.top = roundi(tl.y);
    edge.right = roundi(br.x);
    edge.bottom = roundi(br.y);
    frameRect(dc, edge, kGray, 1);

    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive) continue;
        if (f.team == 0) {
            drawFleet(dc, app.cam, f, f.id == app.selected, inGroup(app, f.id), false, f.player == kHumanPlayer, false,
                      app.smallFont, app.font);
        } else if (app.scan || app.battle.isVisible(0, f.id)) {
            drawFleet(dc, app.cam, f, false, false, true, false, f.id == app.targetId, app.smallFont, app.font);
        }
    }
    for (const Missile& ms : app.battle.missiles()) {
        if (!ms.alive) continue;
        Vec2 s = worldToScreen(app.cam, ms.pos);
        int x = roundi(s.x);
        int y = roundi(s.y);
        HBRUSH b = CreateSolidBrush(ms.team == 0 ? RGB(160, 200, 255) : RGB(255, 160, 160));
        RECT dot;
        dot.left = x - 2;
        dot.top = y - 2;
        dot.right = x + 2;
        dot.bottom = y + 2;
        FillRect(dc, &dot, b);
        DeleteObject(b);
    }

    // 砲撃の弾（短い黄色の線分）
    HPEN shellPen = CreatePen(PS_SOLID, 2, kYellow);
    HGDIOBJ oldShellPen = SelectObject(dc, shellPen);
    for (const Shell& sh : app.battle.shells()) {
        Vec2 tail = worldToScreen(app.cam, sh.pos);
        Vec2 head = worldToScreen(app.cam, Vec2{sh.pos.x + sh.dir.x * 12.0, sh.pos.y + sh.dir.y * 12.0});
        MoveToEx(dc, roundi(tail.x), roundi(tail.y), nullptr);
        LineTo(dc, roundi(head.x), roundi(head.y));
    }
    SelectObject(dc, oldShellPen);
    DeleteObject(shellPen);

    // 左上の情報 4 行
    if (app.selected >= 0) {
        const Fleet& sel = app.battle.fleets()[static_cast<size_t>(app.selected)];
        int squadrons = 0;
        for (const Fleet& f : app.battle.fleets()) {
            if (f.alive && f.team == 0 && f.player == sel.player && f.index >= 2) ++squadrons;
        }
        int alive = 0;
        for (const Fleet& f : app.battle.fleets()) {
            if (f.alive && f.team == kHumanTeam && f.player == kHumanPlayer) ++alive;
        }
        text(dc, 8, 6, widen(statusLine(sel, displayFleetName(sel, app.settings.fleetName))), kWhite);
        text(dc, 8, 24, L"分隊 " + std::to_wstring(kSquadronUnit) + L" 隻 × " + std::to_wstring(squadrons), kWhite);
        text(dc, 8, 42, L"艦隊 " + std::to_wstring(alive) + L" / " + std::to_wstring(kMaxFleets), kWhite);
        text(dc, 8, 60, L"経過 " + widen(elapsedText(app.battle.elapsedSeconds())), kWhite);
        text(dc, 8, 78, L"SPEED " + std::to_wstring(sel.speedLevel), kWhite);
        text(dc, 8, 96, L"MISSILE " + std::to_wstring(sel.missiles), kWhite);
        text(dc, 8, 114, L"LASER \u221E", kWhite);
    }
    // チート・SCAN の表示は右上（左上の情報とぶつからない位置）
    if (app.lockMain) text(dc, all.right - 80, 6, L"視点固定", kYellow);
    if (app.config.enemyCheat) text(dc, all.right - 80, 24, L"チート", kYellow);
    if (app.scan) text(dc, all.right - 80, 42, L"SCAN", kYellow);
    if (!app.notice.empty()) text(dc, 8, all.bottom - 26, app.notice, kYellow);
    if (app.warpPending) text(dc, 8, all.bottom - 46, L"ワープ先をクリックしてください（Esc で取消）", kYellow);

    // 勝敗
    int w = app.battle.winner();
    if (w != -1) {
        SelectObject(dc, app.bigFont);
        RECT center = all;
        textCentered(dc, center, w == 0 ? L"勝利" : L"敗北", kYellow);
        SelectObject(dc, app.font);
    } else if (app.paused) {
        SelectObject(dc, app.bigFont);
        RECT center = all;
        textCentered(dc, center, L"PAUSE", kYellow);
        SelectObject(dc, app.font);
    }
    RestoreDC(dc, saved);
}

void drawStatus(HDC dc, const App& app, const Layout& lay) {
    if (app.selected < 0) {
        drawPanel(dc, lay.status, L"STATUS");
        return;
    }
    const Fleet& f = app.battle.fleets()[static_cast<size_t>(app.selected)];
    const StatusAllocation& a = app.config.allocation[f.team];
    std::wstring title = L"SOS団宇宙軍 " + widen(displayFleetName(f, app.settings.fleetName));
    drawPanel(dc, lay.status, title.c_str());
    int x = lay.status.left + 10;
    int y = lay.status.top + 28;
    text(dc, x, y, L"SHIPS LEFT  " + std::to_wstring(f.ships) + L" / " + std::to_wstring(kFleetShips), kWhite);
    text(dc, x, y + 20, L"SPEED  " + std::to_wstring(a.speed), kWhite);
    text(dc, x, y + 40, L"DEFENSIVE POWER  " + std::to_wstring(a.defense), kWhite);
    text(dc, x, y + 60, L"OFFENSIVE POWER  " + std::to_wstring(a.attack), kWhite);
}

void drawCondition(HDC dc, const App& app, const Layout& lay) {
    drawPanel(dc, lay.condition, L"CONDITION OF YOUR SIDE");
    int total = 0;
    for (const Fleet& f : app.battle.fleets()) {
        if (f.alive && f.team == kHumanTeam && f.player == kHumanPlayer) ++total;
    }
    int row = 0;
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive || f.team != kHumanTeam || f.player != kHumanPlayer) continue;
        RECT r = conditionRowRect(lay, row, total);
        ++row;
        if (r.right <= r.left) continue;
        // 矢印マーク ＋ 艦隊名（入りきらなければ「…」で省略）＋ 隻数（右寄せ）。2 列のときは隻数だけ短くする
        bool wide = r.right - r.left > 150;
        HPEN pen = CreatePen(PS_SOLID, 1, kBlue);
        HBRUSH brush = CreateSolidBrush(kBlue);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        POINT arrow[3] = {{r.left + 3, r.top + 3}, {r.left + 3, r.bottom - 3}, {r.left + 11, (r.top + r.bottom) / 2}};
        Polygon(dc, arrow, 3);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
        DeleteObject(brush);
        std::wstring n = std::to_wstring(f.ships);
        if (wide) n += L"/" + std::to_wstring(kFleetShips);
        int numW = wide ? 70 : 42;
        SetTextColor(dc, kWhite);
        RECT nr = r;
        nr.right -= 2;
        DrawTextW(dc, n.c_str(), static_cast<int>(n.size()), &nr, DT_RIGHT | DT_SINGLELINE | DT_NOCLIP);
        std::wstring name = widen(displayFleetName(f, app.settings.fleetName));
        RECT tr = r;
        tr.left += 14;
        tr.right -= numW;
        DrawTextW(dc, name.c_str(), static_cast<int>(name.size()), &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (f.id == app.selected || inGroup(app, f.id)) frameRect(dc, r, kYellow, 1);
    }
}

void drawCommand(HDC dc, const App& app, const Layout& lay) {
    drawPanel(dc, lay.command, L"COMMAND");
    const COLORREF kButton = RGB(40, 50, 100);
    text(dc, lay.attackHeader.left, lay.attackHeader.top, L"ATTACK", kWhite);
    drawButton(dc, lay.laserButton, L"LASER", RGB(120, 40, 40), app.pressedButton == 0);
    drawButton(dc, lay.torpidButton, L"TORPID", RGB(120, 40, 40), app.pressedButton == 1);
    text(dc, lay.scoutHeader.left, lay.scoutHeader.top, L"SCOUT", kWhite);
    drawButton(dc, lay.deployButton, L"DEPLOY", kButton, app.pressedButton == 2);
    drawButton(dc, lay.changeButton, L"CHANGE", kButton, app.pressedButton == 3);
    text(dc, lay.moveHeader.left, lay.moveHeader.top, L"MOVE", kWhite);
    text(dc, lay.speedLabelX, lay.speedLabelY, L"SPEED", kWhite);

    int current = -1;
    if (app.selected >= 0) current = app.battle.fleets()[static_cast<size_t>(app.selected)].speedLevel;
    for (int i = 0; i < 5; ++i) {
        const RECT& r = lay.speedButton[i];
        bool on = i == current;
        fillRectColor(dc, r, on ? RGB(200, 160, 0) : kButton);
        frameRect(dc, r, on ? kYellow : kWhite, on ? 2 : 1);
        textCentered(dc, r, std::to_wstring(i), kWhite);
    }

    textCentered(dc, lay.wayLabel, L"WAY", kWhite);
    static const wchar_t* const kWayMarks[4] = {L"\u25B2", L"\u25BC", L"\u25C0", L"\u25B6"};  // 上 下 左 右
    for (int i = 0; i < 4; ++i) {
        drawButton(dc, lay.wayButton[i], kWayMarks[i], app.wayDir == i ? RGB(200, 160, 0) : kButton);
    }
}

void drawLocation(HDC dc, const App& app, const Layout& lay) {
    drawPanel(dc, lay.location, L"LOCATION");
    const RECT& m = lay.minimap;
    int mw = static_cast<int>(m.right - m.left);
    int mh = static_cast<int>(m.bottom - m.top);
    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    FillRect(dc, &m, black);

    // 薄いグリッド（縦横 4 分割）
    HPEN grid = CreatePen(PS_SOLID, 1, kMiniGrid);
    HGDIOBJ oldGrid = SelectObject(dc, grid);
    for (int i = 1; i < 4; ++i) {
        int gx = m.left + mw * i / 4;
        int gy = m.top + mh * i / 4;
        MoveToEx(dc, gx, m.top, nullptr);
        LineTo(dc, gx, m.bottom);
        MoveToEx(dc, m.left, gy, nullptr);
        LineTo(dc, m.right, gy);
    }
    SelectObject(dc, oldGrid);
    DeleteObject(grid);
    frameRect(dc, m, kGray, 1);

    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive) continue;
        if (f.team == 1 && !app.scan && !app.battle.isVisible(0, f.id)) continue;
        Vec2 p = worldToMinimap(f.pos, mw, mh);
        int x = m.left + roundi(p.x);
        int y = m.top + roundi(p.y);
        COLORREF col = f.team == 0 ? (f.player == kHumanPlayer ? kBlue : kAllyAi) : kRed;
        HPEN pen = CreatePen(PS_SOLID, 1, col);
        HBRUSH b = CreateSolidBrush(col);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, b);
        cone(dc, x, y, 4, f.heading);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
        DeleteObject(b);
    }

    // 画面範囲
    Vec2 a = worldToMinimap(screenToWorld(app.cam, Vec2{0.0, 0.0}), mw, mh);
    Vec2 z = worldToMinimap(screenToWorld(app.cam, Vec2{static_cast<double>(app.cam.viewW), static_cast<double>(app.cam.viewH)}), mw, mh);
    RECT view;
    view.left = m.left + std::max(0, std::min(mw, roundi(a.x)));
    view.top = m.top + std::max(0, std::min(mh, roundi(a.y)));
    view.right = m.left + std::max(0, std::min(mw, roundi(z.x)));
    view.bottom = m.top + std::max(0, std::min(mh, roundi(z.y)));
    frameRect(dc, view, kWhite, 1);
}

}  // namespace

void renderBattle(HDC dc, const App& app, const Layout& lay, int clientW, int clientH) {
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, app.font);
    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RECT whole;
    whole.left = 0;
    whole.top = 0;
    whole.right = clientW;
    whole.bottom = clientH;
    FillRect(dc, &whole, black);

    drawMap(dc, app, lay);
    drawStatus(dc, app, lay);
    drawCondition(dc, app, lay);
    drawCommand(dc, app, lay);
    drawLocation(dc, app, lay);
    SelectObject(dc, oldFont);
}

}  // namespace win
}  // namespace tdos
