// CPU の行動原理（docs/plans/37-revision26.md）。コメントの①〜⑨は原理の番号（⑧は docs/plans/39-revision28.md、⑨は docs/plans/40-revision29.md、扇形の索敵と見張りの数は docs/plans/43-revision32.md）。乱数は使わず、同じ状態からは同じ動きになる。
#include "core/ai.h"

#include <algorithm>
#include <cmath>

#include "core/policy.h"
#include "core/rules.h"

namespace tdos {

namespace {

constexpr double kPi = 3.14159265358979323846;

constexpr int kUnitsPerLevel = 5;  // Lv が 1 上がるごとに増える艦隊の数
constexpr int kBaseUnits = 5;      // 旗艦を含む合計 = これ + kUnitsPerLevel × Lv（10・15・20）
constexpr int kFlagshipSpeed = 2;  // 最高速（4）の半分（段階 157 で速さが 2 倍になったので、CPU も今までの 2 倍の速さになる）
constexpr double kArriveRadius = 2.0 * kGridStep;  // 旗艦が中継点・本拠に着いたとみなす距離

// ⑩ 初動のお椀形（旗艦の前方の半楕円）。値は仮
constexpr double kBowlHalfWidthRatio = 0.45;  // 左右の広がり（マップ幅に対する割合）
constexpr double kBowlDepth = 1750.0;         // 中央のいちばん深い持ち場
constexpr double kBowlMinDepthRatio = 0.35;   // 持ち場の奥行きの下限（お椀の縁に対する割合）
constexpr double kBowlAdvanceRatio = 0.6;     // お椀が前へ進む速さ（分隊の速さに対する割合）
constexpr int kLiveSwitchTicks = 2 * kTicksPerSec;  // 追従する分隊を替えるまでの最短の間隔（2 秒）
constexpr double kPatrolArriveRadius = kGridStep;  // ③ 巡回の点に着いたとみなす距離

constexpr int kAttackDivisor = 3;  // ① 分隊の 1/3（切り捨て）が攻撃用、残りは陣形用

constexpr double kAttackViewRatio = 0.7;  // ② 敵旗艦を囲む距離（分隊の視界半径に対する割合）
constexpr double kWaitAhead = 420.0;      // ② 敵旗艦が不明なときに待つ、自旗艦の前方の距離
constexpr double kWaitSpacing = 140.0;    // ② 待つときの横の間隔

constexpr double kPatrolShift = 0.3;             // ③ 格子の中心からずらす量（マスの幅・高さに対する割合）

constexpr double kDetourMinRatio = 0.2;     // ④ 横へずらす量の下限（マップ幅に対する割合）
constexpr double kDetourSpreadRatio = 0.15; // ④ 下限に足す量の幅（同上）
constexpr double kDetourAlong = 0.5;        // ④ 中継点の前後位置（開始位置から敵の本拠までの割合）
constexpr int kDetourDeadlineTicks = 10 * kTicksPerSec;  // ④ これより後に判断を始めたら（ロードなど）遠回りしない

constexpr double kSuspectMergeRadius = 210.0;          // ⑥ これより近い地点は 1 つにまとめる
constexpr double kSuspectArriveRadius = 140.0;         // ⑥ 味方の分隊がここまで来て
constexpr double kSuspectClearRadius = 280.0;          // ⑥ この中に見える敵がいなければ忘れる
constexpr int kSuspectTicks = 60 * kTicksPerSec;       // ⑥ 忘れるまでの時間
constexpr int kMaxSuspects = 3;                        // ⑥ 覚える地点の数（古いものから捨てる）
constexpr double kSuspectFlagshipClearance = 210.0;    // ⑥ 旗艦の行き先をこれより近づけない

constexpr double kWatchViewRatio = 0.85;           // ⑦ 見張りの距離（分隊の視界半径に対する割合）
constexpr double kSightingArriveRadius = 105.0;    // ⑦ 最後に見た位置まで来ていなければ忘れる
constexpr int kSightingTicks = 90 * kTicksPerSec;  // ⑦ 忘れるまでの時間
constexpr size_t kWatchersPerFlagship = 2;         // ⑦ 3v3・5v5 で敵旗艦 1 隻へ向かわせる分隊の数（チーム全体）

constexpr double kInterceptViewRatio = 0.6;  // ⑤ 迎撃する距離（旗艦の視界半径に対する割合）

constexpr int kLaserHitTicks = 10 * kTicksPerSec;  // ⑨ 撃たれた向きを忘れるまでの時間
constexpr double kLaserScoutRatio = 0.6;           // ⑨ 分隊を送る距離（レーザー射程に対する割合）
constexpr double kLaserApproachRatio = 0.5;        // ⑨ 旗艦が近づく距離（同上）

constexpr double kLaserStandoffRatio = 0.9;  // 旗艦が敵旗艦へ近づく距離（レーザー射程に対する割合）

double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

const Fleet& fleetOf(const Battle& b, int id) { return b.fleets()[static_cast<size_t>(id)]; }

// center から toward の向きに radius 離れた点。
Vec2 pointToward(Vec2 center, Vec2 toward, double radius) {
    const double d = distance(center, toward);
    if (d < 1e-9) return Vec2{center.x + radius, center.y};
    return Vec2{center.x + (toward.x - center.x) / d * radius, center.y + (toward.y - center.y) / d * radius};
}

int flagshipOf(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && isFlagship(f.index)) return f.id;
    return -1;
}

void record(std::vector<AiCommand>* log, const Battle& b, int fleetId, AiCommandKind kind, Vec2 pos = Vec2{0.0, 0.0}, int arg = 0, double value = 0.0) {
    if (!log) return;
    const Fleet& f = fleetOf(b, fleetId);
    AiCommand c{b.tickCount(), f.team, f.player, fleetId, kind};
    c.x = pos.x;
    c.y = pos.y;
    c.arg = arg;
    c.value = value;
    log->push_back(c);
}

// ⑤ 旗艦の視界の 6 割より内側に入った敵分隊だけを、近い順にロック上限の数まで撃つ。
void fireMissiles(Battle& b, int id, const CpuOptions& opt = CpuOptions{}, std::vector<AiCommand>* log = nullptr) {
    const Fleet& me = fleetOf(b, id);
    const double reach = b.searchRadiusOf(id) * kInterceptViewRatio;
    std::vector<std::pair<double, int>> found;
    for (const Fleet& e : b.fleets()) {
        if (!e.alive || e.team == me.team || isFlagship(e.index)) continue;
        const double d = distance(me.pos, e.pos);
        if (d <= reach && d <= b.tune().missileRange) found.emplace_back(d, e.id);
    }
    if (opt.torpidMinTargets >= 2 && static_cast<int>(found.size()) < opt.torpidMinTargets) return;
    std::sort(found.begin(), found.end());
    const int cap = opt.torpidTargetCap >= 1 ? std::min(kMaxFleets, opt.torpidTargetCap) : b.tune().lockSquadMax;
    std::vector<int> targets;
    for (const auto& t : found) {
        if (static_cast<int>(targets.size()) >= cap) break;
        targets.push_back(t.second);
    }
    if (targets.empty()) return;
    record(log, b, id, AiCommandKind::Missile, Vec2{0.0, 0.0}, static_cast<int>(targets.size()));
    b.fireMissileVolley(id, targets);
}

// レーザー: 射程内に見える最寄りの敵旗艦へ撃つ。
void fireLaser(Battle& b, int id, std::vector<AiCommand>* log = nullptr) {
    const Fleet& me = fleetOf(b, id);
    int target = -1;
    double targetDist = 0.0;
    for (const Fleet& e : b.fleets()) {
        if (!e.alive || e.team == me.team || !isFlagship(e.index) || !b.isVisible(me.team, e.id)) continue;
        const double d = distance(me.pos, e.pos);
        if (d > b.tune().laserRange) continue;
        if (target == -1 || d < targetDist) {
            target = e.id;
            targetDist = d;
        }
    }
    if (target < 0) return;
    record(log, b, id, AiCommandKind::Cannon, Vec2{0.0, 0.0}, target);
    b.fireCannon(id, target);
}

// ③ 格子の slot 番目（全 total 個）の、マスの中の step 番目の巡回点。
Vec2 gridPoint(const Battle& b, int slot, int total, int step) {
    const int cols = std::max(1, static_cast<int>(std::ceil(std::sqrt(total * b.mapW() / b.mapH()))));
    const int rows = (total + cols - 1) / cols;
    const int row = slot / cols;
    const int inRow = row == rows - 1 ? total - row * cols : cols;
    const double cellW = b.mapW() / cols, cellH = b.mapH() / rows;
    static constexpr int kShift[5][2] = {{0, 0}, {-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    const int* shift = kShift[step % 5];
    return Vec2{b.mapW() * (slot % cols + 0.5) / inRow + shift[0] * kPatrolShift * cellW,
                cellH * (row + 0.5) + shift[1] * kPatrolShift * cellH};
}

// ④ 遠回りの向きと量を決める値。開戦時の設定と艦隊の id から作る。
unsigned detourSeed(const SetupConfig& c, int flagId, unsigned routeSeed) {
    unsigned h = 2166136261u;
    for (int v : {c.playersChoice, c.allocation.speed, c.allocation.defense, c.allocation.attack, flagId,
                  static_cast<int>(routeSeed)}) {
        h ^= static_cast<unsigned>(v);
        h *= 16777619u;
        h ^= h >> 15;
    }
    return h;
}

}  // namespace

int cpuUnitLimit(int level) { return kBaseUnits + kUnitsPerLevel * std::max(1, std::min(kConstrainedAiCount, level)); }

int cpuOpeningTicks(const Battle& b, int team) {
    const double toMiddle = b.allyBaseY() - b.mapH() / 2.0;  // 両チームとも中央から同じ距離で始まる
    return static_cast<int>(toMiddle / fleetSpeed(kFlagshipSpeed, b.speedStat(team)) * kTicksPerSec);
}

void runAutoFire(Battle& b, int team, int player) {
    const int id = flagshipOf(b, team, player);
    if (id >= 0) fireMissiles(b, id);
}

AiRunner::AiRunner(const SetupConfig& config) : config_(config), players_(playersFromChoice(config.playersChoice)) {}

void AiRunner::update(Battle& b, const std::set<int>& humanControlled) {
    if (b.tickCount() % kAiIntervalTicks != 0) return;
    observe(b, 1);
    observe(b, 0);
    if (players_ > 1) {
        assignWatchers(b, 1);
        assignWatchers(b, 0);
    }
    for (int p = 1; p <= players_; ++p) act(b, 1, p);
    for (int p = allyLeadCpu_ ? 1 : 2; p <= players_; ++p) act(b, 0, p, humanControlled.count(p) > 0);
}

// チームで共有する記憶（敵旗艦の位置、怪しい地点、撃たれた向き）を更新する。
void AiRunner::observe(const Battle& b, int team) {
    TeamMemory& mem = teams_[team];
    const int now = b.tickCount();

    auto reached = [&](Vec2 p, double radius, bool squadsOnly) {
        for (const Fleet& f : b.fleets())
            if (f.alive && f.team == team && (!squadsOnly || !isFlagship(f.index)) && distance(f.pos, p) <= radius)
                return true;
        return false;
    };

    // ⑦ 敵旗艦の最後の位置
    for (const Fleet& e : b.fleets()) {
        if (e.team == team || !isFlagship(e.index)) continue;
        if (!e.alive) {
            mem.flagships.erase(e.id);
        } else if (b.isVisible(team, e.id)) {
            mem.flagships[e.id] = Sighting{e.pos, now};
            mem.foundFlagship = true;
        } else {
            const auto it = mem.flagships.find(e.id);
            if (it != mem.flagships.end() &&
                (now - it->second.tick > kSightingTicks || reached(it->second.pos, kSightingArriveRadius, false)))
                mem.flagships.erase(it);
        }
    }

    // ⑨ 見えない敵にレーザーで撃たれた旗艦は、位置と敵への向きを覚える（距離は覚えない）
    for (const Fleet& e : b.fleets()) {
        if (!e.alive || e.team == team || e.beamTarget < 0 || b.isVisible(team, e.id)) continue;
        const Fleet& hit = fleetOf(b, e.beamTarget);
        if (!hit.alive || hit.team != team || !isFlagship(hit.index)) continue;
        const Vec2 toShooter{e.pos.x - hit.pos.x, e.pos.y - hit.pos.y};
        mem.laserHits[hit.id] = LaserHit{hit.pos, pointToward(Vec2{0.0, 0.0}, toShooter, 1.0), now};
        mem.foundFlagship = true;
    }
    for (auto it = mem.laserHits.begin(); it != mem.laserHits.end();)
        it = now - it->second.tick > kLaserHitTicks ? mem.laserHits.erase(it) : std::next(it);

    // ⑥ 前回生きていた分隊が撃破されていたら、その位置を覚える（合流で消えた分隊は除く）
    for (const auto& entry : mem.squads) {
        const Fleet& f = fleetOf(b, entry.first);
        const SquadTrace& last = entry.second;
        if (f.alive || last.gathering) continue;
        const int flag = flagshipOf(b, team, f.player);
        if (flag >= 0 && distance(fleetOf(b, flag).pos, last.pos) <= b.searchRadiusOf(flag)) continue;
        auto near = [&](const Suspect& s) { return distance(s.pos, last.pos) < kSuspectMergeRadius; };
        mem.suspects.erase(std::remove_if(mem.suspects.begin(), mem.suspects.end(), near), mem.suspects.end());
        mem.suspects.push_back(Suspect{last.pos, now});
    }
    mem.squads.clear();
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && !isFlagship(f.index)) mem.squads[f.id] = SquadTrace{f.pos, f.gathering};

    auto cleared = [&](const Suspect& s) {
        if (now - s.tick > kSuspectTicks) return true;
        if (!reached(s.pos, kSuspectArriveRadius, true)) return false;
        for (const Fleet& e : b.fleets())
            if (e.alive && e.team != team && distance(e.pos, s.pos) <= kSuspectClearRadius && b.isVisible(team, e.id))
                return false;
        return true;
    };
    mem.suspects.erase(std::remove_if(mem.suspects.begin(), mem.suspects.end(), cleared), mem.suspects.end());
    while (static_cast<int>(mem.suspects.size()) > kMaxSuspects) mem.suspects.erase(mem.suspects.begin());
}

// ⑦ 3v3・5v5: 分かっている敵旗艦ごとに、近い CPU の分隊を決まった数だけ割り当てる。撃破されたら補充する。
void AiRunner::assignWatchers(const Battle& b, int team) {
    TeamMemory& mem = teams_[team];
    for (auto it = mem.watchers.begin(); it != mem.watchers.end();)
        it = mem.flagships.count(it->first) ? std::next(it) : mem.watchers.erase(it);
    std::set<int> busy;
    for (auto& w : mem.watchers) {
        auto gone = [&](int id) { return !fleetOf(b, id).alive || fleetOf(b, id).ordered; };
        w.second.erase(std::remove_if(w.second.begin(), w.second.end(), gone), w.second.end());
        busy.insert(w.second.begin(), w.second.end());
    }
    for (const auto& s : mem.flagships) {
        std::vector<int>& list = mem.watchers[s.first];
        while (list.size() < kWatchersPerFlagship) {
            int best = -1;
            for (const Fleet& f : b.fleets()) {
                const bool cpu = team == 1 || allyLeadCpu_ || f.player >= 2;
                if (!f.alive || f.team != team || !cpu || isFlagship(f.index) || f.ordered || busy.count(f.id)) continue;
                if (best < 0 || distance(f.pos, s.second.pos) < distance(fleetOf(b, best).pos, s.second.pos)) best = f.id;
            }
            if (best < 0) break;
            list.push_back(best);
            busy.insert(best);
        }
    }
}

// ① 分隊を攻撃用と陣形用に分ける。撃破された分の役割は、出し直した分隊が引き継ぐ。
void AiRunner::assignRoles(const Battle& b, CpuMemory& mem, const std::vector<int>& squads, int attackCount) const {
    for (auto it = mem.roles.begin(); it != mem.roles.end();)
        it = fleetOf(b, it->first).alive ? std::next(it) : mem.roles.erase(it);
    auto used = [&](bool attack, int slot) {
        for (const auto& r : mem.roles)
            if (r.second.attack == attack && r.second.slot == slot) return true;
        return false;
    };
    for (int id : squads) {
        if (mem.roles.count(id)) continue;
        int slot = 0;
        while (slot < attackCount && used(true, slot)) ++slot;
        const bool attack = slot < attackCount;
        if (!attack) {
            slot = 0;
            while (used(false, slot)) ++slot;
        }
        mem.roles[id] = Role{attack, slot};
    }
}

// 敵旗艦が分からないときの旗艦の行き先。④ 中継点 → 敵の本拠 → 自陣の中央 → 敵の本拠 …（すれ違いの探し直し）
Vec2 AiRunner::routeGoal(const Battle& b, CpuMemory& mem, const Fleet& flag) const {
    const double enemyY = flag.team == 0 ? b.enemyBaseY() : b.allyBaseY();
    const double homeY = flag.team == 0 ? b.allyBaseY() : b.enemyBaseY();
    if (mem.route < 0) {
        const unsigned seed = detourSeed(config_, flag.id, routeSeed_);
        const double shift = b.mapW() * (kDetourMinRatio + kDetourSpreadRatio * ((seed >> 1) % 101) / 100.0);
        double x = flag.pos.x + ((seed & 1u) ? shift : -shift);
        if (x < 0.0 || x > b.mapW()) x = 2.0 * flag.pos.x - x;  // マップの外なら反対側へ
        mem.waypoint = Vec2{x, flag.pos.y + (enemyY - flag.pos.y) * kDetourAlong};
        mem.route = b.tickCount() <= kDetourDeadlineTicks ? 0 : 1;
    }
    const Vec2 goals[3] = {mem.waypoint, Vec2{b.mapW() / 2.0, enemyY}, Vec2{b.mapW() / 2.0, homeY}};
    if (distance(flag.pos, goals[mem.route]) <= kArriveRadius) mem.route = mem.route == 1 ? 2 : 1;
    return goals[mem.route];
}

void AiRunner::act(Battle& b, int team, int player, bool flagshipHuman) {
    const int flagId = flagshipOf(b, team, player);
    if (flagId < 0) return;
    int limit = cpuUnitLimit((team == 0 ? config_.allyAi : config_.enemyAi) + 1);
    if (options_[team].unitLimit > 0) limit = std::min(kMaxFleets, options_[team].unitLimit);

    // 撃破された分隊は、合計の上限まで旗艦から出し直す（旗艦をユーザーが操作中は出さない）
    int alive = 0;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player) ++alive;
    if (!flagshipHuman) {
        const int n = std::min(limit - alive, kMaxFleets - alive - b.pendingSlots(team, player));
        if (n >= 1) {
            record(log_, b, flagId, AiCommandKind::Split, Vec2{0.0, 0.0}, n);
            b.splitSquadron(flagId, n);
        }
    }

