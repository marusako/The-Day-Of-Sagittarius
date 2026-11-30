#include "core/view.h"

#include <algorithm>
#include <cmath>

namespace tdos {

Vec2 worldToScreen(const Camera& cam, Vec2 w) {
    return Vec2{(w.x - cam.center.x) * cam.zoom + cam.viewW / 2.0,
                (w.y - cam.center.y) * cam.zoom + cam.viewH / 2.0};
}

Vec2 screenToWorld(const Camera& cam, Vec2 s) {
    return Vec2{(s.x - cam.viewW / 2.0) / cam.zoom + cam.center.x,
                (s.y - cam.viewH / 2.0) / cam.zoom + cam.center.y};
}

static Vec2 clampToMap(Vec2 p) {
    return Vec2{std::min(std::max(p.x, 0.0), kMapWidth), std::min(std::max(p.y, 0.0), kMapHeight)};
}

void centerCamera(Camera& cam, Vec2 target) { cam.center = clampToMap(target); }

void panCamera(Camera& cam, double dxPixels, double dyPixels) {
    cam.center = clampToMap(Vec2{cam.center.x + dxPixels / cam.zoom, cam.center.y + dyPixels / cam.zoom});
}

static int pickFleetImpl(const Battle& b, int team, int player, const Camera& cam, Vec2 screenPos,
                         double radiusPx) {
    int best = -1;
    double bestDist = 0.0;
    for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team != team) continue;
        if (player > 0 && f.player != player) continue;
        Vec2 s = worldToScreen(cam, f.pos);
        double dx = s.x - screenPos.x;
        double dy = s.y - screenPos.y;
        double d = std::sqrt(dx * dx + dy * dy);
        if (d > radiusPx) continue;
        if (best == -1 || d < bestDist) {
            best = f.id;
            bestDist = d;
        }
    }
    return best;
}

int pickFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx) {
    return pickFleetImpl(b, team, 0, cam, screenPos, radiusPx);
}

int pickPlayerFleet(const Battle& b, int team, int player, const Camera& cam, Vec2 screenPos,
                    double radiusPx) {
    return pickFleetImpl(b, team, player, cam, screenPos, radiusPx);
}

Vec2 worldToMinimap(Vec2 w, int mmW, int mmH) {
    return Vec2{w.x / kMapWidth * mmW, w.y / kMapHeight * mmH};
}

Vec2 minimapToWorld(Vec2 m, int mmW, int mmH) {
    Vec2 w{m.x / mmW * kMapWidth, m.y / mmH * kMapHeight};
    return clampToMap(w);
}

bool orderTorpid(Battle& b, int fleetId) {
    int target = b.nearestVisibleEnemy(fleetId);
    if (target < 0) return false;
    return b.fireMissile(fleetId, target);
}

int nextFleetId(const Battle& b, int team, int currentId) {
    const std::vector<Fleet>& fs = b.fleets();
    int first = -1;
    int next = -1;
    bool currentValid = false;
    for (const Fleet& f : fs) {
        if (!f.alive || f.team != team) continue;
        if (first == -1) first = f.id;
        if (f.id == currentId) currentValid = true;
        if (next == -1 && f.id > currentId) next = f.id;
    }
    if (first == -1) return -1;
    if (!currentValid) return first;
    return next == -1 ? first : next;
}

int nextPlayerFleetId(const Battle& b, int team, int player, int currentId) {
    int first = -1;
    int next = -1;
    bool currentValid = false;
    for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team != team || f.player != player) continue;
        if (first == -1) first = f.id;
        if (f.id == currentId) currentValid = true;
        if (next == -1 && f.id > currentId) next = f.id;
    }
    if (first == -1) return -1;
    if (!currentValid) return first;
    return next == -1 ? first : next;
}

int orderAllDestination(Battle& b, int team, int player, Vec2 dest) {
    int n = 0;
    for (size_t i = 0; i < b.fleets().size(); ++i) {
        const Fleet& f = b.fleets()[i];
        if (f.alive && f.team == team && f.player == player && b.setDestination(f.id, dest)) ++n;
    }
    return n;
}

int orderAllSpeed(Battle& b, int team, int player, int level) {
    int n = 0;
    for (size_t i = 0; i < b.fleets().size(); ++i) {
        const Fleet& f = b.fleets()[i];
        if (f.alive && f.team == team && f.player == player && b.setSpeed(f.id, level)) ++n;
    }
    return n;
}

int orderAllTorpid(Battle& b, int team, int player) {
    int n = 0;
    for (size_t i = 0; i < b.fleets().size(); ++i) {
        const Fleet& f = b.fleets()[i];
        if (f.alive && f.team == team && f.player == player && orderTorpid(b, f.id)) ++n;
    }
    return n;
}

std::string elapsedText(int seconds) {
    if (seconds < 0) seconds = 0;
    int m = seconds / 60;
    int s = seconds % 60;
    std::string r = m < 10 ? "0" : "";
    r += std::to_string(m);
    r += ':';
    if (s < 10) r += '0';
    r += std::to_string(s);
    return r;
}

std::string fleetName(const Fleet& f) {
    std::string r = f.team == 0 ? "味方第" : "敵第";
    r += std::to_string(f.player) + "艦隊";
    if (f.index >= 2) r += "・分隊" + std::to_string(f.index - 1);
    return r;
}

std::string statusLine(const Fleet& f) {
    return fleetLabel(f.player, f.index) + " " + fleetName(f) + " / 残り " + std::to_string(f.ships) +
           " 隻 / 速度 " + std::to_string(f.speedLevel) + " / ミサイル 誘導 / 残弾 " +
           std::to_string(f.missiles);
}

std::string conditionRow(const Fleet& f) {
    return fleetLabel(f.player, f.index) + " " + std::to_string(f.ships) + " 隻";
}

}  // namespace tdos
