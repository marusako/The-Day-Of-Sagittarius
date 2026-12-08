#include "core/view.h"

#include <algorithm>
#include <cmath>

namespace tdos {

double screenHeading(const Camera& cam, double heading) { return cam.flipped ? heading + 3.14159265358979323846 : heading; }

Vec2 worldToScreen(const Camera& cam, Vec2 w) {
    const double s = cam.flipped ? -1.0 : 1.0;
    return Vec2{s * (w.x - cam.center.x) * cam.zoom + cam.viewW / 2.0,
                s * (w.y - cam.center.y) * cam.zoom + cam.viewH / 2.0};
}

Vec2 screenToWorld(const Camera& cam, Vec2 s) {
    const double f = cam.flipped ? -1.0 : 1.0;
    return Vec2{f * (s.x - cam.viewW / 2.0) / cam.zoom + cam.center.x,
                f * (s.y - cam.viewH / 2.0) / cam.zoom + cam.center.y};
}

// 画面がマップ内に収まる範囲へ center を寄せる。収まらない軸はマップ中央に固定。
static Vec2 clampCenter(const Camera& cam, double zoom, Vec2 c) {
    auto axis = [](double v, double view, double zoom, double mapSize) {
        double lo = view / 2.0 / zoom;
        double hi = mapSize - lo;
        if (lo > hi) return mapSize / 2.0;
        return std::min(std::max(v, lo), hi);
    };
    return Vec2{axis(c.x, cam.viewW, zoom, cam.mapW), axis(c.y, cam.viewH, zoom, cam.mapH)};
}

static Vec2 clampToMap(Vec2 p, Vec2 mapSize) {
    return Vec2{std::min(std::max(p.x, 0.0), mapSize.x), std::min(std::max(p.y, 0.0), mapSize.y)};
}

void centerCamera(Camera& cam, Vec2 target) { cam.center = clampCenter(cam, cam.zoom, target); }

void panCamera(Camera& cam, double dxPixels, double dyPixels) {
    const double f = cam.flipped ? -1.0 : 1.0;
    cam.center = clampCenter(cam, cam.zoom,
                             Vec2{cam.center.x + f * dxPixels / cam.zoom, cam.center.y + f * dyPixels / cam.zoom});
}

void zoomCamera(Camera& cam, int steps, Vec2 anchorScreen) {
    if (steps == 0) return;
    double notches = std::round(cam.zoom / kZoomStep) + steps;
    notches = std::min(std::max(notches, std::round(kZoomMin / kZoomStep)), std::round(kZoomMax / kZoomStep));
    double newZoom = notches * kZoomStep;
    if (newZoom == cam.zoom) return;
    Vec2 w = screenToWorld(cam, anchorScreen);
    cam.zoom = newZoom;
    const double f = cam.flipped ? -1.0 : 1.0;
    cam.center = clampCenter(cam, newZoom, Vec2{w.x - f * (anchorScreen.x - cam.viewW / 2.0) / newZoom,
                                                w.y - f * (anchorScreen.y - cam.viewH / 2.0) / newZoom});
}

std::string zoomLabel(double zoom) {
    const long hundredths = std::lround(zoom / kDefaultZoom * 2.0) * 50;  // 0.5 刻み
    std::string s = "\xC3\x97" + std::to_string(hundredths / 100) + "." + std::to_string(hundredths / 10 % 10);  // "×1.0"
    if (hundredths % 10 != 0) s += std::to_string(hundredths % 10);  // "×0.75"
    return s;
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

Vec2 worldToMinimap(Vec2 w, int mmW, int mmH, Vec2 mapSize, bool flipped) {
    Vec2 m{w.x / mapSize.x * mmW, w.y / mapSize.y * mmH};
    if (flipped) m = Vec2{mmW - m.x, mmH - m.y};
    return m;
}

Vec2 minimapToWorld(Vec2 m, int mmW, int mmH, Vec2 mapSize, bool flipped) {
    if (flipped) m = Vec2{mmW - m.x, mmH - m.y};
    Vec2 w{m.x / mmW * mapSize.x, m.y / mmH * mapSize.y};
    return clampToMap(w, mapSize);
}

namespace {
// shooter から見て撃てる目標のうち最寄りの id。squad=true は分隊（ミサイル）、false は旗艦（レーザー）。
// locked が空でなければ、まずロック済みの中から選び、無ければ見える敵全体から選ぶ。無ければ -1。
int pickWeaponTarget(const Battle& b, int fleetId, const std::vector<int>& locked, bool squad, double range) {
    const std::vector<Fleet>& fs = b.fleets();
    if (fleetId < 0 || fleetId >= static_cast<int>(fs.size()) || !fs[static_cast<size_t>(fleetId)].alive) return -1;
    const Fleet& me = fs[static_cast<size_t>(fleetId)];
    auto usable = [&](const Fleet& e) {
        if (!e.alive || e.team == me.team || (e.index >= 2) != squad || !b.isVisible(me.team, e.id)) return false;
        return std::hypot(me.pos.x - e.pos.x, me.pos.y - e.pos.y) <= range;
    };
    auto nearest = [&](const std::vector<int>* only) {
        int best = -1;
        double bestDist = 0.0;
        for (const Fleet& e : fs) {
            if (!usable(e)) continue;
            if (only != nullptr && std::find(only->begin(), only->end(), e.id) == only->end()) continue;
            double d = std::hypot(me.pos.x - e.pos.x, me.pos.y - e.pos.y);
            if (best == -1 || d < bestDist) {
                best = e.id;
                bestDist = d;
            }
        }
        return best;
    };
    int t = locked.empty() ? -1 : nearest(&locked);
    return t >= 0 ? t : nearest(nullptr);
}
}  // namespace

std::vector<char> overlappingOpposingBeams(const std::vector<Segment>& beams, const std::vector<int>& teams, double gap) {
    std::vector<char> out(beams.size(), 0);
    for (size_t i = 0; i < beams.size(); ++i) {
        const double dx = beams[i].b.x - beams[i].a.x, dy = beams[i].b.y - beams[i].a.y;
        const double len = std::hypot(dx, dy);
        if (len < 1e-9) continue;
        const double ux = dx / len, uy = dy / len;
        auto along = [&](Vec2 p) { return (p.x - beams[i].a.x) * ux + (p.y - beams[i].a.y) * uy; };
        auto side = [&](Vec2 p) { return (p.y - beams[i].a.y) * ux - (p.x - beams[i].a.x) * uy; };
        for (size_t j = 0; j < beams.size(); ++j) {
            if (j == i || teams[j] == teams[i]) continue;
            const Segment& o = beams[j];
            if (std::fabs(side(o.a)) >= gap || std::fabs(side(o.b)) >= gap) continue;  // 離れているか、交わるだけ
            const double lo = std::max(std::min(along(o.a), along(o.b)), std::min(0.0, len));
            const double hi = std::min(std::max(along(o.a), along(o.b)), std::max(0.0, len));
            if (hi - lo > gap) out[i] = 1;
        }
    }
    return out;
}

QuarterLines quarterLines(Vec2 mapSize) {
    QuarterLines q{};
    for (int i = 0; i < 3; ++i) {
        q.x[i] = mapSize.x * (i + 1) / 4.0;
        q.y[i] = mapSize.y * (i + 1) / 4.0;
    }
    return q;
}

int destroyEffectTicks(bool flagship) { return flagship ? 15 : 8; }

DestroyPhase destroyEffectPhase(int age, bool flagship) {
    if (age < 0 || age >= destroyEffectTicks(flagship)) return DestroyPhase::None;
    if (age < (flagship ? 5 : 3)) return DestroyPhase::Cross;
    return age < (flagship ? 12 : 6) ? DestroyPhase::Rays : DestroyPhase::Dots;
}

bool orderTorpid(Battle& b, int fleetId) { return orderTorpidAt(b, fleetId, std::vector<int>{}); }

int pickEnemyFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx) {
    int best = -1;
    double bestDist = 0.0;
    for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team == team || !isFlagship(f.index) || !b.isVisible(team, f.id)) continue;  // 敵の分隊はクリックの対象ではない
        Vec2 s = worldToScreen(cam, f.pos);
        double d = std::hypot(s.x - screenPos.x, s.y - screenPos.y);
        if (d > radiusPx) continue;
        if (best == -1 || d < bestDist) {
            best = f.id;
            bestDist = d;
        }
    }
    return best;
}

