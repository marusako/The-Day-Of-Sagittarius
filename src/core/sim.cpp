#include "core/sim.h"

#include <algorithm>
#include <cmath>

namespace tdos {

namespace {

double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

constexpr double kPi = 3.14159265358979323846;

double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

}  // namespace

double fleetSpeed(int speedLevel, int speedStat) {
    return clampSpeed(speedLevel) * (10.0 + speedStat * 0.4) * kSpeedScale;
}

int defenseFactorPermille(int defense) {
    const int d = std::min(200, std::max(0, defense));
    const int k = d / 50;
    const int lo = 1000 >> k;
    const int hi = 1000 >> (k + 1);
    return lo - (lo - hi) * (d % 50) / 50;
}

int laserPerSecond(int attack, int defense, int multiplier) {
    return static_cast<int>(static_cast<long long>(attack) * std::max(0, 200 - attack) * multiplier * defenseFactorPermille(defense) / 200000);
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

Vec2 spawnInCircle(Vec2 center, double radius, int tick, int parentId, int squadIndex, int trial) {
    const unsigned t = static_cast<unsigned>(trial);
    const double angle = hashUnit(static_cast<unsigned>(tick), static_cast<unsigned>(parentId),
                                  static_cast<unsigned>(squadIndex), 1 + 4 * t) * 2.0 * 3.14159265358979323846;
    const double r = radius * std::sqrt(hashUnit(static_cast<unsigned>(tick), static_cast<unsigned>(parentId),
                                                             static_cast<unsigned>(squadIndex), 2 + 4 * t));
    return Vec2{center.x + r * std::cos(angle), center.y + r * std::sin(angle)};
}

// 分隊の速度は移動先ありなら squadSpeed、集合中は kSquadGatherSpeed（6。squadSpeed + 1 のほうが大きければそちら）、停止中は 0。
void applySquadSpeed(Fleet& f, int squadSpeed) {
    if (f.index >= 2)
        f.speedLevel = f.gathering ? std::min(std::max(kSquadGatherSpeed, squadSpeed + 1), kMaxSquadSpeed) : f.hasDest ? squadSpeed : 0;
}
}  // namespace

double Battle::searchRadiusOf(int fleetId) const {
    if (fleetId < 0 || fleetId >= static_cast<int>(fleets_.size())) return 0.0;
    const Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    if (f.index >= 2) return config_.tune.squadSearchRadius;
    return config_.tune.fleetSearchRadius;
}

void Battle::setTune(const WeaponTuning& t) { config_.tune = t; }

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
            const double d = mapW() / (n + 1);
            const int k = p / 2;
            const double x = p == 1 ? mapW() / 2 : (p % 2 == 0 ? mapW() / 2 - k * d : mapW() / 2 + k * d);
            f.pos = Vec2{x, team == 0 ? allyBaseY() : enemyBaseY()};
            f.heading = team == 0 ? -kPi / 2 : kPi / 2;
            f.gathering = false;
            f.dest = f.pos;
            f.hasDest = false;
            f.speedLevel = config_.startSpeed < 0 ? kStartSpeed : clampSpeed(config_.startSpeed);
            f.alive = true;
            f.torpidLeft = config_.tune.torpidCount;
            fleets_.push_back(f);
        }
    }
}

Vec2 Battle::clampToMap(Vec2 p) const { return Vec2{clampd(p.x, 0.0, mapW()), clampd(p.y, 0.0, mapH())}; }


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
    if (s.fleets.empty() || s.tickCount < 0 || s.winner < -1 || s.winner > kDrawWinner) return false;
    const int count = static_cast<int>(s.fleets.size());
    for (int i = 0; i < count; ++i) {
        const Fleet& f = s.fleets[static_cast<size_t>(i)];
        if (f.id != i || (f.team != 0 && f.team != 1)) return false;
        if (f.player < 1 || f.player > n || f.index < 1) return false;
        if (f.ships < 0 || f.ships > kFleetShips) return false;
        const int maxSpeed = f.index >= 2 ? kMaxSquadSpeed : kMaxSpeed;
        if (f.speedLevel < kMinSpeed || f.speedLevel > maxSpeed) return false;
        if (f.alive && f.ships == 0) return false;
        if (f.torpidLeft < 0 || f.beamCarry < 0 || f.relaunchAt < 0) return false;
        if (f.beamTarget < -1 || f.beamTarget >= count) return false;
        if (f.followTarget < -1 || f.followTarget >= count) return false;
        if (!std::isfinite(f.followLastSeen.x) || !std::isfinite(f.followLastSeen.y)) return false;
        if (!std::isfinite(f.pos.x) || !std::isfinite(f.pos.y) || !std::isfinite(f.dest.x) ||
            !std::isfinite(f.dest.y))
            return false;
        if (!std::isfinite(f.heading)) return false;
    }
    for (const Missile& m : s.missiles) {
        if (m.team != 0 && m.team != 1) return false;
        if (m.targetFleetId < 0 || m.targetFleetId >= count) return false;
        if (!std::isfinite(m.pos.x) || !std::isfinite(m.pos.y)) return false;
        if (!std::isfinite(m.heading) || !std::isfinite(m.travelled) || m.travelled < 0.0) return false;
        if (m.shooterId < -1 || m.shooterId >= count) return false;
    }
    out.config_ = s.config;
    out.fleets_ = s.fleets;
    out.missiles_ = s.missiles;
    out.tickCount_ = s.tickCount;
    out.winner_ = s.winner;
    out.scanCheat_ = false;
    out.events_.clear();
    out.lostMarks_.clear();
    out.lastSeen_.clear();
    out.seen_.clear();
    for (Fleet& f : out.fleets_) {  // 分隊はレーザーを撃てない（古いセーブに残った線は消す）
        if (f.index < 2) continue;
        f.beamTarget = -1;
        f.beamCarry = 0;
    }
    return true;
}