    std::vector<int> squads;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && !isFlagship(f.index)) squads.push_back(f.id);

    CpuMemory& mem = cpus_[flagId];
    const int squadTotal = limit - 1;
    const int attackCount = squadTotal / kAttackDivisor;
    assignRoles(b, mem, squads, attackCount);

    if (!flagshipHuman) {  // 旗艦をユーザーが操作中は、速度・武器を CPU は決めない
        if (!fleetOf(b, flagId).ordered) {
            const int fs = options_[team].flagshipSpeed >= 1 ? std::min(kMaxSpeed, options_[team].flagshipSpeed) : kFlagshipSpeed;
            record(log_, b, flagId, AiCommandKind::Speed, Vec2{0.0, 0.0}, fs);
            b.setSpeed(flagId, fs);
        }
        fireMissiles(b, flagId, options_[team], log_);
        fireLaser(b, flagId, log_);
    }

    const TeamMemory& know = teams_[team];
    const Fleet& flag = fleetOf(b, flagId);

    // ⑦ 狙う敵旗艦: 見えているものを優先し、その中で自旗艦に近いもの
    bool known = false, visible = false;
    Vec2 target{0.0, 0.0};
    for (const auto& s : know.flagships) {
        const bool v = b.isVisible(team, s.first);
        if (known && (visible > v || (visible == v && distance(flag.pos, s.second.pos) >= distance(flag.pos, target))))
            continue;
        known = true;
        visible = v;
        target = s.second.pos;
    }

    // 人間が指示中の艦隊（ordered）には移動の命令を出さない
    std::vector<int> free;
    for (int id : squads)
        if (!fleetOf(b, id).ordered) free.push_back(id);
    // Lv4 は従来どおり、分隊へ制約なしに指示を出す。Lv1〜3 は分隊への指示を、ユーザーと同じ「移動地点の指定」だけにする。
    // 遠くへ向かっている最中の分隊の行き先を変えてよいのは、脳ごとに 1 つ（live。長押しの追従に相当）。
    // live を別の分隊に替えるには kLiveSwitchTicks（人間の選び直し）だけ空ける。ほかの分隊は着く直前か、着いて止まってから次の行き先をもらう。
    bool tookLive = false;  // この判断で live を替えたか（同じ判断で 2 つ目を動かさない）
    const bool classic = (team == 0 ? config_.allyAi : config_.enemyAi) >= kConstrainedAiCount;
    // 行き先を変えてよいか（Lv1〜3 の制約。変えてよいなら live の持ち主を更新する）
    auto canRedirect = [&](int id) {
        const Fleet& f = fleetOf(b, id);
        if (classic || !f.hasDest || f.gathering || distance(f.pos, f.dest) <= kPatrolArriveRadius) return true;
        const bool holding = mem.live == id && b.tickCount() < mem.liveUntil;
        if (holding) return true;
        const bool vacant = mem.live < 0 || !fleetOf(b, mem.live).alive || b.tickCount() >= mem.liveUntil;
        if (!vacant || tookLive) return false;
        mem.live = id;
        mem.liveUntil = b.tickCount() + kLiveSwitchTicks;
        tookLive = true;
        return true;
    };
    auto aim = [&](int id, Vec2 p) {
        if (!canRedirect(id)) return;
        record(log_, b, id, AiCommandKind::Destination, p);
        b.setDestination(id, p);
    };
    auto sendNearest = [&](Vec2 p, bool allowAttack, double standoff) {
        int best = -1;
        for (const bool attack : {false, true}) {  // 陣形用を先に使う
            if (attack && (best >= 0 || !allowAttack)) break;
            for (int id : free)
                if (mem.roles[id].attack == attack &&
                    (best < 0 || distance(fleetOf(b, id).pos, p) < distance(fleetOf(b, best).pos, p)))
                    best = id;
        }
        if (best < 0) return;
        aim(best, standoff > 0.0 ? pointToward(p, fleetOf(b, best).pos, standoff) : p);
        free.erase(std::find(free.begin(), free.end(), best));
    };

    // ⑦ いちばん近い陣形用が敵旗艦を見張る。見失ったら最後に見えた位置へ
    const double view = b.tune().squadSearchRadius;
    const bool multi = players_ > 1;
    if (multi) {
        for (const auto& w : know.watchers) {
            const Vec2 p = know.flagships.at(w.first).pos;
            const bool seen = b.isVisible(team, w.first);
            for (int id : w.second) {
                const auto it = std::find(free.begin(), free.end(), id);
                if (it == free.end()) continue;
                aim(id, seen ? pointToward(p, fleetOf(b, id).pos, view * kWatchViewRatio) : p);
                free.erase(it);
            }
        }
    } else if (known) {
        sendNearest(target, false, visible ? view * kWatchViewRatio : 0.0);
    }
    // ⑨ 敵旗艦が分からなければ、撃たれた向き（自旗艦に近いもの）へ分隊を向ける
    const LaserHit* hit = nullptr;
    if (!known)
        for (const auto& h : know.laserHits)
            if (!hit || distance(flag.pos, h.second.pos) < distance(flag.pos, hit->pos)) hit = &h.second;
    auto alongHit = [&](double ratio) {
        const double d = b.tune().laserRange * ratio;
        return Vec2{hit->pos.x + hit->dir.x * d, hit->pos.y + hit->dir.y * d};
    };
    if (hit) sendNearest(alongHit(kLaserScoutRatio), true, 0.0);
    // ⑥ 怪しい地点へ、空いている分隊を向ける
    for (const Suspect& s : know.suspects) {
        bool watched = false;  // 見張りがいる敵旗艦の周りには追加で送らない
        for (const auto& w : know.watchers)
            if (distance(s.pos, know.flagships.at(w.first).pos) <= view + kSuspectClearRadius) watched = true;
        if (!watched) sendNearest(s.pos, !known, 0.0);
    }

    const double forward = team == 0 ? -1.0 : 1.0;
    // ③ 巡回点に着いたら、待たずに次の点へ
    auto patrol = [&](int id, int slot, int total) {
        int& step = mem.patrol[id];
        Vec2 p = gridPoint(b, slot, total, step);
        if (distance(fleetOf(b, id).pos, p) <= kPatrolArriveRadius) p = gridPoint(b, slot, total, ++step);
        aim(id, p);
    };
    // ③ 陣形用の格子は、同じチームの CPU で分け合う
    const bool leadIsHuman = team == 0 && !allyLeadCpu_;  // 味方の player 1 をユーザーの艦隊として飛ばすか
    const int cpuCount = leadIsHuman ? players_ - 1 : players_;
    const int cpuOrder = leadIsHuman ? player - 2 : player - 1;
    const int gridTotal = (squadTotal - attackCount) * cpuCount;
    // 初動は、敵旗艦を見つけるか、旗艦がマップ中央に着くおおよその時間が過ぎるまで
    const bool opening = !know.foundFlagship && b.tickCount() < cpuOpeningTicks(b, team);
    // ⑩ お椀の基準点は開始の高さから前へ進む
    const double startY = team == 0 ? b.allyBaseY() : b.enemyBaseY();
    const double depth = std::min(kBowlDepth, std::fabs(b.enemyBaseY() - b.allyBaseY()) * 0.5);
    const double advance = kBowlAdvanceRatio * b.tune().squadSpeed * fleetSpeed(1, b.speedStat(team)) *
                           b.tickCount() / kTicksPerSec;
    // ⑪ 敵の視界を把握するため、見張りなどで手がふさがっていない攻撃用の分隊は、見えている敵の分隊を（敵旗艦が優先。旗艦が分かっている間は旗艦の見張りが先）
    // 1 隻ずつ追従する。見えなくなったらふだんの動きに戻る。
    std::set<int> chased;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.index >= 2 && f.followTarget >= 0) chased.insert(f.followTarget);
    auto chaseSquad = [&](int id) {
        const Fleet& me = fleetOf(b, id);
        if (me.followTarget >= 0 && fleetOf(b, me.followTarget).alive && b.isVisible(team, me.followTarget)) return true;  // 追従を続ける
        int best = -1;
        for (const Fleet& e : b.fleets()) {
            if (!e.alive || e.team == team || e.index < 2 || chased.count(e.id) || !b.isVisible(team, e.id)) continue;
            if (best < 0 || distance(me.pos, e.pos) < distance(me.pos, fleetOf(b, best).pos)) best = e.id;
        }
        if (best < 0 || !canRedirect(id)) return false;
        record(log_, b, id, AiCommandKind::Follow, Vec2{0.0, 0.0}, best);
        if (!b.orderFollow(id, best)) return false;
        chased.insert(best);
        return true;
    };
    for (int id : free) {
        const Role role = mem.roles[id];
        // ⑩ 初動: チームの分隊でお椀の内側を分け合い、形を保って前へ進む
        if (opening) {
            const int total = squadTotal * cpuCount;
            const int k = ((role.attack ? role.slot : attackCount + role.slot) * cpuCount + cpuOrder) % total;
            const double u = 2.0 * (k + 0.5) / total - 1.0;  // 左右の位置（-1〜1）
            const double spread = std::fmod((k + 1) * 0.6180339887, 1.0);  // 奥行きをばらけさせる
            const double ahead = depth * std::sqrt(1.0 - u * u) *
                                 (kBowlMinDepthRatio + (1.0 - kBowlMinDepthRatio) * spread);
            aim(id, Vec2{b.mapW() * (0.5 + kBowlHalfWidthRatio * u), startY + forward * (advance + ahead)});
            continue;
        }
        if (role.attack && (multi || !known) && chaseSquad(id)) continue;
        if (!role.attack) {
            patrol(id, (role.slot * cpuCount + cpuOrder) % gridTotal, gridTotal);
        } else if (multi && known) {  // 見張りでない攻撃用は索敵を続ける
            const int total = attackCount * cpuCount;
            patrol(id, (role.slot * cpuCount + cpuOrder) % total, total);
        } else if (!known) {  // ② 旗艦の前方で待つ
            const double side = (role.slot - (attackCount - 1) / 2.0) * kWaitSpacing;
            aim(id, Vec2{flag.pos.x + side, flag.pos.y + forward * kWaitAhead});
        } else if (visible) {  // ② 敵旗艦を囲んで視界を保つ
            const double angle = 2.0 * kPi * role.slot / attackCount;
            const double r = view * kAttackViewRatio;
            aim(id, Vec2{target.x + r * std::cos(angle), target.y + r * std::sin(angle)});
        } else {
            aim(id, target);
        }
    }

    if (!flagshipHuman && !flag.ordered) {
        Vec2 goal;
        if (known) {  // 敵旗艦の位置が分かれば、遠回りより接近を優先する
            bool leaderKeepsAway = false;  // 試し用: 大将は、ほかの味方の旗艦が生きている間、距離を保つ
            if (options_[team].leaderStandoffRatio > 0.0 && players_ > 1 && player == 1)
                for (const Fleet& f : b.fleets())
                    if (f.alive && f.team == team && f.player != 1 && isFlagship(f.index)) leaderKeepsAway = true;
            if (leaderKeepsAway) {
                goal = pointToward(target, flag.pos, b.tune().laserRange * options_[team].leaderStandoffRatio);
            } else {
                const double standoff = b.tune().laserRange * kLaserStandoffRatio;
                goal = distance(flag.pos, target) > standoff ? pointToward(target, flag.pos, standoff) : flag.pos;
            }
            mem.route = 1;
        } else {
            if (hit) {  // ⑨ 撃たれた向きへ近づいて、撃ち返す準備をする
                goal = alongHit(kLaserApproachRatio);
                mem.route = 1;
            } else {
                goal = routeGoal(b, mem, flag);
            }
            // ⑥ 怪しい地点にはまっすぐ突っ込まない
            for (const Suspect& s : know.suspects)
                if (distance(goal, s.pos) < kSuspectFlagshipClearance)
                    goal = pointToward(s.pos, flag.pos, kSuspectFlagshipClearance);
        }
        record(log_, b, flagId, AiCommandKind::Destination, goal);
        b.setDestination(flagId, goal);
    }

    // ⑧ 初動の間は後退しない。前の判断から残った行き先も、いまの位置より後ろなら直す
    if (opening) for (const Fleet& f : b.fleets()) {
        if (!f.alive || f.team != team || f.player != player || !f.hasDest || f.ordered) continue;
        if ((f.dest.y - f.pos.y) * forward < 0.0) {
            const Vec2 fixed{f.dest.x, f.pos.y};
            record(log_, b, f.id, AiCommandKind::Destination, fixed);
            b.setDestination(f.id, fixed);  // 行き先を後ろから手前へ直すだけ（追従ではない）
        }
    }

    const bool residual = policy_[team] && isResidualPolicy(*policy_[team]);
    if (policy_[team] && !residual) applyPolicy(b, team, player, known, target);

    // Lv4: 分隊は、次の判断でちょうど行き先に着く速さにする（先に着いて止まり、また動くのを繰り返さない）
    if (classic) {
        const double reachPerDecision = b.tune().squadSpeed * fleetSpeed(1, b.speedStat(team)) * kAiIntervalTicks / kTicksPerSec;
        for (const Fleet& f : b.fleets())
            if (f.alive && f.team == team && f.player == player && !isFlagship(f.index) && f.hasDest && !f.ordered && !f.gathering && f.followTarget < 0)
            {
                const double pace = std::min(1.0, distance(f.pos, f.dest) / reachPerDecision);  // Battle::setPace と同じ上限
                record(log_, b, f.id, AiCommandKind::Pace, Vec2{0.0, 0.0}, 0, pace);
                b.setPace(f.id, pace);
            }
    }

    // 残差の方策は、CPU の命令（速さの倍率を含む）がそろったあとにずらす。ずらした分隊の倍率は setDestination で 1 に戻る
    if (residual) applyPolicy(b, team, player, known, target);
}