bool orderTorpidAt(Battle& b, int fleetId, const std::vector<int>& locked) {
    // ロックした分隊のうち撃てるものには全部に撃つ。撃てるロックが無ければ、射程内の見える敵分隊すべてに 1 発ずつ（段階 128。それまでは近い 2 つまで）。
    // プレイヤーは敵の分隊をロックできないので（段階 124）、ふつうは後者になる。
    std::vector<int> targets = locked;
    const std::vector<Fleet>& fs = b.fleets();
    if (fleetId < 0 || fleetId >= static_cast<int>(fs.size()) || !fs[static_cast<size_t>(fleetId)].alive) return false;
    const Fleet& me = fs[static_cast<size_t>(fleetId)];
    bool anyLocked = false;
    std::vector<int> inRange;
    for (const Fleet& e : fs) {
        if (!e.alive || e.team == me.team || e.index < 2 || !b.isVisible(me.team, e.id)) continue;
        const double d = std::hypot(me.pos.x - e.pos.x, me.pos.y - e.pos.y);
        if (d > b.tune().missileRange) continue;
        if (std::find(locked.begin(), locked.end(), e.id) != locked.end()) anyLocked = true;
        inRange.push_back(e.id);
    }
    if (!anyLocked) targets.insert(targets.end(), inRange.begin(), inRange.end());
    return b.fireMissileVolley(fleetId, targets) > 0;
}