void Battle::tick() {
    if (winner_ != -1) return;
    ++tickCount_;
    moveFleets();
    moveMissiles();
    processBeams();
    sinkOrphanSquads();
    for (Fleet& f : fleets_)
        if (f.ordered && !f.hasDest && !f.gathering && f.followTarget < 0) f.ordered = false;  // 指示が済んだら CPU に戻る
    updateLostMarks();
    judge();
}

void Battle::updateLostMarks() {
    lastSeen_.resize(fleets_.size(), Vec2{0.0, 0.0});
    seen_.resize(fleets_.size(), false);
    auto expired = [&](const LostMark& m) {
        return tickCount_ - m.tick > kLostMarkTicks || !aliveId(m.fleetId) || isVisible(0, m.fleetId);
    };
    lostMarks_.erase(std::remove_if(lostMarks_.begin(), lostMarks_.end(), expired), lostMarks_.end());
    for (const Fleet& f : fleets_) {
        if (f.team != 1) continue;
        const size_t i = static_cast<size_t>(f.id);
        const bool visible = isVisible(0, f.id);  // 死亡は false
        if (seen_[i] && !visible && f.alive) lostMarks_.push_back(LostMark{f.id, lastSeen_[i], tickCount_});
        seen_[i] = visible;
        lastSeen_[i] = f.pos;
    }
}

// 分隊が重なれない本体の持ち主（生きている他人の旗艦）か。
bool Battle::isForeignFlagship(const Fleet& owner, const Fleet& f) const {
    return owner.alive && owner.index == 1 && (owner.team != f.team || owner.player != f.player);
}

// 分隊 f が p で止まれるか（マップ内で、他人の旗艦の本体と重ならず、止まっている分隊と重ならない）。
bool Battle::isFreeSpot(const Fleet& f, Vec2 p) const {
    if (p.x < 0.0 || p.x > mapW() || p.y < 0.0 || p.y > mapH()) return false;
    for (const Fleet& o : fleets_) {
        if (isForeignFlagship(o, f) && distance(o.pos, p) < kFleetRadius + kSquadRadius) return false;
        if (o.id != f.id && o.alive && o.index >= 2 && !o.hasDest && !o.gathering &&
            distance(o.pos, p) < 2.0 * kSquadRadius - 1e-6)
            return false;
    }
    return true;
}

// 移動中の分隊が実際に目指す点。行き先が他人の旗艦の本体に重なるなら縁に寄せ、そこに止まれなければ
// 分隊の大きさの六角格子で、行き先に最も近い（同じなら今の位置に近い）空いた点にする。
Vec2 Battle::squadGoal(const Fleet& f) const {
    Vec2 base = f.dest;
    const double R = kFleetRadius + kSquadRadius;
    for (const Fleet& o : fleets_) {
        if (!isForeignFlagship(o, f)) continue;
        const double d = distance(o.pos, base);
        if (d >= R) continue;
        const Vec2 from = d > 1e-9 ? base : f.pos;  // 行き先が円の中心なら、分隊のいる側の縁
        const double ang = std::atan2(from.y - o.pos.y, from.x - o.pos.x);
        base = clampToMap(Vec2{o.pos.x + std::cos(ang) * (R + 1e-6), o.pos.y + std::sin(ang) * (R + 1e-6)});
    }
    if (isFreeSpot(f, base)) return base;
    constexpr int kRings = 8;
    const double gap = 2.0 * kSquadRadius + 1e-9;
    Vec2 best = base;
    double bestRing = 0.0, bestWalk = 0.0;
    bool found = false;
    for (int i = -kRings; i <= kRings; ++i) {
        for (int j = -kRings; j <= kRings; ++j) {
            const Vec2 p{base.x + gap * (i + j / 2.0), base.y + gap * j * std::sqrt(3.0) / 2.0};
            const double ring = distance(base, p);
            const double walk = distance(f.pos, p);
            if (found && (ring > bestRing + 1e-6 || (ring > bestRing - 1e-6 && walk >= bestWalk))) continue;
            if (!isFreeSpot(f, p)) continue;
            best = p;
            bestRing = ring;
            bestWalk = walk;
            found = true;
        }
    }
    return best;
}

