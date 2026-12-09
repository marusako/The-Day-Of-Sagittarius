#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "app.h"
#include "header_art.h"

namespace tdos {
namespace win {

namespace {

// 画面に出す名前。ONLINE は握手で交換した両チームの名前、OFFLINE は設定の自分の名前（team 0）だけ。
TeamNames teamNamesOf(const App& app) {
    if (app.online) return app.onlineNames;
    TeamNames n;
    n.fleet[0] = app.settings.fleetName;
    n.army[0] = app.settings.armyName;
    return n;
}

const COLORREF kWhite = RGB(255, 255, 255);
const COLORREF kAllyGreen = RGB(70, 200, 100);  // 自分の艦隊・分隊・TORPID・レーザー（緑）
const COLORREF kRed = RGB(255, 70, 70);
const COLORREF kLostMark = RGB(150, 60, 60);  // 見失いの「？」は薄めにする
const COLORREF kYellow = RGB(255, 230, 0);
const COLORREF kStatusYellow = RGB(255, 222, 89);  // STATUS の見出し（完成図の色）
const COLORREF kGray = RGB(90, 90, 110);
const COLORREF kGridCyan = RGB(0, 90, 110);    // マップのグリッド
const COLORREF kMiniGrid = RGB(50, 60, 90);    // ミニマップの薄いグリッド
const COLORREF kLabelAlly = RGB(130, 215, 150);  // 艦隊名ラベル（味方）
const COLORREF kLabelRed = RGB(220, 140, 140);   // 同じく敵
const COLORREF kPanelBg = RGB(8, 18, 56);          // 右列パネルの背景
const COLORREF kPanelStripe = RGB(18, 44, 120);    // 斜めの縞
const COLORREF kPanelEdge = RGB(170, 215, 230);    // 外側のフレーム
const COLORREF kPanelInner = RGB(30, 60, 140);     // 内側の暗い青の線
const COLORREF kBarBg = RGB(170, 195, 205);        // タイトルバー
const COLORREF kBarText = RGB(30, 50, 100);
const COLORREF kHeadYellow = RGB(240, 230, 60);
const COLORREF kOrange = RGB(240, 110, 30);
const COLORREF kOrangeLight = RGB(255, 170, 90);
const COLORREF kHeaderRedBg = RGB(90, 15, 25);     // COMMAND の見出し帯
const COLORREF kHeaderArtRed = RGB(230, 5, 14);
const COLORREF kHeaderArtDark = RGB(172, 35, 57);
const COLORREF kBtnFill = RGB(185, 35, 30);
const COLORREF kBtnEdge = RGB(255, 100, 60);
const COLORREF kBtnLitFill = RGB(255, 200, 60);  // 攻撃 ON のボタン（点灯）
const COLORREF kBtnLitEdge = RGB(255, 245, 160);
const COLORREF kBgLit = RGB(18, 38, 90);           // 視界の内側の背景（明るい濃紺）
const COLORREF kGridQuarter = RGB(0, 170, 205);   // マップを 4 等分する太い線
const COLORREF kGridLit = RGB(0, 170, 200);        // 視界の内側のグリッド（明るいシアン）
const COLORREF kRoundFill = RGB(200, 55, 30);
const COLORREF kPadFill = RGB(25, 80, 190);
const COLORREF kPadEdge = RGB(120, 180, 255);
const COLORREF kPadOn = RGB(220, 190, 40);
const COLORREF kMiniBg = RGB(5, 12, 30);
const COLORREF kMiniScan = RGB(14, 30, 60);
const COLORREF kEnemySight = RGB(150, 50, 50);   // scan で見せる敵の視界円（赤系の細い実線）
const int kMinIconRadius = 2;                  // 分隊の描画半径の下限（px）
const int kFlagshipIconRadius = 8;             // 艦隊の描画半径（px）。強調のため倍率で変えない
const double kSquadIconWorldRadius = 3.0;      // 分隊の描画半径（ワールドの大きさ。倍率に合わせて変わる）

int roundi(double v) { return static_cast<int>(std::lround(v)); }

// 艦隊・分隊の描画半径（px）。当たり判定の大きさ（kFleetRadius・kSquadRadius）とは別。
int iconRadius(const Fleet& f, double zoom) {
    if (f.index < 2) return kFlagshipIconRadius;
    return std::max(kMinIconRadius, roundi(kSquadIconWorldRadius * zoom));
}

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

// ---- 右列の部品（GDI の図形だけ）----

void fillPoly(HDC dc, const POINT* pts, int n, COLORREF fill, COLORREF edge, int width) {
    HPEN pen = CreatePen(PS_SOLID, width, edge);
    HBRUSH brush = CreateSolidBrush(fill);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    Polygon(dc, pts, n);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    DeleteObject(brush);
}

void strokePoly(HDC dc, const POINT* pts, int n, COLORREF color, int width) {
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Polygon(dc, pts, n);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

// 右向きの小さな三角（行頭の印）。中心の高さ cy、左端 x。
void drawMarker(HDC dc, int x, int cy, int size, COLORREF color) {
    POINT t[3] = {{x, cy - size}, {x, cy + size}, {x + size + 2, cy}};
    fillPoly(dc, t, 3, color, color, 1);
}

// 濃紺の地に斜めの縞（左下から右上）。外側は水色の 2px 線、内側に暗い青の線。
void drawPanelBackground(HDC dc, const RECT& r) {
    fillRectColor(dc, r, kPanelBg);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
    const int w = r.right - r.left;
    const int h = r.bottom - r.top;
    HPEN stripe = CreatePen(PS_SOLID, 2, kPanelStripe);
    SelectObject(dc, stripe);
    for (int k = -h; k < w; k += 8) {
        MoveToEx(dc, r.left + k, r.bottom, nullptr);
        LineTo(dc, r.left + k + h, r.top);
    }
    RestoreDC(dc, saved);
    DeleteObject(stripe);
    RECT outer = {r.left + 1, r.top + 1, r.right - 1, r.bottom - 1};
    frameRect(dc, outer, kPanelEdge, 2);
    RECT inner = {r.left + 3, r.top + 3, r.right - 3, r.bottom - 3};
    frameRect(dc, inner, kPanelInner, 1);
}

// 薄い灰青の帯に暗い青の太字。右端に最小化と閉じるのボタンの形（飾り。押しても何も起きない）。
void drawTitleBar(HDC dc, const RECT& r, const std::wstring& title, HFONT font) {
    RECT bar = {r.left + 4, r.top + 4, r.right - 4, r.top + 22};
    fillRectColor(dc, bar, kBarBg);
    // 12×12 の枠を右端に 2 つ。左が最小化（下の横線）、右が閉じる（×）。
    const int top = bar.top + 3;
    const RECT minimize = {bar.right - 29, top, bar.right - 17, top + 12};
    const RECT close = {bar.right - 15, top, bar.right - 3, top + 12};
    frameRect(dc, minimize, kBarText, 1);
    frameRect(dc, close, kBarText, 1);
    const RECT dash = {minimize.left + 3, minimize.bottom - 4, minimize.right - 3, minimize.bottom - 2};
    fillRectColor(dc, dash, kBarText);
    HPEN pen = CreatePen(PS_SOLID, 2, kBarText);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    MoveToEx(dc, close.left + 3, close.top + 3, nullptr);
    LineTo(dc, close.right - 3, close.bottom - 3);
    MoveToEx(dc, close.right - 4, close.top + 3, nullptr);
    LineTo(dc, close.left + 2, close.bottom - 3);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    SelectObject(dc, font);
    SetTextColor(dc, kBarText);
    RECT tr = {bar.left + 5, bar.top, bar.right - 30, bar.bottom};
    DrawTextW(dc, title.c_str(), static_cast<int>(title.size()), &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

// COMMAND の見出し帯。ドット絵（header_art.h）を等倍で描き、幅が足りない分は 1 列を伸ばす。
// 文字は斜め線より右の中央に黄色で重ねる。
void drawSectionHeader(HDC dc, const RECT& r, const wchar_t* label, HFONT font) {
    using namespace headerart;
    fillRectColor(dc, r, kHeaderRedBg);
    static_assert(kHeight == kHeaderHeight, "見出しの絵と帯の高さをそろえる");
    const int extra = std::max(0, static_cast<int>(r.right - r.left) - kWidth);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const char c = kRows[y][x];
            if (c == '.') continue;
            int left = r.left + x;
            int width = 1;
            if (x == kStretchColumn) width += extra;
            if (x > kStretchColumn) left += extra;
            const RECT cell = {left, r.top + y, left + width, r.top + y + 1};
            fillRectColor(dc, cell, c == 'D' ? kHeaderArtDark : kHeaderArtRed);
        }
    }
    SelectObject(dc, font);
    SetTextColor(dc, kHeadYellow);
    RECT tr = {r.left + kHeaderTextLeft, r.top - 2, r.right - kRightEdge, r.bottom - 2};  // 文字は 2px 上げる
    DrawTextW(dc, label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
}

// 赤い三角 ＋ 白の太字の小見出し。
void drawSubLabel(HDC dc, int x, int y, int h, const wchar_t* label, HFONT font) {
    drawMarker(dc, x + 4, y + h / 2, 4, kRed);
    SelectObject(dc, font);
    SetTextColor(dc, kWhite);
    RECT tr = {x + 14, y, x + 120, y + h};
    DrawTextW(dc, label, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
}

// 右下の角を 45° に切り落とした赤いボタン。pressed なら暗く・枠を内側へ・文字を 1px ずらす。
void drawAngledButton(HDC dc, const RECT& r, const wchar_t* label, bool pressed, HFONT font, bool lit = false,
                      bool enabled = true) {
    const int l = r.left + (pressed ? 1 : 0);
    const int t = r.top + (pressed ? 1 : 0);
    const int rr = r.right - 1 - (pressed ? 1 : 0);
    const int b = r.bottom - 1 - (pressed ? 1 : 0);
    // 右上を 45° で切り落とす。切り落とし : 残る縦の辺 = 2 : 1。左上の角は直角。
    const int cut = (b - t) * 2 / 3;
    POINT pts[5] = {{l, t}, {rr - cut, t}, {rr, t + cut}, {rr, b}, {l, b}};
    const COLORREF fill = !enabled ? RGB(70, 40, 40) : lit ? kBtnLitFill : kBtnFill;
    const COLORREF edge = !enabled ? RGB(70, 40, 40) : lit ? kBtnLitEdge : kBtnEdge;  // 無効は縁も面と同色で立体感を出さない
    fillPoly(dc, pts, 5, pressed ? darker(fill) : fill, pressed ? darker(edge) : edge, 2);
    SelectObject(dc, font);
    RECT tr = r;
    if (pressed) OffsetRect(&tr, 1, 1);
    textCentered(dc, tr, label, !enabled ? RGB(100, 100, 100) : lit ? RGB(60, 20, 0) : kWhite);
}

// 先端が下を向いたホームベース形（SPEED 用）。on（現在の速度）は黄色の塗りと太い縁。
void drawSpeedKey(HDC dc, const RECT& r, const std::wstring& label, bool on, HFONT font) {
    const int l = r.left;
    const int t = r.top;
    const int rr = r.right - 1;
    const int b = r.bottom - 1;
    const int shoulder = b - (rr - l) / 2;
    POINT pts[5] = {{l, t}, {rr, t}, {rr, shoulder}, {(l + rr) / 2, b}, {l, shoulder}};
    fillPoly(dc, pts, 5, on ? kYellow : kRoundFill, on ? kOrangeLight : kBtnEdge, on ? 3 : 1);
    SelectObject(dc, font);
    RECT tr = {r.left, r.top, r.right, shoulder + 3};
    textCentered(dc, tr, label, on ? RGB(90, 30, 0) : kWhite);
}

// 十字パッドの 1 キー。先端を十字の中心へ向けた、角の丸いホームベース形（dir 0 上 1 下 2 左 3 右）。on で黄色寄りに点灯。
void drawPadKey(HDC dc, const RECT& r, int dir, bool on) {
    const int l = r.left;
    const int t = r.top;
    const int rr = r.right - 1;
    const int b = r.bottom - 1;
    const int cx = (l + rr) / 2;
    const int cy = (t + b) / 2;
    const int tip = dir < 2 ? 11 : 14;  // 先端の長さ
    POINT pts[5];
    switch (dir) {
        case 0: pts[0] = {l, t}; pts[1] = {rr, t}; pts[2] = {rr, b - tip}; pts[3] = {cx, b}; pts[4] = {l, b - tip}; break;
        case 1: pts[0] = {l, b}; pts[1] = {rr, b}; pts[2] = {rr, t + tip}; pts[3] = {cx, t}; pts[4] = {l, t + tip}; break;
        case 2: pts[0] = {l, t}; pts[1] = {l, b}; pts[2] = {rr - tip, b}; pts[3] = {rr, cy}; pts[4] = {rr - tip, t}; break;
        default: pts[0] = {rr, t}; pts[1] = {rr, b}; pts[2] = {l + tip, b}; pts[3] = {l, cy}; pts[4] = {l + tip, t}; break;
    }
    // 5 つの角を 2 次ベジェで丸める（上下キーの外側の角 pts[0], pts[1] は少し大きく）
    constexpr int kSteps = 4;
    POINT rounded[5 * (kSteps + 1)];
    for (int i = 0; i < 5; ++i) {
        const double cut = dir < 2 && i < 2 ? 4.0 : 3.0;
        const POINT p = pts[i];
        auto toward = [&](const POINT& q, double& x, double& y) {
            const double dx = q.x - p.x;
            const double dy = q.y - p.y;
            const double u = cut / std::hypot(dx, dy);
            x = p.x + dx * u;
            y = p.y + dy * u;
        };
        double sx, sy, ex, ey;
        toward(pts[(i + 4) % 5], sx, sy);
        toward(pts[(i + 1) % 5], ex, ey);
        for (int k = 0; k <= kSteps; ++k) {
            const double u = static_cast<double>(k) / kSteps;
            const double v = 1.0 - u;
            rounded[i * (kSteps + 1) + k] = {roundi(v * v * sx + 2 * v * u * p.x + u * u * ex),
                                             roundi(v * v * sy + 2 * v * u * p.y + u * u * ey)};
        }
    }
    fillPoly(dc, rounded, 5 * (kSteps + 1), on ? kPadOn : kPadFill, on ? kYellow : kPadEdge, 2);
}

// 分隊のロックオン・選択の輪。点の半径 ir に対して、すき間 0.3・太さ 0.2（ユーザーの画像の比率）。
void drawSquadRing(HDC dc, int x, int y, int ir, COLORREF color) {
    const int gap = std::max(2, roundi(ir * 0.3));
    const int width = std::max(2, roundi(ir * 0.2));
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    circle(dc, x, y, ir + gap + width / 2);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void drawFleet(HDC dc, const Camera& cam, const Fleet& f, bool selected, bool grouped, bool enemy, bool human,
               bool target, bool showRange, bool showMoveLine, const WeaponTuning& tune, HFONT labelFont, HFONT normalFont, const TeamNames& names) {
    Vec2 s = worldToScreen(cam, f.pos);
    int x = roundi(s.x);
    int y = roundi(s.y);
    COLORREF col = enemy ? kRed : kAllyGreen;
    const int ir = iconRadius(f, cam.zoom);  // 艦隊・分隊の大きさ（ズーム連動）

    // 射程円と艦隊円（操作中の艦隊。分隊の操作中は親の艦隊に出す。視界は明るい塗りだけで輪郭は描かない）
    HPEN solid = CreatePen(PS_SOLID, 1, kAllyGreen);  // 味方の円・移動線はすべて緑
    HGDIOBJ oldPen = SelectObject(dc, solid);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    if (!enemy && showRange) {
        // 射程円（ミサイルとレーザー。分隊は武装なし。色は索敵円と同じ 1 色）
        if (f.index < 2) {
            circle(dc, x, y, roundi(tune.missileRange * cam.zoom));
            circle(dc, x, y, roundi(tune.laserRange * cam.zoom));
        }
        // 艦隊円（主艦隊のみ。分隊が出現し、集合で合体する範囲）
        if (f.index == 1) circle(dc, x, y, roundi(tune.fleetCircleRadius * cam.zoom));
    }
    // 移動先
    if (showMoveLine && !enemy && (human || f.ordered) && f.hasDest) {  // 味方 CPU は人間が指示した間だけ移動先を出す
        Vec2 d = worldToScreen(cam, f.dest);
        MoveToEx(dc, x, y, nullptr);
        LineTo(dc, roundi(d.x), roundi(d.y));
        circle(dc, roundi(d.x), roundi(d.y), ir);
    }
    SelectObject(dc, oldPen);
    DeleteObject(solid);

    const bool squad = f.index >= 2;
    const bool chosen = selected || grouped;  // 操作対象（主選択とグループ）。敵のロックオンと同じ形で、味方の色の印を付ける
    HPEN pen = CreatePen(PS_SOLID, 1, col);
    HBRUSH brush = CreateSolidBrush(col);
    oldPen = SelectObject(dc, pen);
    SelectObject(dc, brush);
    if (f.index >= 2) {
        circle(dc, x, y, ir);  // 分隊は円錐より小さい塗り点
    } else {
        cone(dc, x, y, ir, screenHeading(cam, f.heading));  // 参加者の画面は 180 度回っているので向きも回す
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    DeleteObject(brush);

    if (squad && (chosen || target)) {
        drawSquadRing(dc, x, y, ir, target ? kRed : col);
    } else if (target || chosen) {
        // 攻撃対象に選んだ敵艦隊の赤い二重丸。操作中の味方艦隊は同じ形を味方の色で
        HPEN ring = CreatePen(PS_SOLID, 2, target ? RGB(255, 0, 0) : col);
        oldPen = SelectObject(dc, ring);
        oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        circle(dc, x, y, std::max(roundi(ir * 1.45), 8));  // 小さい図形でも目立つ下限
        circle(dc, x, y, std::max(roundi(ir * 2.0), 14));
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(ring);
    }

    // 画面外では文字を描かない
    if (x < 0 || y < 0 || x > cam.viewW || y > cam.viewH) return;
    if (isFlagship(f.index)) {  // 名前と隻数は艦隊だけ（分隊の識別表示は出さない）
        const std::string label = mapFleetName(f, names);  // 設定の名前（自分の旗艦）か「味方／敵 第N艦隊」。第 1 艦隊は★
        SelectObject(dc, labelFont);
        // 文字の大きさは固定。位置はアイコンの真下の中央そろえ（名前、その下に隻数）
        const int top = y + std::max(18, roundi(ir * 2.0) + 4);  // 操作中の二重丸（半径 2×ir、下限 14）の外側
        SetTextColor(dc, enemy ? kLabelRed : kLabelAlly);
        RECT nameBox = {x - 100, top, x + 100, top + 16};
        const std::wstring wlabel = widen(label);
        DrawTextW(dc, wlabel.c_str(), static_cast<int>(wlabel.size()), &nameBox, DT_CENTER | DT_SINGLELINE | DT_NOCLIP);
        SelectObject(dc, normalFont);
        SetTextColor(dc, col);
        RECT shipsBox = {x - 100, top + 16, x + 100, top + 32};
        const std::wstring wships = std::to_wstring(f.ships);
        DrawTextW(dc, wships.c_str(), static_cast<int>(wships.size()), &shipsBox, DT_CENTER | DT_SINGLELINE | DT_NOCLIP);
    }
}

// 画面（幅 w・高さ h）に出す視界円の和集合。呼び出し側が DeleteObject する。
// 領域の合成は重いので、画面に掛からない円と、別の円にすっぽり入る円は省く（見た目は変わらない）。
// 撃破エフェクト: 赤橙の「＋」→ 8 本の短い線 → 小さな点。大きさは画面上で一定で、旗艦は分隊の 2 倍。
void drawDestroyEffects(HDC dc, const App& app) {
    const COLORREF color = RGB(255, 90, 50);
    for (const DestroyEffect& fx : app.effects) {
        const DestroyPhase phase = destroyEffectPhase(fx.age, fx.flagship);
        if (phase == DestroyPhase::None) continue;
        const Vec2 s = worldToScreen(app.cam, fx.pos);
        const int x = roundi(s.x), y = roundi(s.y);
        const int r = fx.flagship ? 24 : (fx.tiny ? 8 : 12);  // 迎撃は分隊（12）より一回り小さい
        const int width = fx.flagship ? 6 : (fx.tiny ? 2 : 3);
        const int arm = r * 3 / 4, half = fx.flagship ? 2 : 1;  // 最初の「＋」は細く短い
        if (phase == DestroyPhase::Cross) {
            const RECT h = {x - arm, y - half, x + arm, y + half};
            const RECT v = {x - half, y - arm, x + half, y + arm};
            fillRectColor(dc, h, color);
            fillRectColor(dc, v, color);
            continue;
        }
        const bool dots = phase == DestroyPhase::Dots;
        const double inner = dots ? r * 1.2 : r * 0.45;
        const double outer = dots ? inner + 1.0 : r * 1.1;
        HPEN pen = CreatePen(PS_SOLID, dots ? width : std::max(2, width / 2 + 1), color);
        HGDIOBJ old = SelectObject(dc, pen);
        for (int i = 0; i < 8; ++i) {
            const double a = i * 3.14159265358979323846 / 4.0;
            MoveToEx(dc, x + roundi(std::cos(a) * inner), y + roundi(std::sin(a) * inner), nullptr);
            LineTo(dc, x + roundi(std::cos(a) * outer), y + roundi(std::sin(a) * outer));
        }
        SelectObject(dc, old);
        DeleteObject(pen);
        if (!dots) {
            const RECT center = {x - 2, y - 2, x + 3, y + 3};
            fillRectColor(dc, center, color);
        }
    }
}

HRGN createSightRegion(const App& app, int w, int h) {
    struct Disc {
        int x, y, r;
    };
    std::vector<Disc> discs;
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive || (f.team != app.humanTeam && !app.scan)) continue;
        const Vec2 s = worldToScreen(app.cam, f.pos);
        const Disc d = {roundi(s.x), roundi(s.y), roundi(app.battle.searchRadiusOf(f.id) * app.cam.zoom)};
        if (d.x + d.r < 0 || d.y + d.r < 0 || d.x - d.r > w || d.y - d.r > h) continue;
        discs.push_back(d);
    }
    HRGN sight = CreateRectRgn(0, 0, 0, 0);
    for (const Disc& d : discs) {
        const bool covered = std::any_of(discs.begin(), discs.end(), [&d](const Disc& o) {
            return std::hypot(static_cast<double>(d.x - o.x), static_cast<double>(d.y - o.y)) + d.r + 1 <= o.r;
        });
        if (covered) continue;
        HRGN e = CreateEllipticRgn(d.x - d.r, d.y - d.r, d.x + d.r + 1, d.y + d.r + 1);
        CombineRgn(sight, sight, e, RGN_OR);
        DeleteObject(e);
    }
    return sight;
}

// 背景色へ寄せた色（alpha 255 で元の色、0 で背景）。透かしの描画関数は使わず、色の混ぜ合わせで薄く見せる。
COLORREF fadedColor(COLORREF c, int alpha) {
    const COLORREF bg = RGB(16, 20, 28);
    const int a = std::max(0, std::min(255, alpha));
    auto mix = [a](int fg, int back) { return back + (fg - back) * a / 255; };
    return RGB(mix(GetRValue(c), GetRValue(bg)), mix(GetGValue(c), GetGValue(bg)), mix(GetBValue(c), GetBValue(bg)));
}

// MAP の左下のログ（開戦・終戦・轟沈・発見・チャット）。古い行が上、新しい行が下。チャットの入力欄が出ているときは、その上に過去ログも出す。
// リプレイの再生中、MAP の下端に出す進行バーと操作の案内（段階 155）。
void drawReplayBar(HDC dc, const App& app, const RECT& all) {
    const ReplayPlayer& rp = *app.replayPlayer;
    const RECT bar = replayBarRect(all.right, all.bottom);
    HBRUSH back = CreateSolidBrush(RGB(48, 56, 72));
    FillRect(dc, &bar, back);
    DeleteObject(back);
    const int total = std::max(1, rp.totalTicks());
    RECT done = bar;
    done.right = bar.left + static_cast<LONG>(static_cast<long long>(bar.right - bar.left) * std::min(rp.tick(), total) / total);
    HBRUSH fill = CreateSolidBrush(RGB(230, 200, 60));
    FillRect(dc, &done, fill);
    DeleteObject(fill);
    SelectObject(dc, app.font);
    static const wchar_t* const kViews[3] = {L"自分の視界", L"相手の視界", L"全体"};
    const std::wstring line = widen(elapsedText(rp.tick() / kTicksPerSec)) + L" / " + widen(elapsedText(total / kTicksPerSec)) + L"   ×" +
                              std::to_wstring(app.replaySpeed) + (app.paused ? L"   一時停止" : L"") + L"   " + kViews[app.replayView % 3];
    text(dc, bar.left, bar.bottom + 2, line, kWhite);
    SelectObject(dc, app.smallFont);
    text(dc, bar.left, bar.top - 16, L"Space 再生/停止   1〜4 速度(×1 ×2 ×4 ×8)   J・L 10秒戻る/進む   V 視界   バーをクリックで移動   Esc 終了", RGB(200, 200, 200));
    SelectObject(dc, app.font);
    if (rp.mismatchTick() >= 0) {
        RECT warn = {110, 4, all.right - 8, 22};
        textCentered(dc, warn, L"再現できていません（これ以降は、実際の対戦と違う可能性があります）", RGB(255, 100, 100));
    }
}

void drawBattleLog(HDC dc, const App& app, const RECT& all) {
    const int now = app.battle.tickCount();
    const bool typing = app.chatOpen;  // 入力ウィンドウを開いている間は、過去のログもまとめて出す
    const std::vector<LogLine> lines = typing ? app.log.recent(12) : app.log.visible(now);
    if (lines.empty()) return;
    SelectObject(dc, app.font);
    const int lineH = 18;
    const int bottom = all.bottom - 8;
    int y = bottom - lineH * static_cast<int>(lines.size());
    for (const LogLine& line : lines) {
        COLORREF base = kWhite;
        switch (line.kind) {
            case LogKind::System: base = kYellow; break;
            case LogKind::Sink: base = RGB(255, 100, 100); break;
            case LogKind::Discover: base = kWhite; break;
            case LogKind::Chat: base = RGB(120, 255, 120); break;
            case LogKind::ChatPeer: base = RGB(255, 70, 70); break;  // 相手（敵）のチャットは赤
        }
        const int alpha = typing ? std::max(170, LogBoard::alphaOf(line, now)) : LogBoard::alphaOf(line, now);
        const std::wstring w = widen(line.text);
        text(dc, 9, y + 1, w, RGB(0, 0, 0));  // 影
        text(dc, 8, y, w, fadedColor(base, alpha));
        y += lineH;
    }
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

    // 視界円の和集合（味方の生きている全艦隊の索敵半径。isVisible と同じ半径。scan 中は敵の視界円も加える）
    HRGN sight = createSightRegion(app, all.right, all.bottom);

    // グリッド（ワールド座標で 200 ごと。マップの範囲の中だけ）
    auto drawGrid = [&](COLORREF color) {
        HPEN grid = CreatePen(PS_SOLID, 1, color);
        HGDIOBJ oldGrid = SelectObject(dc, grid);
        for (double gx = 0.0; gx <= app.cam.mapW; gx += kGridStep) {
            Vec2 a = worldToScreen(app.cam, Vec2{gx, 0.0});
            Vec2 b = worldToScreen(app.cam, Vec2{gx, app.cam.mapH});
            MoveToEx(dc, roundi(a.x), roundi(a.y), nullptr);
            LineTo(dc, roundi(b.x), roundi(b.y));
        }
        for (double gy = 0.0; gy <= app.cam.mapH; gy += kGridStep) {
            Vec2 a = worldToScreen(app.cam, Vec2{0.0, gy});
            Vec2 b = worldToScreen(app.cam, Vec2{app.cam.mapW, gy});
            MoveToEx(dc, roundi(a.x), roundi(a.y), nullptr);
            LineTo(dc, roundi(b.x), roundi(b.y));
        }
        SelectObject(dc, oldGrid);
        DeleteObject(grid);
    };
    drawGrid(kGridCyan);
    {
        // 視界の内側だけ、背景とグリッドを明るく描き直す（クリップ領域はデバイス座標なので、描画原点の分だけ動かす）
        int clipSaved = SaveDC(dc);
        OffsetRgn(sight, m.left, m.top);
        ExtSelectClipRgn(dc, sight, RGN_AND);  // 既存のマップ矩形のクリップとの共通部分
        HBRUSH lit = CreateSolidBrush(kBgLit);
        FillRect(dc, &all, lit);
        DeleteObject(lit);
        drawGrid(kGridLit);
        RestoreDC(dc, clipSaved);
    }

    // 縦横 4 等分の太い線（ミニマップと同じ区切り。細かい 1 マスの線と見分ける）
    {
        const QuarterLines q = quarterLines(Vec2{app.cam.mapW, app.cam.mapH});
        HPEN thick = CreatePen(PS_SOLID, 1, kGridQuarter);
        HGDIOBJ oldThick = SelectObject(dc, thick);
        for (int i = 0; i < 3; ++i) {
            Vec2 a = worldToScreen(app.cam, Vec2{q.x[i], 0.0});
            Vec2 b = worldToScreen(app.cam, Vec2{q.x[i], app.cam.mapH});
            MoveToEx(dc, roundi(a.x), roundi(a.y), nullptr);
            LineTo(dc, roundi(b.x), roundi(b.y));
            a = worldToScreen(app.cam, Vec2{0.0, q.y[i]});
            b = worldToScreen(app.cam, Vec2{app.cam.mapW, q.y[i]});
            MoveToEx(dc, roundi(a.x), roundi(a.y), nullptr);
            LineTo(dc, roundi(b.x), roundi(b.y));
        }
        SelectObject(dc, oldThick);
        DeleteObject(thick);
    }

    // マップの外枠
    Vec2 tl = worldToScreen(app.cam, Vec2{0.0, 0.0});
    Vec2 br = worldToScreen(app.cam, Vec2{app.cam.mapW, app.cam.mapH});
    RECT edge;
    edge.left = roundi(tl.x);
    edge.top = roundi(tl.y);
    edge.right = roundi(br.x);
    edge.bottom = roundi(br.y);
    frameRect(dc, edge, kGray, 1);

    if (app.scan) {
        // チート scan: 敵の各艦隊の視界円（赤系の細い実線）
        HPEN sightPen = CreatePen(PS_SOLID, 1, kEnemySight);
        HGDIOBJ oldSightPen = SelectObject(dc, sightPen);
        HGDIOBJ oldSightBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        for (const Fleet& f : app.battle.fleets()) {
            if (!f.alive || f.team == app.humanTeam) continue;
            Vec2 s = worldToScreen(app.cam, f.pos);
            circle(dc, roundi(s.x), roundi(s.y), roundi(app.battle.searchRadiusOf(f.id) * app.cam.zoom));
        }
        SelectObject(dc, oldSightBrush);
        SelectObject(dc, oldSightPen);
        DeleteObject(sightPen);
    }
    // 射程円・艦隊円を出す艦隊は 1 つだけ（操作中の艦隊。分隊なら親の艦隊）
    const int rangeFleetId = parentFleetId(app.battle, app.selected);
    const TeamNames names = teamNamesOf(app);
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive) continue;
        if (f.team == app.humanTeam) {
            const bool ownSquad = f.player == kHumanPlayer && !isFlagship(f.index);
            drawFleet(dc, app.cam, f, f.id == app.selected, inGroup(app, f.id), false, f.player == kHumanPlayer, false,
                      f.id == rangeFleetId, app.showSquadLines || !ownSquad, app.battle.tune(), app.smallFont, app.font, names);
        } else if (app.scan || app.battle.isVisible(app.humanTeam, f.id)) {
            drawFleet(dc, app.cam, f, false, false, true, false, std::find(app.lockIds.begin(), app.lockIds.end(), f.id) != app.lockIds.end(), false, false, app.battle.tune(), app.smallFont, app.font, names);
        }
    }
    // レーザー（射手から目標へ引く線）。味方は緑、敵は赤。敵味方の線が重なっているところは黄色 1 本。敵の線は味方の視界の中を通る部分だけを描く
    // （射手が見えていなくても、撃たれている向きは分かる）。
    HPEN beamGreen = CreatePen(PS_SOLID, 2, kAllyGreen);
    HPEN beamRed = CreatePen(PS_SOLID, 2, kRed);
    HPEN beamYellow = CreatePen(PS_SOLID, 2, kYellow);
    HGDIOBJ oldBeamPen = SelectObject(dc, beamGreen);
    const int fleetCount = static_cast<int>(app.battle.fleets().size());
    std::vector<Segment> lines;
    std::vector<int> teams;
    for (const Fleet& f : app.battle.fleets()) {
        if (!f.alive || f.beamTarget < 0 || f.beamTarget >= fleetCount) continue;
        const Fleet& t = app.battle.fleets()[static_cast<size_t>(f.beamTarget)];
        // レーザーは旗艦が敵の旗艦を撃つ線だけ（生きているもの同士）
        if (!t.alive || t.team == f.team || !isFlagship(f.index) || !isFlagship(t.index)) continue;
        lines.push_back(Segment{worldToScreen(app.cam, f.pos), worldToScreen(app.cam, t.pos)});
        teams.push_back(f.team);
    }
    const std::vector<char> overlapping = overlappingOpposingBeams(lines, teams, 4.0);
    for (size_t i = 0; i < lines.size(); ++i) {
        const int clipSaved = SaveDC(dc);
        if (teams[i] != app.humanTeam) ExtSelectClipRgn(dc, sight, RGN_AND);  // sight は上でデバイス座標に直してある
        SelectObject(dc, overlapping[i] ? beamYellow : (teams[i] == app.humanTeam ? beamGreen : beamRed));
        MoveToEx(dc, roundi(lines[i].a.x), roundi(lines[i].a.y), nullptr);
        LineTo(dc, roundi(lines[i].b.x), roundi(lines[i].b.y));
        RestoreDC(dc, clipSaved);
    }
    DeleteObject(sight);
    // TORPID はレーザーの線に隠れないよう、後から描く
    for (const Missile& ms : app.battle.missiles()) {
        if (!ms.alive) continue;
        // 敵のミサイルは味方の視界内にあるときだけ描く
        if (ms.team != app.humanTeam && !app.scan && !app.battle.isPointVisible(app.humanTeam, ms.pos)) continue;
        Vec2 s = worldToScreen(app.cam, ms.pos);
        int x = roundi(s.x);
        int y = roundi(s.y);
        HBRUSH b = CreateSolidBrush(ms.team == app.humanTeam ? RGB(150, 255, 170) : RGB(255, 160, 160));
        RECT dot;
        dot.left = x - 2;
        dot.top = y - 2;
        dot.right = x + 2;
        dot.bottom = y + 2;
        FillRect(dc, &dot, b);
        DeleteObject(b);
    }
    SelectObject(dc, oldBeamPen);
    drawDestroyEffects(dc, app);
    DeleteObject(beamGreen);
    DeleteObject(beamYellow);
    DeleteObject(beamRed);

    // 見失った敵の位置に「？」
    SelectObject(dc, app.font);
    for (const LostMark& mark : app.battle.lostMarks()) {
        const Vec2 s = worldToScreen(app.cam, mark.pos);
        const RECT r = {roundi(s.x) - 8, roundi(s.y) - 8, roundi(s.x) + 8, roundi(s.y) + 8};
        textCentered(dc, r, L"？", kLostMark);
    }

    // 艦隊のラベル描画で選ばれたままのフォントが文字の太さを変えないよう、通常のフォントへ戻す
    SelectObject(dc, app.font);

    // 左上の情報 4 行（ズーム・経過/残り・発艦数・TORPID の残り回数）
    if (app.selected >= 0) {
        const Fleet& sel = app.battle.fleets()[static_cast<size_t>(app.selected)];
        const SlotCounts slots = slotCounts(app.battle, app.selected);  // 発艦中（艦隊 + 分隊）と、発艦可能（撃破の直後で戻っていない枠は含まない）
        const std::wstring zoomText = widen(zoomLabel(app.cam.zoom));
        text(dc, 8, 6, zoomText, kWhite);
        if (isFlagship(sel.index)) {  // 艦隊を操縦中は、艦隊が画面に映っていなくても分かるように、ズームの右に「＊」
            SIZE zs = {0, 0};
            GetTextExtentPoint32W(dc, zoomText.c_str(), static_cast<int>(zoomText.size()), &zs);
            text(dc, 8 + zs.cx + 4, 6, L"＊", kWhite);
        }
        text(dc, 8, 24, widen(elapsedText(app.battle.elapsedSeconds())) + L"/" + widen(elapsedText(app.battle.remainingSeconds())), app.battle.remainingSeconds() <= 60 ? kYellow : kWhite);  // 制限時間 10 分。残り 1 分から黄色
        text(dc, 8, 42, std::to_wstring(slots.deployed) + L"/" + std::to_wstring(kMaxFleets) + L"(" + std::to_wstring(slots.deployed + slots.available) + L")", kWhite);  // 発艦中/20(発艦中+発艦可能)。20 と () はいつも出す
        const int parentId = parentFleetId(app.battle, app.selected);  // 分隊を操作中は親の艦隊の残り
        if (parentId >= 0)
            text(dc, 8, 60, L"TORPID " + std::to_wstring(app.battle.fleets()[static_cast<size_t>(parentId)].torpidLeft), kWhite);  // TORPID の残り発動回数
    }
    // 視点固定・SCAN・warp の今の状態だけを、左上の情報（4 行）の下に黄色で出す（「長門」の文字は出さない）
    int stateY = 78;
    if (app.lockMain) { text(dc, 8, stateY, L"視点固定", kYellow); stateY += 18; }
    if (laserLocked(app.laserOn, parentFleetId(app.battle, app.selected))) { text(dc, 8, stateY, L"レーザー固定", kYellow); stateY += 18; }
    if (app.online && app.online->link && app.online->link->idleMs() > 500) { text(dc, 8, stateY, L"通信待ち", kYellow); stateY += 18; }  // ONLINE で、最後に相手から何かが届いて 0.5 秒以上たったとき
    if (app.scan) { text(dc, 8, stateY, L"SCAN", kYellow); stateY += 18; }
    if (app.warpPending) { text(dc, 8, stateY, L"warp", kYellow); stateY += 18; }

    if (app.replayPlayer) {
        RECT logArea = all;
        logArea.bottom -= 44;  // 進行バーと案内の上にログを出す
        drawBattleLog(dc, app, logArea);
        drawReplayBar(dc, app, all);
    } else {
        drawBattleLog(dc, app, all);
    }

    // 終戦の表示は、終戦のウィンドウ（dialogs.cpp の showEndDialog）だけで行う。MAP 上には、勝敗の文字を出さない
    if (app.battle.winner() == -1 && app.paused) {
        SelectObject(dc, app.bigFont);
        RECT center = all;
        textCentered(dc, center, L"PAUSE", kYellow);
        SelectObject(dc, app.font);
    }
    RestoreDC(dc, saved);
}

void drawMapFrame(HDC dc, const App& app, const Layout& lay) {
    drawPanelBackground(dc, lay.mapFrame);
    drawTitleBar(dc, lay.mapFrame, L"MAP", app.panelFont);
}

// 配置は、ユーザーが作った方眼の完成図（横 5 : 縦 2。1568x612。STATUS は字間を広げ、ラベルは DEFENSIVE / OFFENSIVE）の比率で置く。x は枠の幅、y は枠の高さに対する割合。
// 窓の飾り（帯・右の四角）は他のパネルと同じ。帯の左に軍隊名・右寄りに艦隊名、黄色の STATUS、SHIPS LEFT の行、
// SPEED と DEFENSIVE、OFFENSIVE の行（ラベルは「POWER」なし）。
void drawStatus(HDC dc, const App& app, const Layout& lay) {
    const RECT& r = lay.status;
    drawPanelBackground(dc, r);
    drawTitleBar(dc, r, L"", app.panelFont);
    if (app.selected < 0) return;
    const Fleet& sel = app.battle.fleets()[static_cast<size_t>(app.selected)];
    // 分隊の操作中は親の艦隊の値を出す（親がいなければ分隊のまま）
    const int parentId = parentFleetId(app.battle, app.selected);
    const Fleet& f = parentId >= 0 ? app.battle.fleets()[static_cast<size_t>(parentId)] : sel;
    const int W = r.right - r.left, H = r.bottom - r.top;
    auto X = [&](double ratio) { return r.left + static_cast<int>(W * ratio + 0.5); };
    auto Y = [&](double ratio) { return r.top + static_cast<int>(H * ratio + 0.5); };
    auto put = [&](const std::wstring& str, int x0, int x1, double centerY, int height, UINT align) {
        const int top = Y(centerY) - height / 2;
        RECT box = {x0, top, x1, top + height};
        DrawTextW(dc, str.c_str(), static_cast<int>(str.size()), &box, align | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    };

    SelectObject(dc, app.panelFont);
    SetTextColor(dc, kBarText);
    // 軍隊名は自分の艦隊（とその分隊）のときだけ。ほかの味方の艦隊は、その艦隊の名前だけ出す。未入力なら何も出ない
    const TeamNames names = teamNamesOf(app);
    const std::wstring army = widen(armyNameOf(f, names));
    // 軍隊名・艦隊名は、ほかのパネルの帯の題字と同じ位置・フォント・色（帯は枠の上から 4〜22px）
    const int barCenterY = r.top + 13;
    auto putBar = [&](const std::wstring& str, int x0, int x1) {
        RECT box = {x0, barCenterY - 9, x1, barCenterY + 9};
        DrawTextW(dc, str.c_str(), static_cast<int>(str.size()), &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    };
    putBar(army, X(0.051), X(0.50));
    putBar(widen(conditionFleetName(f, names)), army.empty() ? X(0.051) : X(0.515), r.right - 34);

    // 完成図（1568x612）の比率。STATUS は黄色、行の中心は 0.49 / 0.67 / 0.85。文字は左揃え、数字は図の位置。
    SelectObject(dc, app.statusFont);
    SetTextColor(dc, kStatusYellow);
    {  // 「STATUS」は、枠の左端 0.051〜0.335 の幅に字間を広げて置く（図の指定）
        const std::wstring title = L"STATUS";
        const int n = static_cast<int>(title.size());
        std::vector<int> cw(static_cast<size_t>(n));
        int sum = 0;
        for (int i = 0; i < n; ++i) {
            SIZE size = {};
            GetTextExtentPoint32W(dc, &title[static_cast<size_t>(i)], 1, &size);
            cw[static_cast<size_t>(i)] = static_cast<int>(size.cx);
            sum += cw[static_cast<size_t>(i)];
        }
        const int x0 = X(0.051), x1 = X(0.335);
        const double gap = std::max(0.0, static_cast<double>(x1 - x0 - sum) / (n - 1));
        double x = x0;
        for (int i = 0; i < n; ++i) {
            put(title.substr(static_cast<size_t>(i), 1), static_cast<int>(x + 0.5), static_cast<int>(x + 0.5) + cw[static_cast<size_t>(i)] + 2,
                0.299, app.statusFontH + 2, DT_LEFT);
            x += cw[static_cast<size_t>(i)] + gap;
        }
    }

    SelectObject(dc, app.statusTextFont);
    SetTextColor(dc, kWhite);
    const StatusAllocation& a = app.config.allocation[f.team];
    const int rowH = app.statusTextH + 2;
    put(L"SHIPS LEFT", X(0.051), X(0.35), 0.49, rowH, DT_LEFT);
    put(std::to_wstring(f.ships), X(0.40), X(0.647), 0.49, rowH, DT_RIGHT);
    put(L"/", X(0.690), X(0.770), 0.49, rowH, DT_CENTER);
    put(std::to_wstring(kFleetShips), X(0.80), X(0.953), 0.49, rowH, DT_RIGHT);
    put(L"SPEED", X(0.051), X(0.25), 0.67, rowH, DT_LEFT);
    put(std::to_wstring(a.speed), X(0.252), X(0.40), 0.67, rowH, DT_LEFT);
    put(L"DEFENSIVE", X(0.504), X(0.82), 0.67, rowH, DT_LEFT);
    put(std::to_wstring(a.defense), X(0.829), X(0.97), 0.67, rowH, DT_LEFT);
    put(L"OFFENSIVE", X(0.051), X(0.37), 0.85, rowH, DT_LEFT);
    put(std::to_wstring(a.attack), X(0.379), X(0.55), 0.85, rowH, DT_LEFT);
}

void drawCondition(HDC dc, const App& app, const Layout& lay) {
    drawPanelBackground(dc, lay.condition);
    drawTitleBar(dc, lay.condition, L"CONDITION OF YOUR SIDE", app.panelFont);
    const std::vector<int> ids = conditionIds(app.battle, app.selected, app.lockIds);
    // 味方にほかのプレイヤーの旗艦がいなければ（1v1）、何も出さない
    if (app.selected < 0 || !hasAllyFlagships(app.battle, app.selected)) return;
    // 文字の大きさは、4 行がちょうど枠に収まる行の高さから決める
    const RECT first = conditionRowRect(lay, 0);
    const int fontH = static_cast<int>(first.bottom - first.top) * 2 / 3;
    HFONT font = CreateFontW(fontH, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Meiryo UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    for (int row = 0; row < static_cast<int>(ids.size()); ++row) {
        const Fleet& f = app.battle.fleets()[static_cast<size_t>(ids[static_cast<size_t>(row)])];
        const RECT r = conditionRowRect(lay, row);
        // オレンジの矢印 ＋ 艦隊名（入りきらなければ「…」で省略）＋ 隻数（右寄せ）。轟沈した艦隊は灰色で、隻数の代わりに「轟沈」
        const COLORREF sunk = RGB(110, 110, 110);
        drawMarker(dc, r.left + 4, (r.top + r.bottom) / 2, 5, f.alive ? kOrange : sunk);
        const std::wstring n = f.alive ? std::to_wstring(f.ships) : std::wstring(L"轟沈");
        SIZE numSize = {0, 0};
        GetTextExtentPoint32W(dc, n.c_str(), static_cast<int>(n.size()), &numSize);
        SetTextColor(dc, f.alive ? kWhite : sunk);
        RECT nr = r;
        nr.right -= 2;
        DrawTextW(dc, n.c_str(), static_cast<int>(n.size()), &nr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
        const std::wstring name = widen(conditionFleetName(f, teamNamesOf(app)));
        RECT tr = r;
        tr.left += 18;
        tr.right = nr.right - numSize.cx - 6;
        DrawTextW(dc, name.c_str(), static_cast<int>(name.size()), &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (f.alive && inGroup(app, f.id)) frameRect(dc, r, kYellow, 1);
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
}

void drawCommand(HDC dc, const App& app, const Layout& lay) {
    drawPanelBackground(dc, lay.command);
    drawTitleBar(dc, lay.command, L"COMMAND", app.panelFont);
    HFONT f = app.panelFont;
    drawSectionHeader(dc, lay.attackHeader, L"ATTACK", app.headerFont);
    // 分隊の操作中は、ボタンの状態も親の艦隊のものを出す
    const int parentId = parentFleetId(app.battle, app.selected);
    const bool laserLit = parentId >= 0 && weaponOn(app.laserOn, parentId);
    drawAngledButton(dc, lay.laserButton, L"LASER", app.pressedButton == 0, f, laserLit);
    const int torpidLeft = parentId < 0 ? 0 : app.battle.fleets()[static_cast<size_t>(parentId)].torpidLeft;
    const bool missileReady = parentId < 0 || torpidLeft > 0;  // 発動回数が尽きたら無効の見た目（段階 134）
    drawAngledButton(dc, lay.torpidButton, L"TORPID",  // 残り回数は MAP 左上の情報だけに出す（COMMAND には出さない）
                      app.pressedButton == 1, f, false, missileReady);
    drawSectionHeader(dc, lay.scoutHeader, L"SCOUT", app.headerFont);
    drawAngledButton(dc, lay.deployButton, L"DEPLOY", app.pressedButton == 2, f);
    drawAngledButton(dc, lay.changeButton, L"CHANGE", app.pressedButton == 3, f);
    drawSectionHeader(dc, lay.moveHeader, L"MOVE", app.headerFont);
    drawSubLabel(dc, lay.speedLabelX, lay.speedLabelY, 18, L"SPEED", f);

    int current = -1;
    if (parentId >= 0) current = app.battle.fleets()[static_cast<size_t>(parentId)].speedLevel;
    for (int i = 0; i <= kMaxSpeed; ++i) {
        drawSpeedKey(dc, lay.speedButton[i], std::to_wstring(i), i == current, f);
    }

    drawSubLabel(dc, lay.wayLabel.left, lay.wayLabel.top, lay.wayLabel.bottom - lay.wayLabel.top, L"WAY", f);
    for (int i = 0; i < 4; ++i) drawPadKey(dc, lay.wayButton[i], i, app.wayHeld == i);
}

void drawLocation(HDC dc, const App& app, const Layout& lay) {
    drawPanelBackground(dc, lay.location);
    drawTitleBar(dc, lay.location, L"LOCATION", app.panelFont);
    const RECT& m = lay.minimap;
    int mw = static_cast<int>(m.right - m.left);
    int mh = static_cast<int>(m.bottom - m.top);
    fillRectColor(dc, m, kMiniBg);
    // 走査線（1 行おき）
    {
        HPEN scan = CreatePen(PS_SOLID, 1, kMiniScan);
        HGDIOBJ oldScan = SelectObject(dc, scan);
        for (int y = m.top + 1; y < m.bottom; y += 2) {
            MoveToEx(dc, m.left, y, nullptr);
            LineTo(dc, m.right, y);
        }
        SelectObject(dc, oldScan);
        DeleteObject(scan);
    }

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
        if (f.team != app.humanTeam && !app.scan && !app.battle.isVisible(app.humanTeam, f.id)) continue;
        Vec2 p = worldToMinimap(f.pos, mw, mh, Vec2{app.cam.mapW, app.cam.mapH}, app.cam.flipped);
        int x = m.left + roundi(p.x);
        int y = m.top + roundi(p.y);
        COLORREF col = f.team == app.humanTeam ? kAllyGreen : kRed;
        HPEN pen = CreatePen(PS_SOLID, 1, f.id == app.selected ? kWhite : col);  // 操作中の艦は白い縁
        HBRUSH b = CreateSolidBrush(col);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, b);
        if (isFlagship(f.index)) {
            const double pi = 3.14159265358979323846;
            cone(dc, x, y, 4, f.team == app.humanTeam ? -pi / 2 : pi / 2);  // ミニマップでは向きに関係なく、味方は上向き・敵は下向き固定
        } else {
            circle(dc, x, y, 2);  // 分隊は点
        }
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
        DeleteObject(b);
    }

    // 画面範囲
    Vec2 a = worldToMinimap(screenToWorld(app.cam, Vec2{0.0, 0.0}), mw, mh, Vec2{app.cam.mapW, app.cam.mapH}, app.cam.flipped);
    Vec2 z = worldToMinimap(screenToWorld(app.cam, Vec2{static_cast<double>(app.cam.viewW), static_cast<double>(app.cam.viewH)}), mw, mh,
                           Vec2{app.cam.mapW, app.cam.mapH}, app.cam.flipped);
    if (a.x > z.x) std::swap(a.x, z.x);  // 画面を回しているときは、画面の左上の点がミニマップの右下側に写るので、大小を取り直す
    if (a.y > z.y) std::swap(a.y, z.y);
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

    drawMapFrame(dc, app, lay);
    drawMap(dc, app, lay);
    drawStatus(dc, app, lay);
    drawCondition(dc, app, lay);
    drawCommand(dc, app, lay);
    drawLocation(dc, app, lay);
    SelectObject(dc, oldFont);
}

}  // namespace win
}  // namespace tdos