bool hasVisibleEnemyFlagship(const Battle& b, int fleetId) {
    const std::vector<Fleet>& fs = b.fleets();
    if (fleetId < 0 || fleetId >= static_cast<int>(fs.size())) return false;
    const int team = fs[static_cast<size_t>(fleetId)].team;
    for (const Fleet& e : fs)
        if (e.alive && e.team != team && isFlagship(e.index) && b.isVisible(team, e.id)) return true;
    return false;
}

bool orderCannon(Battle& b, int fleetId, const std::vector<int>& locked) {
    int t = pickWeaponTarget(b, fleetId, locked, false, b.tune().laserRange);
    return t >= 0 && b.fireCannon(fleetId, t);
}

int newestSquadronId(const Battle& b, int team, int player) {
    int best = -1;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && f.index != 1 && f.id > best) best = f.id;
    return best;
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

Vec2 panDirection(bool up, bool down, bool left, bool right) {
    double x = (right ? 1.0 : 0.0) - (left ? 1.0 : 0.0);
    double y = (down ? 1.0 : 0.0) - (up ? 1.0 : 0.0);
    if (x != 0.0 && y != 0.0) {
        x *= std::sqrt(0.5);
        y *= std::sqrt(0.5);
    }
    return Vec2{x, y};
}

static const Fleet* findFlagship(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && isFlagship(f.index)) return &f;
    return nullptr;
}

int toggleMainSquadron(const Battle& b, int team, int player, int currentId, int lastSquadronId) {
    const std::vector<Fleet>& fs = b.fleets();
    const Fleet* flag = findFlagship(b, team, player);
    bool onFlagship = flag && flag->id == currentId;
    if (!onFlagship) return flag ? flag->id : currentId;
    auto usable = [&](int id) {
        if (id < 0 || id >= static_cast<int>(fs.size())) return false;
        const Fleet& f = fs[static_cast<size_t>(id)];
        return f.alive && f.team == team && f.player == player && !isFlagship(f.index);
    };
    if (usable(lastSquadronId)) return lastSquadronId;
    int best = -1;
    for (const Fleet& f : fs)
        if (usable(f.id) && (best == -1 || f.index < fs[static_cast<size_t>(best)].index)) best = f.id;
    return best == -1 ? currentId : best;
}

void followFleet(Camera& cam, const Battle& b, int fleetId) {
    const std::vector<Fleet>& fs = b.fleets();
    if (fleetId < 0 || fleetId >= static_cast<int>(fs.size())) return;
    const Fleet& f = fs[static_cast<size_t>(fleetId)];
    if (f.alive) centerCamera(cam, f.pos);
}

void orderMoveFor(Battle& b, const std::vector<int>& fleetIds, Vec2 dest) {
    for (int id : fleetIds) {
        if (b.setDestination(id, dest)) b.setOrdered(id, true);
    }
}