// 移動中の別の分隊も goal のすぐそば（分隊の大きさ以内）にいるか。
bool Battle::isContested(const Fleet& f, Vec2 goal) const {
    for (const Fleet& o : fleets_)
        if (o.id != f.id && o.alive && o.index >= 2 && o.hasDest && distance(o.pos, goal) <= 2.0 * kSquadRadius)
            return true;
    return false;
}

// goal へ向かう向き（単位ベクトル）。途中の他人の旗艦は接線方向によける。分隊はよけない（段階 123: 動いている分隊は、ほかの分隊と重なって通り抜ける）。
Vec2 Battle::steerSquad(const Fleet& f, Vec2 goal) const {
    const double length = distance(f.pos, goal);
    Vec2 u{(goal.x - f.pos.x) / length, (goal.y - f.pos.y) / length};
    for (int pass = 0; pass < 4; ++pass) {
        const Fleet* block = nullptr;
        double blockDist = 0.0, blockRadius = 0.0;
        for (const Fleet& o : fleets_) {
            if (!isForeignFlagship(o, f)) continue;  // ほかの分隊はよけない（動いている分隊は重なって通り抜ける）
            const double r = kFleetRadius + kSquadRadius;
            const double cx = o.pos.x - f.pos.x, cy = o.pos.y - f.pos.y;
            const double along = cx * u.x + cy * u.y;
            if (along <= 1e-9) continue;  // 後ろや真横は邪魔にならない
            const double t = std::min(along, length);
            if (std::hypot(cx - u.x * t, cy - u.y * t) >= r - 0.1) continue;
            const double d = std::hypot(cx, cy);
            if (block == nullptr || d - r < blockDist - blockRadius) {
                block = &o;
                blockDist = d;
                blockRadius = r;
            }
        }
        if (block == nullptr) break;
        const double cx = block->pos.x - f.pos.x, cy = block->pos.y - f.pos.y;
        const double side = u.x * cy - u.y * cx > 1e-6 ? -1.0 : 1.0;  // 相手の中心がない側へ
        const double half = blockDist > blockRadius ? std::asin(blockRadius / blockDist) : kPi / 2.0;
        const double ang = std::atan2(cy, cx) + side * half;
        u = Vec2{std::cos(ang), std::sin(ang)};
    }
    return u;
}

void Battle::moveFleets() {
    // 追従: 目標が見えている間は移動地点が目標の位置についていく。撃破・視界外になったら最後に見た位置へ向かって、追従は終わり
    for (Fleet& f : fleets_) {
        if (!f.alive || f.followTarget < 0) continue;
        if (aliveId(f.followTarget) && fleets_[static_cast<size_t>(f.followTarget)].team != f.team &&
            isVisible(f.team, f.followTarget)) {
            f.followLastSeen = fleets_[static_cast<size_t>(f.followTarget)].pos;
            f.dest = clampToMap(f.followLastSeen);
        } else {
            f.followTarget = -1;
            f.dest = clampToMap(f.followLastSeen);
        }
        f.hasDest = true;
        f.gathering = false;
    }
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
    std::vector<Vec2> prevPos;  // この tick の移動前の位置（separateFleets だけが使う。保存しない）
    prevPos.reserve(fleets_.size());
    for (const Fleet& f : fleets_) prevPos.push_back(f.pos);
    for (Fleet& f : fleets_) {
        if (!f.alive || !f.hasDest) continue;
        applySquadSpeed(f, config_.tune.squadSpeed);
        const Vec2 before = f.pos;
        // 分隊の速度レベルは旗艦の上限を超えるので、1 レベル分の速さに掛ける
        double step = f.pace * f.speedLevel * fleetSpeed(1, config_.allocation[f.team].speed) / kTicksPerSec;
        // 集合中の分隊は主艦隊そのものを目指す（艦隊円に入れば合流する）
        const Vec2 goal = f.index >= 2 && !f.gathering ? squadGoal(f) : f.dest;
        double d = distance(f.pos, goal);
        if (d <= step) {
            f.pos = goal;
            f.hasDest = false;
        } else if (f.index >= 2 && !f.gathering && d <= 2.0 * kSquadRadius && isContested(f, goal)) {
            f.hasDest = false;  // 同じ点を取り合って押し合うので、ここで到着とする
        } else {
            const Vec2 u = f.index >= 2 ? steerSquad(f, goal) : Vec2{(goal.x - f.pos.x) / d, (goal.y - f.pos.y) / d};
            f.pos.x += u.x * step;
            f.pos.y += u.y * step;
        }
        f.pos = clampToMap(f.pos);
        if (f.pos.x != before.x || f.pos.y != before.y)
            f.heading = std::atan2(f.pos.y - before.y, f.pos.x - before.x);
    }
    mergeGatherers();
    for (Fleet& f : fleets_) applySquadSpeed(f, config_.tune.squadSpeed);
    separateFleets(prevPos);
}

