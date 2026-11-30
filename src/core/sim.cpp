#include "core/sim.h"

#include <algorithm>
#include <cmath>

namespace tdos {

namespace {

double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

Vec2 clampToMap(Vec2 p) { return Vec2{clampd(p.x, 0.0, kMapWidth), clampd(p.y, 0.0, kMapHeight)}; }

double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

double fleetSpeed(int speedLevel, int speedStat) {
    return clampSpeed(speedLevel) * (10.0 + speedStat * 0.2);
}

int missileDamage(int attackStat, int defenseStat) {
    return std::max(1, kMissileBaseDamage * (50 + attackStat) / (50 + defenseStat));
}

int initialMissiles(int ships) {
    if (ships <= 0) return 0;
    return std::max(1, ships * kMissilesPerFullFleet / kFleetShips);
}

double searchRadiusFor(int speedLevel) {
    int level = std::max(0, std::min(4, speedLevel));
    return kSearchRadius * (1.0 + kSearchSlowBonusPerLevel * (4 - level));
}

Battle::Battle(const BattleConfig& config) : config_(config) {
    config_.playersPerTeam = std::max(1, std::min(5, config_.playersPerTeam));
    const int n = config_.playersPerTeam;
    for (int team = 0; team < 2; ++team) {
        for (int p = 1; p <= n; ++p) {
            Fleet f{};
            f.id = static_cast<int>(fleets_.size());
            f.team = team;
            f.player = p;
            f.index = 1;
            f.ships = kFleetShips;
            f.pos = Vec2{kMapWidth * p / (n + 1), team == 0 ? 3600.0 : 400.0};
            f.dest = f.pos;
            f.hasDest = false;
            f.speedLevel = kMaxSpeed;
            f.missiles = initialMissiles(kFleetShips) * (team == 1 && config_.enemyCheat ? 2 : 1);
            f.alive = true;
            fleets_.push_back(f);
        }
    }
}

BattleSnapshot Battle::snapshot() const {
    BattleSnapshot s;
    s.config = config_;
    s.fleets = fleets_;
    s.missiles = missiles_;
    s.tickCount = tickCount_;
    s.winner = winner_;
    return s;
}

bool Battle::fromSnapshot(const BattleSnapshot& s, Battle& out) {
    const int n = s.config.playersPerTeam;
    if (n != 1 && n != 3 && n != 5) return false;
    for (const StatusAllocation& a : s.config.allocation)
        if (!isValidAllocation(a)) return false;
    if (s.fleets.empty() || s.tickCount < 0 || s.winner < -1 || s.winner > 1) return false;
    const int count = static_cast<int>(s.fleets.size());
    for (int i = 0; i < count; ++i) {
        const Fleet& f = s.fleets[static_cast<size_t>(i)];
        if (f.id != i || (f.team != 0 && f.team != 1)) return false;
        if (f.player < 1 || f.player > n || f.index < 1) return false;
        if (f.ships < 0 || f.ships > kFleetShips) return false;
        if (f.speedLevel < kMinSpeed || f.speedLevel > kMaxSpeed || f.missiles < 0) return false;
        if (f.alive && f.ships == 0) return false;
        if (!std::isfinite(f.pos.x) || !std::isfinite(f.pos.y) || !std::isfinite(f.dest.x) ||
            !std::isfinite(f.dest.y))
            return false;
    }
    for (const Missile& m : s.missiles) {
        if (m.team != 0 && m.team != 1) return false;
        if (m.targetFleetId < 0 || m.targetFleetId >= count) return false;
        if (!std::isfinite(m.pos.x) || !std::isfinite(m.pos.y)) return false;
    }
    out.config_ = s.config;
    out.fleets_ = s.fleets;
    out.missiles_ = s.missiles;
    out.tickCount_ = s.tickCount;
    out.winner_ = s.winner;
    return true;
}

void Battle::tick() {
    if (winner_ != -1) return;
    ++tickCount_;
    moveFleets();
    moveMissiles();
    judge();
}

void Battle::moveFleets() {
    for (Fleet& f : fleets_) {
        if (!f.alive || !f.hasDest) continue;
        double step = fleetSpeed(f.speedLevel, config_.allocation[f.team].speed) / kTicksPerSec;
        double d = distance(f.pos, f.dest);
        if (d <= step) {
            f.pos = f.dest;
            f.hasDest = false;
        } else {
            f.pos.x += (f.dest.x - f.pos.x) / d * step;
            f.pos.y += (f.dest.y - f.pos.y) / d * step;
        }
        f.pos = clampToMap(f.pos);
    }
}

void Battle::moveMissiles() {
    const double step = kMissileSpeed / kTicksPerSec;
    for (Missile& m : missiles_) {
        if (!m.alive) continue;
        if (!aliveId(m.targetFleetId)) {
            m.alive = false;
            continue;
        }
        Fleet& t = fleets_[static_cast<size_t>(m.targetFleetId)];
        double d = distance(m.pos, t.pos);
        if (d <= kMissileHitRadius || d <= step) {
            m.pos = t.pos;
            m.alive = false;
            t.ships -= missileDamage(config_.allocation[m.team].attack, config_.allocation[t.team].defense);
            if (t.ships <= 0) {
                t.ships = 0;
                t.alive = false;
            }
        } else {
            m.pos.x += (t.pos.x - m.pos.x) / d * step;
            m.pos.y += (t.pos.y - m.pos.y) / d * step;
        }
    }
}

void Battle::judge() {
    bool lost[2] = {false, false};
    for (int team = 0; team < 2; ++team) {
        bool anyAlive = false;
        bool leaderAlive = false;
        for (const Fleet& f : fleets_) {
            if (f.team != team || !f.alive) continue;
            anyAlive = true;
            if (f.player == 1 && isFlagship(f.index)) leaderAlive = true;
        }
        lost[team] = !anyAlive || !leaderAlive;
    }
    if (lost[0] && lost[1]) winner_ = 0;  // 同時に負けたら味方側優先
    else if (lost[0]) winner_ = 1;
    else if (lost[1]) winner_ = 0;
}

bool Battle::setDestination(int fleetId, Vec2 dest) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    f.dest = clampToMap(dest);
    f.hasDest = true;
    return true;
}

bool Battle::setSpeed(int fleetId, int level) {
    if (!aliveId(fleetId)) return false;
    fleets_[static_cast<size_t>(fleetId)].speedLevel = clampSpeed(level);
    return true;
}

bool Battle::isVisible(int viewerTeam, int fleetId) const {
    if (!aliveId(fleetId)) return false;
    const Fleet& target = fleets_[static_cast<size_t>(fleetId)];
    if (target.team == viewerTeam) return true;
    if (config_.enemyCheat && viewerTeam == 1 && target.team == 0) return true;
    for (const Fleet& f : fleets_) {
        if (f.alive && f.team == viewerTeam && distance(f.pos, target.pos) <= searchRadiusFor(f.speedLevel)) return true;
    }
    return false;
}

int Battle::nearestVisibleEnemy(int fleetId) const {
    if (!aliveId(fleetId)) return -1;
    const Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    int best = -1;
    double bestDist = 0.0;
    for (const Fleet& e : fleets_) {
        if (!e.alive || e.team == me.team) continue;
        double d = distance(me.pos, e.pos);
        if (d > kMissileRange || !isVisible(me.team, e.id)) continue;
        if (best == -1 || d < bestDist) {
            best = e.id;
            bestDist = d;
        }
    }
    return best;
}

bool Battle::fireMissile(int fleetId, int targetFleetId) {
    if (!aliveId(fleetId) || !aliveId(targetFleetId)) return false;
    Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    const Fleet& t = fleets_[static_cast<size_t>(targetFleetId)];
    if (me.missiles <= 0 || t.team == me.team) return false;
    if (!isVisible(me.team, targetFleetId) || distance(me.pos, t.pos) > kMissileRange) return false;
    --me.missiles;
    missiles_.push_back(Missile{me.team, me.pos, targetFleetId, true});
    return true;
}

bool Battle::warpFleet(int fleetId, Vec2 pos) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    f.pos = clampToMap(pos);
    f.dest = f.pos;
    f.hasDest = false;
    return true;
}