void setSpeedFor(Battle& b, const std::vector<int>& fleetIds, int level) {
    for (int id : fleetIds) b.setSpeed(id, level);
}

void orderTorpidFor(Battle& b, const std::vector<int>& fleetIds) {
    for (int id : fleetIds) orderTorpid(b, id);
}

void autoFireFor(Battle& b, const std::vector<int>& laserFleetIds, const std::vector<int>& missileFleetIds,
                 const std::vector<int>& locked) {
    // レーザーは当てた瞬間にダメージが入り目標が沈みうるので、ミサイルを先に撃つ
    for (int id : missileFleetIds) orderTorpidAt(b, id, locked);
    for (int id : laserFleetIds) orderCannon(b, id, locked);
}

void orderCannonFor(Battle& b, const std::vector<int>& fleetIds, const std::vector<int>& locked) {
    for (int id : fleetIds) orderCannon(b, id, locked);
}

namespace {
// 集合の対象の分隊 id（旗艦は同じ艦隊の全分隊に広げる）。
std::vector<int> gatherTargets(const Battle& b, const std::vector<int>& fleetIds) {
    const std::vector<Fleet>& fs = b.fleets();
    const int n = static_cast<int>(fs.size());
    std::vector<int> targets;
    for (int id : fleetIds) {
        if (id < 0 || id >= n) continue;
        const Fleet& f = fs[static_cast<size_t>(id)];
        if (!f.alive) continue;
        if (isFlagship(f.index)) {
            for (const Fleet& s : fs)
                if (s.alive && s.team == f.team && s.player == f.player && !isFlagship(s.index)) targets.push_back(s.id);
        } else {
            targets.push_back(id);
        }
    }
    return targets;
}
}  // namespace

void orderGatherFor(Battle& b, const std::vector<int>& fleetIds) {
    for (int id : gatherTargets(b, fleetIds)) {
        if (b.orderGather(id)) b.setOrdered(id, true);
    }
}

bool toggleGatherFor(Battle& b, const std::vector<int>& fleetIds) {
    const std::vector<int> targets = gatherTargets(b, fleetIds);
    bool allGathering = !targets.empty();
    for (int id : targets) allGathering = allGathering && b.fleets()[static_cast<size_t>(id)].gathering;
    if (!allGathering) {
        orderGatherFor(b, fleetIds);
        return true;
    }
    for (int id : targets) b.cancelGather(id);
    return false;
}

int launchLimit(const Battle& b, int fleetId) {
    const std::vector<Fleet>& fs = b.fleets();
    if (fleetId < 0 || fleetId >= static_cast<int>(fs.size()) || !fs[static_cast<size_t>(fleetId)].alive) return 0;
    const Fleet& parent = fs[static_cast<size_t>(fleetId)];
    if (!isFlagship(parent.index)) return 0;  // 分隊から分隊は出せない（段階 130）
    int aliveCount = 0;
    for (const Fleet& f : fs)
        if (f.alive && f.team == parent.team && f.player == parent.player) ++aliveCount;
    return std::max(0, kMaxFleets - aliveCount - b.pendingSlots(parent.team, parent.player));  // 撃破の直後の枠は戻るまで数える（段階 135）
}

std::string splitFailureReason(const Battle& b, int fleetId, int count) {
    const std::vector<Fleet>& fs = b.fleets();
    if (fleetId < 0 || fleetId >= static_cast<int>(fs.size()) || !fs[static_cast<size_t>(fleetId)].alive)
        return "分隊を出す艦隊がありません";
    if (count < 1) return "分隊の数は 1 以上にしてください";
    const Fleet& parent = fs[static_cast<size_t>(fleetId)];
    if (!isFlagship(parent.index)) return "分隊からは分隊を出せません（艦隊から出してください）";
    int aliveCount = 0;
    for (const Fleet& f : fs)
        if (f.alive && f.team == parent.team && f.player == parent.player) ++aliveCount;
    if (aliveCount + b.pendingSlots(parent.team, parent.player) + count > kMaxFleets)
        return "艦隊の数が上限（" + std::to_string(kMaxFleets) + "）を超えます";
    return "";
}