// 他人どうしの本体は重ならない（艦隊円の中には入れる）。分隊は旗艦の本体の縁まで放射状に押し出す。
// 旗艦どうしが触れたら、速度が違えば遅い側は動かさず速い側だけを縁へ戻し、同速なら両方が移動前の位置に戻る
// （移動前から重なっていたら半分ずつ押して離す）。
// 分隊どうしは、両方とも止まっているときだけ（陣営・player を問わず）2 × kSquadRadius より近ければ半分ずつ押して離す（旗艦との規則を後に適用して優先する）。
// 動いている分隊（移動中・集合中）は、ほかの分隊と重なって通り抜ける。
void Battle::separateFleets(const std::vector<Vec2>& prevPos) {
    for (int iter = 0; iter < 8; ++iter) {
        bool moved = separateSquads();
        for (size_t i = 0; i < fleets_.size(); ++i) {
            for (size_t j = 0; j < fleets_.size(); ++j) {
                if (i == j) continue;
                Fleet& o = fleets_[i];  // 押し出す側の旗艦
                Fleet& f = fleets_[j];
                if (!o.alive || !f.alive || o.index != 1) continue;
                if (o.team == f.team && o.player == f.player) continue;
                const bool bothMain = f.index == 1;
                const double R = kFleetRadius + (bothMain ? kFleetRadius : kSquadRadius);
                if (bothMain && j < i) continue;  // 主艦隊同士は 1 組 1 回
                double dx = f.pos.x - o.pos.x, dy = f.pos.y - o.pos.y;
                double d = std::sqrt(dx * dx + dy * dy);
                if (d >= R) continue;
                // 同速の敵どうしは止まる（段階 48）。味方どうしは止めず押し分ける（並んで同じ点へ向かうと永久に止まるため。ML1）
                if (bothMain && o.team != f.team && o.speedLevel == f.speedLevel &&
                    distance(prevPos[i], prevPos[j]) >= R) {
                    o.pos = prevPos[i];
                    f.pos = prevPos[j];
                    moved = true;
                    continue;
                }
                double ux, uy, push;
                if (d < 1e-9) {
                    // 同位置: 乱数で決めた向きへ押し出す（実際の距離は 0）
                    const double ang = hashUnit(static_cast<unsigned>(o.id), static_cast<unsigned>(f.id), 0, 3) * 2.0 * kPi;
                    ux = std::cos(ang);
                    uy = std::sin(ang);
                    push = R + 1e-9;
                } else {
                    ux = dx / d;
                    uy = dy / d;
                    push = R - d + 1e-9;
                }
                if (!bothMain || o.speedLevel == f.speedLevel) {
                    if (bothMain) {
                        o.pos = clampToMap(Vec2{o.pos.x - ux * push / 2.0, o.pos.y - uy * push / 2.0});
                        f.pos = clampToMap(Vec2{f.pos.x + ux * push / 2.0, f.pos.y + uy * push / 2.0});
                    } else {
                        f.pos = clampToMap(Vec2{f.pos.x + ux * push, f.pos.y + uy * push});
                    }
                } else if (f.speedLevel > o.speedLevel) {
                    f.pos = clampToMap(Vec2{f.pos.x + ux * push, f.pos.y + uy * push});
                } else {
                    o.pos = clampToMap(Vec2{o.pos.x - ux * push, o.pos.y - uy * push});
                }
                moved = true;
            }
        }
        if (!moved) break;
    }
}

