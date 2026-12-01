#include "core/sim.h"

#include <algorithm>
#include <cmath>

namespace tdos {

namespace {

double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

Vec2 clampToMap(Vec2 p) { return Vec2{clampd(p.x, 0.0, kMapWidth), clampd(p.y, 0.0, kMapHeight)}; }

constexpr double kPi = 3.14159265358979323846;

double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

double fleetSpeed(int speedLevel, int speedStat) {
    return clampSpeed(speedLevel) * (10.0 + speedStat * 0.2);
}

int missileDamage(int attackStat, int defenseStat) {
    return std::max(1, kMissileBaseDamage * (50 + attackStat) / (50 + defenseStat));
}

int shellDamage(int attackStat, int defenseStat) {
    return std::max(1, kShellBaseDamage * (50 + attackStat) / (50 + defenseStat));
}

int initialMissiles(int ships) {
    if (ships < kMissileMinShips) return 0;
    return std::max(1, ships * kMissilesPerFullFleet / kFleetShips);
}

namespace {
// 決定論的な疑似乱数（保存する状態を持たない）。分隊の出現位置を艦隊円の中に散らす。
double hashUnit(unsigned a, unsigned b, unsigned c, unsigned salt) {
    unsigned long long h = 1469598103934665603ULL;
    for (unsigned v : {a, b, c, salt}) {
        h ^= v;
        h *= 1099511628211ULL;
        h ^= h >> 29;
    }
    return static_cast<double>(h % 1000003ULL) / 1000003.0;
}

Vec2 spawnInCircle(Vec2 center, int tick, int parentId, int squadIndex, int trial) {
    const unsigned t = static_cast<unsigned>(trial);
    const double angle = hashUnit(static_cast<unsigned>(tick), static_cast<unsigned>(parentId),
                                  static_cast<unsigned>(squadIndex), 1 + 4 * t) * 2.0 * 3.14159265358979323846;
    const double r = kFleetCircleRadius * std::sqrt(hashUnit(static_cast<unsigned>(tick), static_cast<unsigned>(parentId),
                                                             static_cast<unsigned>(squadIndex), 2 + 4 * t));
    return Vec2{center.x + r * std::cos(angle), center.y + r * std::sin(angle)};
}

double bodyRadius(const Fleet& f) { return f.index >= 2 ? kSquadRadius : kFleetRadius; }

// 分隊の速度は 4 固定（移動先あり・集合中）、停止中だけ 0。
void applySquadSpeed(Fleet& f) {
    if (f.index >= 2) f.speedLevel = (f.hasDest || f.gathering) ? kMaxSpeed : 0;
}
}  // namespace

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
            const double d = kMapWidth / (n + 1);
            const int k = p / 2;
            const double x = p == 1 ? kMapWidth / 2 : (p % 2 == 0 ? kMapWidth / 2 - k * d : kMapWidth / 2 + k * d);
            f.pos = Vec2{x, team == 0 ? kAllyBaseY : kEnemyBaseY};
            f.heading = team == 0 ? -kPi / 2 : kPi / 2;
            f.gathering = false;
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
    s.shells = shells_;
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
        if (f.missileCooldown < 0 || f.cannonCooldown < 0) return false;
        if (!std::isfinite(f.pos.x) || !std::isfinite(f.pos.y) || !std::isfinite(f.dest.x) ||
            !std::isfinite(f.dest.y))
            return false;
        if (!std::isfinite(f.heading)) return false;
    }
    for (const Missile& m : s.missiles) {
        if (m.team != 0 && m.team != 1) return false;
        if (m.targetFleetId < 0 || m.targetFleetId >= count) return false;
        if (!std::isfinite(m.pos.x) || !std::isfinite(m.pos.y)) return false;
    }
    for (const Shell& sh : s.shells) {
        if (sh.team != 0 && sh.team != 1) return false;
        if (!std::isfinite(sh.pos.x) || !std::isfinite(sh.pos.y) || !std::isfinite(sh.dir.x) ||
            !std::isfinite(sh.dir.y) || !std::isfinite(sh.travelled) || sh.travelled < 0.0)
            return false;
    }
    out.config_ = s.config;
    out.fleets_ = s.fleets;
    out.missiles_ = s.missiles;
    out.shells_ = s.shells;
    out.tickCount_ = s.tickCount;
    out.winner_ = s.winner;
    out.events_.clear();
    return true;
}