MapClick resolveMapClick(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx) {
    const int enemy = pickEnemyFleet(b, team, cam, screenPos, radiusPx);  // 敵の艦隊だけ
    const int ally = pickFleet(b, team, cam, screenPos, radiusPx);
    auto screenDist = [&](int id) {
        const Vec2 sp = worldToScreen(cam, b.fleets()[static_cast<size_t>(id)].pos);
        return std::hypot(sp.x - screenPos.x, sp.y - screenPos.y);
    };
    if (enemy >= 0 && (ally < 0 || screenDist(enemy) < screenDist(ally))) return MapClick{MapClickKind::LockEnemy, enemy};
    if (ally >= 0) return MapClick{MapClickKind::SelectAlly, ally};
    return MapClick{MapClickKind::Move, -1};
}

std::vector<int> toggledLockIds(const Battle& b, const std::vector<int>& lockIds, int enemyId) {
    std::vector<int> out = lockIds;
    auto it = std::find(out.begin(), out.end(), enemyId);
    if (it != out.end()) {
        out.erase(it);
        return out;
    }
    const std::vector<Fleet>& fs = b.fleets();
    if (enemyId < 0 || enemyId >= static_cast<int>(fs.size()) || !isFlagship(fs[static_cast<size_t>(enemyId)].index)) return out;
    return std::vector<int>{enemyId};
}

SlotCounts slotCounts(const Battle& b, int fleetId) {
    SlotCounts c{0, 0};
    const int parent = parentFleetId(b, fleetId);
    const std::vector<Fleet>& fs = b.fleets();
    const int base = parent >= 0 ? parent : fleetId;
    if (base < 0 || base >= static_cast<int>(fs.size())) return c;
    const Fleet& me = fs[static_cast<size_t>(base)];
    for (const Fleet& f : fs)
        if (f.alive && f.team == me.team && f.player == me.player) ++c.deployed;
    c.available = parent >= 0 ? launchLimit(b, parent) : 0;
    return c;
}

int parentFleetId(const Battle& b, int id) {
    if (id < 0 || id >= static_cast<int>(b.fleets().size())) return -1;
    const Fleet& f = b.fleets()[static_cast<size_t>(id)];
    if (f.index == 1) return f.alive ? id : -1;
    for (const Fleet& m : b.fleets())
        if (m.alive && m.index == 1 && m.team == f.team && m.player == f.player) return m.id;
    return -1;
}

Selection shiftClickSelect(const Battle& b, const Selection& cur, int clickedId) {
    const std::vector<Fleet>& fs = b.fleets();
    const int n = static_cast<int>(fs.size());
    if (clickedId < 0 || clickedId >= n || cur.main < 0 || cur.main >= n) return cur;
    const Fleet& clicked = fs[static_cast<size_t>(clickedId)];
    if (!clicked.alive || clicked.team != fs[static_cast<size_t>(cur.main)].team || isFlagship(clicked.index)) return cur;
    Selection r = cur;
    if (isFlagship(fs[static_cast<size_t>(cur.main)].index)) {  // 艦隊の操作から分隊の操作へ（艦隊の選択を外す）
        r.main = clickedId;
        r.group.clear();
        return r;
    }
    if (clickedId == cur.main) {
        if (r.group.empty()) return cur;  // 1 隻だけの単体操作は外さない
        r.main = r.group.front();
        r.group.erase(r.group.begin());
        return r;
    }
    auto it = std::find(r.group.begin(), r.group.end(), clickedId);
    if (it != r.group.end())
        r.group.erase(it);
    else
        r.group.push_back(clickedId);
    return r;
}

int toggledLaserState(int current, bool lock) {
    if (lock) return 2;
    return current != 0 ? 0 : 1;
}

bool laserAutoOffAllowed(int state) { return state == 1; }

int releaseTarget(const Battle& b, int selected) { return parentFleetId(b, selected); }

bool hasAllyFlagships(const Battle& b, int selectedId) {
    const std::vector<Fleet>& fs = b.fleets();
    if (selectedId < 0 || selectedId >= static_cast<int>(fs.size())) return false;
    const Fleet& me = fs[static_cast<size_t>(selectedId)];
    return std::any_of(fs.begin(), fs.end(), [&](const Fleet& f) {
        return f.team == me.team && f.player != me.player && isFlagship(f.index);
    });
}