bool Battle::separateSquads() {
    const double minGap = 2.0 * kSquadRadius;
    bool moved = false;
    for (size_t i = 0; i < fleets_.size(); ++i) {
        Fleet& a = fleets_[i];
        if (!a.alive || a.index < 2 || a.hasDest || a.gathering) continue;
        for (size_t j = i + 1; j < fleets_.size(); ++j) {
            Fleet& b = fleets_[j];
            if (!b.alive || b.index < 2 || b.hasDest || b.gathering) continue;
            const double d = distance(a.pos, b.pos);
            if (d >= minGap) continue;
            double ux, uy;
            if (d < 1e-9) {
                // 同位置: 乱数で決めた向きへ押し出す
                const double ang = hashUnit(static_cast<unsigned>(a.id), static_cast<unsigned>(b.id), 0, 3) * 2.0 * kPi;
                ux = std::cos(ang);
                uy = std::sin(ang);
            } else {
                ux = (b.pos.x - a.pos.x) / d;
                uy = (b.pos.y - a.pos.y) / d;
            }
            const double half = (minGap - d + 1e-9) / 2.0;
            a.pos = clampToMap(Vec2{a.pos.x - ux * half, a.pos.y - uy * half});
            b.pos = clampToMap(Vec2{b.pos.x + ux * half, b.pos.y + uy * half});
            moved = true;
        }
    }
    return moved;
}

void Battle::mergeGatherers() {
    for (Fleet& f : fleets_) {
        if (!f.alive || !f.gathering) continue;
        const Fleet* main = nullptr;
        for (const Fleet& m : fleets_)
            if (m.alive && m.team == f.team && m.player == f.player && m.index == 1) main = &m;
        if (main == nullptr || distance(f.pos, main->pos) > config_.tune.fleetCircleRadius) continue;
        // 分隊は艦隊円に入ると消える（隻数・ミサイルは主艦隊に足さない）
        f.alive = false;
        f.ships = 0;
        f.gathering = false;
        f.ordered = false;
    }
}

void Battle::sinkOrphanSquads() {
    if (tickCount_ % kOrphanSinkIntervalTicks != 0) return;  // 連鎖の間隔（状態を持たず tick 数で決める）
    int budget[16] = {};  // 艦隊（team * 8 + player）ごとの、この回に沈める残りの数
    for (int& v : budget) v = kOrphanSinkPerStep;
    for (Fleet& f : fleets_) {
        if (!f.alive || f.index < 2) continue;
        const int key = (f.team & 1) * 8 + (f.player & 7);
        if (budget[key] <= 0) continue;
        bool flagshipAlive = false;
        for (const Fleet& m : fleets_)
            if (m.alive && m.index == 1 && m.team == f.team && m.player == f.player) flagshipAlive = true;
        if (flagshipAlive) continue;
        f.alive = false;
        f.ships = 0;
        f.hasDest = false;
        f.gathering = false;
        f.ordered = false;
        f.beamTarget = -1;
        events_.push_back(BattleEvent{BattleEventType::Destroyed, f.team, f.id, true});
        --budget[key];
    }
}

void Battle::recordHit(const Fleet& f) {
    events_.push_back(BattleEvent{BattleEventType::Hit, f.team, f.id});
    if (!f.alive) events_.push_back(BattleEvent{BattleEventType::Destroyed, f.team, f.id, f.index >= 2});
}

std::vector<BattleEvent> Battle::takeEvents() {
    std::vector<BattleEvent> r;
    r.swap(events_);
    return r;
}

void Battle::moveMissiles() {
    const double step = config_.tune.missileSpeed / static_cast<double>(kTicksPerSec);
    for (Missile& m : missiles_) {
        if (!m.alive) continue;
        if (!aliveId(m.targetFleetId)) {  // 目標が死亡
            m.alive = false;
            continue;
        }
        Fleet& t = fleets_[static_cast<size_t>(m.targetFleetId)];
        if (!m.lost && !isVisible(m.team, m.targetFleetId)) m.lost = true;
        double d = distance(m.pos, t.pos);
        if (d <= step) {  // 当たった分隊は 1 発で撃破
            m.pos = t.pos;
            m.alive = false;
            t.ships = 0;
            t.alive = false;
            t.relaunchAt = tickCount_ + kSquadRelaunchSeconds * kTicksPerSec;  // 撃破された枠は 20 秒、再発艦に使えない
            recordHit(t);
            continue;
        }
        const double want = std::atan2(t.pos.y - m.pos.y, t.pos.x - m.pos.x);
        if (m.lost) {
            const double maxTurn = kMissileLostTurnRate / kTicksPerSec;
            double diff = std::fmod(want - m.heading, 2.0 * kPi);
            if (diff > kPi) diff -= 2.0 * kPi;
            if (diff < -kPi) diff += 2.0 * kPi;
            m.heading += clampd(diff, -maxTurn, maxTurn);
            m.pos.x += std::cos(m.heading) * step;
            m.pos.y += std::sin(m.heading) * step;
        } else {
            m.heading = want;
            m.pos.x += (t.pos.x - m.pos.x) / d * step;
            m.pos.y += (t.pos.y - m.pos.y) / d * step;
        }
        m.travelled += step;
        // 迎撃: 撃った側から見た敵の生きている旗艦の艦隊円に入ったら消える
        bool intercepted = false;
        for (const Fleet& f : fleets_) {
            if (!f.alive || f.team == m.team || !isFlagship(f.index)) continue;
            if (distance(m.pos, f.pos) <= config_.tune.fleetCircleRadius) {
                m.alive = false;
                events_.push_back(BattleEvent{BattleEventType::MissileIntercepted, m.team, f.id, false, m.pos});
                intercepted = true;
                break;
            }
        }
        if (intercepted) continue;
        if (m.lost && m.travelled > config_.tune.missileRange + 10.0) m.alive = false;  // 誘導が弱まったミサイルだけ、飛距離の上限で消える
    }
}