// 方策による上書き。CPU の指示が終わったあとに、旗艦と ordered でない各分隊へ 1 回だけ行う。
// 残差の方策は、追従中の分隊も対象にしない。
void AiRunner::applyPolicy(Battle& b, int team, int player, bool known, Vec2 target) {
    const int flagId = flagshipOf(b, team, player);
    if (flagId < 0) return;
    const Policy& policy = *policy_[team];
    const bool residual = isResidualPolicy(policy);
    const std::vector<double> base = tdos::observe(b, team, player);
    const Vec2 flagPos = fleetOf(b, flagId).pos;
    std::vector<int> squads;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == team && f.player == player && !isFlagship(f.index) && !f.ordered &&
            !(residual && f.followTarget >= 0))
            squads.push_back(f.id);
    for (int id : squads) {
        const Fleet& me = fleetOf(b, id);
        int nearest = -1;  // いちばん近い、見えている敵分隊
        for (const Fleet& e : b.fleets()) {
            if (!e.alive || e.team == team || isFlagship(e.index) || !b.isVisible(team, e.id)) continue;
            if (nearest < 0 || distance(me.pos, e.pos) < distance(me.pos, fleetOf(b, nearest).pos)) nearest = e.id;
        }
        std::vector<double> input = base;
        input.push_back((flagPos.x - me.pos.x) / b.mapW());
        input.push_back((flagPos.y - me.pos.y) / b.mapH());
        input.push_back(nearest >= 0 ? (fleetOf(b, nearest).pos.x - me.pos.x) / b.mapW() : 0.0);
        input.push_back(nearest >= 0 ? (fleetOf(b, nearest).pos.y - me.pos.y) / b.mapH() : 0.0);
        if (residual) {
            shiftDestination(b, id, policyForward(policy, input));
            continue;
        }
        switch (policyMode(policy, input)) {
            case 1:
                if (nearest >= 0) {
                    record(log_, b, id, AiCommandKind::Follow, Vec2{0.0, 0.0}, nearest);
                    b.orderFollow(id, nearest);
                }
                break;
            case 2:
                if (known) {
                    record(log_, b, id, AiCommandKind::Destination, target);
                    b.setDestination(id, target);
                }
                break;
            case 3:
                record(log_, b, id, AiCommandKind::Destination, flagPos);
                b.setDestination(id, flagPos);
                break;
            default:
                break;
        }
    }
}