void Battle::tick() {
    if (winner_ != -1) return;
    ++tickCount_;
    for (Fleet& f : fleets_) {
        if (!f.alive) continue;
        f.missileCooldown = std::max(0, f.missileCooldown - 1);
        f.cannonCooldown = std::max(0, f.cannonCooldown - 1);
    }
    moveFleets();
    moveMissiles();
    moveShells();
    for (Fleet& f : fleets_)
        if (f.ordered && !f.hasDest && !f.gathering) f.ordered = false;  // 指示が済んだら CPU に戻る
    judge();
}

void Battle::moveFleets() {
    for (Fleet& f : fleets_) {
        if (!f.alive || !f.gathering) continue;
        const Fleet* main = nullptr;
        for (const Fleet& m : fleets_)
            if (m.alive && m.team == f.team && m.player == f.player && m.index == 1) main = &m;
        if (main == nullptr) {
            f.gathering = false;
            f.hasDest = false;
            f.dest = f.pos;
            continue;
        }
        f.dest = main->pos;
        f.hasDest = true;
    }
    for (Fleet& f : fleets_) {
        if (!f.alive || !f.hasDest) continue;
        applySquadSpeed(f);
        const Vec2 before = f.pos;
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
        if (f.pos.x != before.x || f.pos.y != before.y)
            f.heading = std::atan2(f.pos.y - before.y, f.pos.x - before.x);
    }
    mergeGatherers();
    for (Fleet& f : fleets_) applySquadSpeed(f);
    separateFleets();
}

// 生きている艦隊・分隊同士が重ならないように、中心を結ぶ線上で押し離す。
void Battle::separateFleets() {
    for (int iter = 0; iter < 8; ++iter) {
        bool moved = false;
        for (size_t i = 0; i < fleets_.size(); ++i) {
            if (!fleets_[i].alive) continue;
            for (size_t j = i + 1; j < fleets_.size(); ++j) {
                if (!fleets_[j].alive) continue;
                Fleet& a = fleets_[i];
                Fleet& b = fleets_[j];
                const double need = bodyRadius(a) + bodyRadius(b);
                double dx = b.pos.x - a.pos.x, dy = b.pos.y - a.pos.y;
                double d = std::sqrt(dx * dx + dy * dy);
                if (d >= need) continue;
                if (d < 1e-9) {
                    const double ang = hashUnit(static_cast<unsigned>(a.id), static_cast<unsigned>(b.id), 0, 3) * 2.0 * 3.14159265358979323846;
                    dx = std::cos(ang);
                    dy = std::sin(ang);
                    d = 1.0;
                }
                const double push = (need - d) / 2.0 + 1e-6;
                const double ux = dx / d, uy = dy / d;
                a.pos = clampToMap(Vec2{a.pos.x - ux * push, a.pos.y - uy * push});
                b.pos = clampToMap(Vec2{b.pos.x + ux * push, b.pos.y + uy * push});
                moved = true;
            }
        }
        if (!moved) break;
    }
}

void Battle::mergeGatherers() {
    for (Fleet& f : fleets_) {
        if (!f.alive || !f.gathering) continue;
        const Fleet* main = nullptr;
        for (const Fleet& m : fleets_)
            if (m.alive && m.team == f.team && m.player == f.player && m.index == 1) main = &m;
        if (main == nullptr || distance(f.pos, main->pos) > kFleetCircleRadius) continue;
        // 分隊は艦隊円に入ると消える（隻数・ミサイルは主艦隊に足さない）
        f.alive = false;
        f.ships = 0;
        f.missiles = 0;
        f.gathering = false;
        f.ordered = false;
    }
}

void Battle::recordHit(const Fleet& f) {
    events_.push_back(BattleEvent{BattleEventType::Hit, f.team, f.id});
    if (!f.alive) events_.push_back(BattleEvent{BattleEventType::Destroyed, f.team, f.id});
}

std::vector<BattleEvent> Battle::takeEvents() {
    std::vector<BattleEvent> r;
    r.swap(events_);
    return r;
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
            recordHit(t);
        } else {
            m.pos.x += (t.pos.x - m.pos.x) / d * step;
            m.pos.y += (t.pos.y - m.pos.y) / d * step;
        }
    }
}