// 1 tick 分の毎秒火力を与える。端数は beamCarry に繰り越す。
void Battle::hitByLaser(Fleet& shooter, Fleet& target) {
    const int perSec = laserPerSecond(config_.allocation[shooter.team].attack, config_.allocation[target.team].defense, config_.tune.laserMultiplier);
    // 撃つ旗艦の速度で火力が変わる（速度 0 が 1.0、速度 2 が 0.8、速度 4 が 0.6）。端数は beamCarry に繰り越す
    const int acc = shooter.beamCarry + static_cast<int>(perSec * laserSpeedFactor(shooter.speedLevel) + 1e-9);
    shooter.beamCarry = acc % kTicksPerSec;
    target.ships -= acc / kTicksPerSec;
    if (target.ships <= 0) {
        target.ships = 0;
        target.alive = false;
    }
    recordHit(target);
}

// レーザーは同じ tick に同時に当たる（ML1）: 撃てるか（生存・視界・射程）は、この tick で誰かが沈む前の状態で全員分決めてから当てる。
// 並び順で先に処理された側が相手を沈めて、撃ち返しを消すことがないようにする。
void Battle::processBeams() {
    std::vector<size_t> shooters;
    for (Fleet& f : fleets_) {
        if (f.beamTarget < 0) continue;
        if (!f.alive || !aliveId(f.beamTarget)) {
            f.beamTarget = -1;
            continue;
        }
        const Fleet& t = fleets_[static_cast<size_t>(f.beamTarget)];
        const bool visible = isVisible(f.team, t.id);
        if (!visible) events_.push_back(BattleEvent{BattleEventType::BeamLost, f.team, f.id});
        if (t.team == f.team || !visible || distance(f.pos, t.pos) > config_.tune.laserRange) {
            f.beamTarget = -1;
            continue;
        }
        shooters.push_back(static_cast<size_t>(f.id));
    }
    for (size_t i : shooters) {
        Fleet& f = fleets_[i];
        Fleet& t = fleets_[static_cast<size_t>(f.beamTarget)];
        if (t.alive) hitByLaser(f, t);  // 同じ tick にほかのレーザーで沈んだ相手には、重ねて当てない
    }
    for (size_t i : shooters) {
        Fleet& f = fleets_[i];
        if (!fleets_[static_cast<size_t>(f.beamTarget)].alive) f.beamTarget = -1;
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
    if (winner_ != -1 || tickCount_ < kTimeLimitSeconds * kTicksPerSec) return;
    // 時間切れ: チームの 1 人目の艦隊（★1-1）の隻数を比べる（段階 131）。同数は引き分け
    int ships[2] = {0, 0};
    for (const Fleet& f : fleets_)
        if (f.alive && f.player == 1 && isFlagship(f.index)) ships[f.team] += f.ships;
    winner_ = ships[0] > ships[1] ? 0 : ships[1] > ships[0] ? 1 : kDrawWinner;
}

bool Battle::setDestination(int fleetId, Vec2 dest) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    f.pace = 1.0;
    f.dest = clampToMap(dest);
    f.hasDest = true;
    f.gathering = false;
    f.followTarget = -1;
    applySquadSpeed(f, config_.tune.squadSpeed);
    return true;
}