bool Battle::splitSquadron(int fleetId, int shipsEach, int count) {
    if (!aliveId(fleetId)) return false;
    if (shipsEach <= 0 || shipsEach % kSquadronUnit != 0 || count < 1) return false;
    const Fleet parent = fleets_[static_cast<size_t>(fleetId)];
    if (static_cast<long long>(shipsEach) * count >= parent.ships) return false;

    int aliveCount = 0;
    int maxIndex = 0;
    for (const Fleet& f : fleets_) {
        if (f.team != parent.team || f.player != parent.player) continue;
        if (f.alive) ++aliveCount;
        maxIndex = std::max(maxIndex, f.index);
    }
    if (aliveCount + count > kMaxFleets) return false;

    int parentMissiles = parent.missiles;
    for (int i = 0; i < count; ++i) {
        Fleet s = parent;
        s.id = static_cast<int>(fleets_.size());
        s.index = maxIndex + 1 + i;
        s.ships = shipsEach;
        s.hasDest = false;
        s.dest = s.pos;
        s.missiles = std::min(parentMissiles, initialMissiles(shipsEach));
        parentMissiles -= s.missiles;
        fleets_.push_back(s);
    }
    Fleet& p = fleets_[static_cast<size_t>(fleetId)];
    p.ships -= shipsEach * count;
    p.missiles = parentMissiles;
    return true;
}

}  // namespace tdos