// CPU が決めた行き先を (tanh(ox), tanh(oy)) × kResidualRange だけずらす。
// 前にずらした値のまま CPU が変えていなければ、ずらす前の値を基準にする（積み重ならない）。
void AiRunner::shiftDestination(Battle& b, int id, const std::vector<double>& output) {
    const Fleet& f = fleetOf(b, id);
    const Vec2 current = f.hasDest ? f.dest : f.pos;
    Vec2 base = current;
    const auto it = shifts_.find(id);
    if (f.hasDest && it != shifts_.end() && current.x == it->second.shifted.x && current.y == it->second.shifted.y)
        base = it->second.base;
    const Vec2 shifted{std::max(0.0, std::min(b.mapW(), base.x + std::tanh(output[0]) * kResidualRange)),
                       std::max(0.0, std::min(b.mapH(), base.y + std::tanh(output[1]) * kResidualRange))};
    shifts_[id] = Shift{base, shifted};
    if (shifted.x == current.x && shifted.y == current.y) return;
    record(log_, b, id, AiCommandKind::Destination, shifted);
    const double pace = f.pace;  // setDestination は pace を 1 に戻すので、CPU が決めた速さを保つ
    b.setDestination(id, shifted);
    b.setPace(id, pace);
}

std::vector<double> observe(const Battle& b, int team, int player) {
    std::vector<double> o(kObservationSize, 0.0);
    o[0] = static_cast<double>(b.tickCount()) / (static_cast<double>(kTimeLimitSeconds) * kTicksPerSec);
    const int flagId = flagshipOf(b, team, player);
    if (flagId < 0) return o;
    const Fleet& me = fleetOf(b, flagId);
    const double w = b.mapW(), h = b.mapH();
    o[1] = me.pos.x / w;
    o[2] = me.pos.y / h;
    const int total = b.tune().torpidCount;
    o[3] = total > 0 ? static_cast<double>(me.torpidLeft) / total : 0.0;

    std::vector<std::pair<double, int>> squads, enemies;  // (旗艦からの距離, id)。id 昇順に走るので、同距離は id 順
    for (const Fleet& f : b.fleets()) {
        if (!f.alive) continue;
        if (f.team == team) {
            if (f.player == player && !isFlagship(f.index)) squads.emplace_back(distance(me.pos, f.pos), f.id);
        } else if (b.isVisible(team, f.id)) {
            enemies.emplace_back(distance(me.pos, f.pos), f.id);
        }
    }
    std::stable_sort(squads.begin(), squads.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
    std::stable_sort(enemies.begin(), enemies.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
    for (int i = 0; i < kObsSquads && i < static_cast<int>(squads.size()); ++i) {
        const Fleet& f = fleetOf(b, squads[static_cast<size_t>(i)].second);
        o[static_cast<size_t>(4 + 3 * i)] = (f.pos.x - me.pos.x) / w;
        o[static_cast<size_t>(5 + 3 * i)] = (f.pos.y - me.pos.y) / h;
        o[static_cast<size_t>(6 + 3 * i)] = 1.0;
    }
    const int base = 4 + 3 * kObsSquads;
    for (int i = 0; i < kObsEnemies && i < static_cast<int>(enemies.size()); ++i) {
        const Fleet& f = fleetOf(b, enemies[static_cast<size_t>(i)].second);
        o[static_cast<size_t>(base + 3 * i)] = (f.pos.x - me.pos.x) / w;
        o[static_cast<size_t>(base + 1 + 3 * i)] = (f.pos.y - me.pos.y) / h;
        o[static_cast<size_t>(base + 2 + 3 * i)] = isFlagship(f.index) ? 1.0 : 0.5;
    }
    return o;
}

}  // namespace tdos