bool Battle::orderFollow(int fleetId, int targetId) {
    if (!aliveId(fleetId) || !aliveId(targetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    const Fleet& t = fleets_[static_cast<size_t>(targetId)];
    if (t.team == f.team || !isVisible(f.team, targetId)) return false;
    f.pace = 1.0;
    f.followTarget = targetId;
    f.followLastSeen = t.pos;
    f.dest = clampToMap(t.pos);
    f.hasDest = true;
    f.gathering = false;
    applySquadSpeed(f, config_.tune.squadSpeed);
    return true;
}

void Battle::setPace(int fleetId, double pace) {
    if (aliveId(fleetId)) fleets_[static_cast<size_t>(fleetId)].pace = std::max(0.0, std::min(1.0, pace));
}

bool Battle::setSpeed(int fleetId, int level) {
    if (!aliveId(fleetId)) return false;
    if (fleets_[static_cast<size_t>(fleetId)].index >= 2) return false;  // 分隊の速度は固定
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    const int next = clampSpeed(level);
    f.speedLevel = next;
    return true;
}

bool Battle::isVisible(int viewerTeam, int fleetId) const {
    if (!aliveId(fleetId)) return false;
    const Fleet& target = fleets_[static_cast<size_t>(fleetId)];
    if (target.team == viewerTeam) return true;
    if (isPointVisible(viewerTeam, target.pos)) return true;
    // scan: 敵の視界内にいる敵（自分自身を含む）も見える
    return scanCheat_ && viewerTeam == 0 && target.team == 1 && isPointVisible(1, target.pos);
}

bool Battle::isPointVisible(int team, Vec2 p) const {
    for (const Fleet& f : fleets_) {
        if (f.alive && f.team == team && distance(f.pos, p) <= searchRadiusOf(f.id)) return true;
    }
    return false;
}

bool Battle::inOwnFleetCircle(int fleetId) const {
    if (!aliveId(fleetId)) return false;
    const Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    if (isFlagship(f.index)) return false;
    for (const Fleet& m : fleets_)
        if (m.alive && m.team == f.team && m.player == f.player && isFlagship(m.index) &&
            distance(f.pos, m.pos) <= searchRadiusOf(m.id))
            return true;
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
        if (d > config_.tune.missileRange || !isVisible(me.team, e.id)) continue;
        if (best == -1 || d < bestDist) {
            best = e.id;
            bestDist = d;
        }
    }
    return best;
}

bool Battle::canFireMissile(int fleetId) const {
    if (!aliveId(fleetId)) return false;
    const Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    return me.index < 2 && me.torpidLeft > 0;
}

bool Battle::isMissileTarget(const Fleet& me, int targetFleetId) const {
    if (!aliveId(targetFleetId)) return false;
    const Fleet& t = fleets_[static_cast<size_t>(targetFleetId)];
    if (t.team == me.team || isFlagship(t.index)) return false;  // ミサイルは分隊だけ
    return isVisible(me.team, targetFleetId) && distance(me.pos, t.pos) <= config_.tune.missileRange;
}

void Battle::launchMissile(Fleet& me, int targetFleetId) {
    const Fleet& t = fleets_[static_cast<size_t>(targetFleetId)];
    Missile nm{me.team, me.pos, targetFleetId, true};
    nm.shooterId = me.id;
    nm.heading = std::atan2(t.pos.y - me.pos.y, t.pos.x - me.pos.x);
    missiles_.push_back(nm);
    events_.push_back(BattleEvent{BattleEventType::MissileFired, me.team, me.id});
}

bool Battle::fireMissile(int fleetId, int targetFleetId) {
    if (!canFireMissile(fleetId)) return false;
    Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    if (!isMissileTarget(me, targetFleetId)) return false;
    launchMissile(me, targetFleetId);
    --me.torpidLeft;
    return true;
}

int Battle::fireMissileVolley(int fleetId, const std::vector<int>& targets) {
    if (!canFireMissile(fleetId)) return 0;
    Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    int fired = 0;
    for (auto it = targets.begin(); it != targets.end(); ++it) {
        if (std::find(targets.begin(), it, *it) != it || !isMissileTarget(me, *it)) continue;  // 重複は 1 回だけ
        launchMissile(me, *it);
        ++fired;
    }
    if (fired > 0) --me.torpidLeft;  // 何隻に撃っても消費は 1 回（段階 134）
    return fired;
}

bool Battle::fireCannon(int fleetId, int targetFleetId) {
    if (!aliveId(fleetId) || !aliveId(targetFleetId)) return false;
    Fleet& me = fleets_[static_cast<size_t>(fleetId)];
    const Fleet& t = fleets_[static_cast<size_t>(targetFleetId)];
    if (me.index >= 2 || t.team == me.team || !isFlagship(t.index)) return false;  // レーザーは旗艦だけ
    const double d = distance(me.pos, t.pos);
    if (!isVisible(me.team, targetFleetId) || d > config_.tune.laserRange) return false;
    me.beamTarget = targetFleetId;
    events_.push_back(BattleEvent{BattleEventType::CannonFired, me.team, fleetId});
    return true;
}

void Battle::stopCannon(int fleetId) {
    if (validId(fleetId)) fleets_[static_cast<size_t>(fleetId)].beamTarget = -1;
}

bool Battle::warpFleet(int fleetId, Vec2 pos) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    f.pos = clampToMap(pos);
    f.dest = f.pos;
    f.hasDest = false;
    f.followTarget = -1;
    return true;
}