void Battle::moveShells() {
    const double step = kShellSpeed / kTicksPerSec;
    for (Shell& sh : shells_) {
        sh.pos.x += sh.dir.x * step;
        sh.pos.y += sh.dir.y * step;
        sh.travelled += step;
        if (sh.pos.x < 0.0 || sh.pos.x > kMapWidth || sh.pos.y < 0.0 || sh.pos.y > kMapHeight) {
            sh.alive = false;
            continue;
        }
        Fleet* hit = nullptr;
        double hitDist = 0.0;
        for (Fleet& f : fleets_) {
            if (!f.alive || f.team == sh.team) continue;
            double d = distance(sh.pos, f.pos);
            if (d <= kShellHitRadius && (hit == nullptr || d < hitDist)) {
                hit = &f;
                hitDist = d;
            }
        }
        if (hit != nullptr) {
            sh.alive = false;
            hit->ships -= shellDamage(config_.allocation[sh.team].attack, config_.allocation[hit->team].defense);
            if (hit->ships <= 0) {
                hit->ships = 0;
                hit->alive = false;
            }
            recordHit(*hit);
        } else if (sh.travelled >= kShellRange) {
            sh.alive = false;
        }
    }
    shells_.erase(std::remove_if(shells_.begin(), shells_.end(), [](const Shell& s) { return !s.alive; }),
                  shells_.end());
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
    f.gathering = false;
    applySquadSpeed(f);
    return true;
}

bool Battle::setSpeed(int fleetId, int level) {
    if (!aliveId(fleetId)) return false;
    if (fleets_[static_cast<size_t>(fleetId)].index >= 2) return false;  // 分隊の速度は固定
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
    if (me.index >= 2 || me.missiles <= 0 || me.missileCooldown > 0 || t.team == me.team) return false;
    if (!isVisible(me.team, targetFleetId) || distance(me.pos, t.pos) > kMissileRange) return false;
    --me.missiles;
    me.missileCooldown = std::max(0, config_.missileIntervalTicks);
    missiles_.push_back(Missile{me.team, me.pos, targetFleetId, true});
    events_.push_back(BattleEvent{BattleEventType::MissileFired, me.team, fleetId});
    return true;
}

bool Battle::fireCannon(int fleetId, int targetFleetId) {
    if (!aliveId(fleetId) || !aliveId(targetFleetId)) return false;
    Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    const Fleet& t = fleets_[static_cast<size_t>(targetFleetId)];
    if (me.index >= 2 || t.team == me.team || me.cannonCooldown > 0) return false;
    const double d = distance(me.pos, t.pos);
    if (!isVisible(me.team, targetFleetId) || d > kShellRange) return false;
    Vec2 dir = d > 0.0 ? Vec2{(t.pos.x - me.pos.x) / d, (t.pos.y - me.pos.y) / d} : Vec2{0.0, -1.0};
    me.cannonCooldown = kCannonIntervalTicks;
    shells_.push_back(Shell{me.team, me.pos, dir, 0.0, true});
    events_.push_back(BattleEvent{BattleEventType::CannonFired, me.team, fleetId});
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

void Battle::setOrdered(int fleetId, bool on) {
    if (aliveId(fleetId)) fleets_[static_cast<size_t>(fleetId)].ordered = on;
}

bool Battle::orderGather(int fleetId) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    if (f.index < 2) return false;
    bool mainAlive = false;
    for (const Fleet& m : fleets_)
        if (m.alive && m.team == f.team && m.player == f.player && m.index == 1) mainAlive = true;
    if (!mainAlive) return false;
    f.gathering = true;
    applySquadSpeed(f);
    return true;
}

bool Battle::splitSquadron(int fleetId, int count) {
    if (!aliveId(fleetId) || count < 1) return false;
    const Fleet parent = fleets_[static_cast<size_t>(fleetId)];
    if (parent.index >= 2) return false;  // 分隊からは発艦できない

    int aliveCount = 0;
    int maxIndex = 0;
    for (const Fleet& f : fleets_) {
        if (f.team != parent.team || f.player != parent.player) continue;
        if (f.alive) ++aliveCount;
        maxIndex = std::max(maxIndex, f.index);
    }
    if (aliveCount + count > kMaxFleets) return false;

    for (int i = 0; i < count; ++i) {
        Fleet s = parent;
        s.id = static_cast<int>(fleets_.size());
        s.index = maxIndex + 1 + i;
        s.ships = 1;
        s.missiles = 0;
        s.hasDest = false;
        s.gathering = false;
        s.ordered = false;
        s.speedLevel = 0;
        for (int trial = 0; trial < 32; ++trial) {  // ほかと重ならない最初の点（なければ最後の候補）
            s.pos = spawnInCircle(parent.pos, tickCount_, parent.id, s.index, trial);
            bool clear = true;
            for (const Fleet& o : fleets_) {
                if (!o.alive) continue;
                if (distance(o.pos, s.pos) < bodyRadius(o) + kSquadRadius) { clear = false; break; }
            }
            if (clear) break;
        }
        s.dest = s.pos;
        fleets_.push_back(s);
    }
    return true;
}

}  // namespace tdos