std::vector<int> conditionIds(const Battle& b, int selectedId, const std::vector<int>& lockIds) {
    constexpr size_t kMaxRows = 4;
    std::vector<int> ids;
    const std::vector<Fleet>& fs = b.fleets();
    const int n = static_cast<int>(fs.size());
    if (selectedId < 0 || selectedId >= n) return ids;
    const int team = fs[static_cast<size_t>(selectedId)].team;
    const int player = fs[static_cast<size_t>(selectedId)].player;
    if (hasAllyFlagships(b, selectedId)) {
        for (const Fleet& f : fs)
            if (ids.size() < kMaxRows && f.team == team && f.player != player && isFlagship(f.index))
                ids.push_back(f.id);
        return ids;
    }
    for (const bool flagships : {true, false}) {
        for (int id : lockIds) {
            if (ids.size() >= kMaxRows) return ids;
            if (id < 0 || id >= n) continue;
            const Fleet& f = fs[static_cast<size_t>(id)];
            if (!f.alive || f.team == team || isFlagship(f.index) != flagships) continue;
            if (!b.isPointVisible(team, f.pos)) continue;
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        }
    }
    return ids;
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
    std::string r;
    if (f.player == 1) {  // 大将艦隊（1-1）とその分隊は「主艦隊」系
        r = f.team == 0 ? "味方主艦隊" : "敵主艦隊";
    } else {
        r = f.team == 0 ? "味方第" : "敵第";
        r += std::to_string(f.player) + "艦隊";
    }
    if (f.index >= 2) r += "・分隊" + std::to_string(f.index - 1);
    return r;
}

std::string displayFleetName(const Fleet& f, const std::string& playerName) {
    if (f.team != 0 || f.player != 1) return fleetName(f);
    if (f.index >= 2) return playerName + "・分隊" + std::to_string(f.index - 1);
    return playerName;
}

std::string conditionFleetName(const Fleet& f, const std::string& playerName) {
    std::string r = displayFleetName(f, playerName);
    const std::string prefix = "味方";
    if (r.compare(0, prefix.size(), prefix) == 0) r.erase(0, prefix.size());
    return r;
}

std::string mapFleetName(const Fleet& f, const std::string& playerName) {
    std::string r = f.player == 1 ? "★" : "";
    if (f.team == 0 && f.player == 1) return r + playerName;
    return r + (f.team == 0 ? "味方第" : "敵第") + std::to_string(f.player) + "艦隊";
}

std::string displayFleetName(const Fleet& f, const TeamNames& n) {
    const int t = f.team == 1 ? 1 : 0;
    if (f.player != 1 || n.fleet[t].empty()) return fleetName(f);
    if (f.index >= 2) return n.fleet[t] + "・分隊" + std::to_string(f.index - 1);
    return n.fleet[t];
}

std::string conditionFleetName(const Fleet& f, const TeamNames& n) {
    std::string r = displayFleetName(f, n);
    const std::string prefix = "味方";
    if (r.compare(0, prefix.size(), prefix) == 0) r.erase(0, prefix.size());
    return r;
}

std::string mapFleetName(const Fleet& f, const TeamNames& n) {
    const int t = f.team == 1 ? 1 : 0;
    std::string r = f.player == 1 ? "★" : "";
    if (f.player == 1 && !n.fleet[t].empty()) return r + n.fleet[t];
    return r + (f.team == 0 ? "味方第" : "敵第") + std::to_string(f.player) + "艦隊";
}

std::string armyNameOf(const Fleet& f, const TeamNames& n) { return f.player == 1 ? n.army[f.team == 1 ? 1 : 0] : std::string(); }

std::string statusLine(const Fleet& f) { return statusLine(f, fleetName(f)); }

std::string statusLine(const Fleet& f, const std::string& displayName) {
    return fleetLabel(f.player, f.index) + " " + displayName + " / 残り " + std::to_string(f.ships) +
           " 隻 / 速度 " + std::to_string(f.speedLevel) + " / ミサイル 誘導";
}

std::string conditionRow(const Fleet& f) {
    return fleetLabel(f.player, f.index) + " " + std::to_string(f.ships) + " 隻";
}

}  // namespace tdos