void Battle::setOrdered(int fleetId, bool on) {
    if (aliveId(fleetId)) fleets_[static_cast<size_t>(fleetId)].ordered = on;
}

bool Battle::orderGather(int fleetId) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    f.pace = 1.0;
    if (f.index < 2) return false;
    bool mainAlive = false;
    for (const Fleet& m : fleets_)
        if (m.alive && m.team == f.team && m.player == f.player && m.index == 1) mainAlive = true;
    if (!mainAlive) return false;
    if (!f.gathering) {  // 集合前の指示・行動を覚える（集合中の出し直しでは上書きしない）
        f.preGatherSaved = true;
        f.preGatherHasDest = f.hasDest;
        f.preGatherDest = f.dest;
        f.preGatherFollow = f.followTarget;
        f.preGatherOrdered = f.ordered;
    }
    f.gathering = true;
    f.followTarget = -1;
    applySquadSpeed(f, config_.tune.squadSpeed);
    return true;
}

bool Battle::cancelGather(int fleetId) {
    if (!aliveId(fleetId)) return false;
    Fleet& f = fleets_[static_cast<size_t>(fleetId)];
    if (f.index < 2 || !f.gathering) return false;
    f.gathering = false;
    f.pace = 1.0;
    if (f.preGatherSaved) {
        f.hasDest = f.preGatherHasDest;
        f.dest = f.preGatherDest;
        const int t = f.preGatherFollow;
        const bool keep = t >= 0 && aliveId(t) && fleets_[static_cast<size_t>(t)].team != f.team;
        f.followTarget = keep ? t : -1;
        f.ordered = f.preGatherOrdered;
    } else {  // 記録がない（読み込み後など）: その場で止まって CPU に戻る
        f.hasDest = false;
        f.dest = f.pos;
        f.followTarget = -1;
        f.ordered = false;
    }
    f.preGatherSaved = false;
    applySquadSpeed(f, config_.tune.squadSpeed);
    return true;
}

int Battle::pendingSlots(int team, int player) const {
    int n = 0;
    for (const Fleet& f : fleets_)
        if (!f.alive && f.team == team && f.player == player && f.relaunchAt > tickCount_) ++n;
    return n;
}

bool Battle::splitSquadron(int fleetId, int count) {
    if (!aliveId(fleetId) || count < 1) return false;
    const Fleet parent = fleets_[static_cast<size_t>(fleetId)];
    if (!isFlagship(parent.index)) return false;  // 分隊から分隊は出せない（段階 130。段階 109 の「分隊からも発艦」を取り消し）

    int aliveCount = 0;
    int maxIndex = 0;
    for (const Fleet& f : fleets_) {
        if (f.team != parent.team || f.player != parent.player) continue;
        if (f.alive) ++aliveCount;
        maxIndex = std::max(maxIndex, f.index);
    }
    if (aliveCount + pendingSlots(parent.team, parent.player) + count > kMaxFleets) return false;

    for (int i = 0; i < count; ++i) {
        Fleet s = parent;
        s.id = static_cast<int>(fleets_.size());
        s.index = maxIndex + 1 + i;
        s.ships = 1;
        s.torpidLeft = 0;  // 分隊は TORPID を撃たない
        s.relaunchAt = 0;
        s.hasDest = false;
        s.gathering = false;
        s.ordered = false;
        s.speedLevel = 0;
        s.beamTarget = -1;
        s.beamCarry = 0;
        s.followTarget = -1;
        s.pace = 1.0;
        for (int trial = 0; trial < 32; ++trial) {  // 他人の旗艦に重ならない最初の点（なければ最後の候補）
            s.pos = spawnInCircle(parent.pos, config_.tune.fleetCircleRadius, tickCount_, parent.id, s.index, trial);
            bool clear = true;
            for (const Fleet& o : fleets_) {
                if (!o.alive || o.index != 1 || (o.team == parent.team && o.player == parent.player)) continue;
                if (distance(o.pos, s.pos) < kFleetRadius + kSquadRadius) { clear = false; break; }
            }
            if (clear) break;
        }
        s.dest = s.pos;
        fleets_.push_back(s);
    }
    return true;
}

}  // namespace tdos
