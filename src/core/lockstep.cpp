#include "core/lockstep.h"

#include <cstring>

#include "core/battle_log.h"
#include "core/view.h"

namespace tdos {

namespace {

struct Hasher {
    uint64_t h = 1469598103934665603ULL;
    void byte(unsigned char c) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    void raw(const void* p, size_t n) {
        const unsigned char* c = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) byte(c[i]);
    }
    void i(int x) {
        const int32_t v = x;
        raw(&v, sizeof v);
    }
    void b(bool x) { byte(x ? 1 : 0); }
    void d(double x) {
        uint64_t u;
        std::memcpy(&u, &x, 8);
        raw(&u, 8);
    }
    void v(Vec2 p) {
        d(p.x);
        d(p.y);
    }
};

void putU32(std::vector<unsigned char>& v, uint32_t x) {
    for (int k = 0; k < 4; ++k) v.push_back(static_cast<unsigned char>((x >> (8 * k)) & 0xFF));
}
void putU64(std::vector<unsigned char>& v, uint64_t x) {
    for (int k = 0; k < 8; ++k) v.push_back(static_cast<unsigned char>((x >> (8 * k)) & 0xFF));
}
uint32_t getU32(const std::vector<unsigned char>& v, size_t p) {
    uint32_t x = 0;
    for (int k = 0; k < 4; ++k) x |= static_cast<uint32_t>(v[p + static_cast<size_t>(k)]) << (8 * k);
    return x;
}

constexpr unsigned char kMsgOps = 1, kMsgSum = 2, kMsgChat = 3, kMsgRematch = 4, kMsgLeave = 5;
constexpr size_t kChatQueueMax = 50;

}  // namespace

uint64_t battleChecksum(const Battle& b) {
    const BattleSnapshot s = b.snapshot();
    Hasher h;
    h.i(s.tickCount);
    h.i(s.winner);
    const BattleConfig& c = s.config;
    h.i(c.playersPerTeam);
    for (int t = 0; t < 2; ++t) {
        h.i(c.allocation[t].speed);
        h.i(c.allocation[t].defense);
        h.i(c.allocation[t].attack);
    }
    const WeaponTuning& w = c.tune;
    h.i(w.laserMultiplier);
    h.i(w.laserRange);
    h.i(w.missileRange);
    h.i(w.torpidCount);
    h.i(w.missileSpeed);
    h.i(w.fleetCircleRadius);
    h.i(w.fleetSearchRadius);
    h.i(w.squadSearchRadius);
    h.i(w.lockSquadMax);
    h.i(w.squadSpeed);
    h.d(c.mapWidth);
    h.d(c.mapHeight);
    h.i(c.startSpeed);
    h.i(static_cast<int>(s.fleets.size()));
    for (const Fleet& f : s.fleets) {
        h.i(f.id);
        h.i(f.team);
        h.i(f.player);
        h.i(f.index);
        h.i(f.ships);
        h.v(f.pos);
        h.v(f.dest);
        h.b(f.hasDest);
        h.i(f.speedLevel);
        h.b(f.alive);
        h.i(f.torpidLeft);
        h.i(f.relaunchAt);
        h.d(f.heading);
        h.b(f.gathering);
        h.b(f.ordered);
        h.i(f.beamTarget);
        h.i(f.beamCarry);
        h.d(f.pace);
        h.i(f.followTarget);
        h.v(f.followLastSeen);
        h.b(f.preGatherSaved);
        h.b(f.preGatherHasDest);
        h.v(f.preGatherDest);
        h.i(f.preGatherFollow);
        h.b(f.preGatherOrdered);
    }
    h.i(static_cast<int>(s.missiles.size()));
    for (const Missile& m : s.missiles) {
        h.i(m.team);
        h.v(m.pos);
        h.i(m.targetFleetId);
        h.b(m.alive);
        h.d(m.heading);
        h.b(m.lost);
        h.d(m.travelled);
        h.i(m.shooterId);
    }
    return h.h;
}

MemoryLink::MemoryLink() {
    a_.peer = &b_;
    b_.peer = &a_;
    a_.hold = &hold_;
    b_.hold = &hold_;
}

void MemoryLink::hold(bool on) {
    hold_ = on;
    if (on) return;
    for (Side* s : {&a_, &b_}) {
        for (auto& m : s->held) s->peer->inbox.push_back(std::move(m));
        s->held.clear();
    }
}

void MemoryLink::Side::send(const std::vector<unsigned char>& message) {
    if (*hold) held.push_back(message);
    else peer->inbox.push_back(message);
}

bool MemoryLink::Side::receive(std::vector<unsigned char>& message) {
    if (inbox.empty()) return false;
    message = std::move(inbox.front());
    inbox.pop_front();
    return true;
}

LockstepSession::LockstepSession(Battle& battle, int myTeam, Transport& transport)
    : battle_(battle), team_(myTeam), tr_(transport) {}

void LockstepSession::queue(const Command& c) { queue_.push_back(c); }

void LockstepSession::sendChat(const std::string& utf8) {
    const std::string body = sanitizeChat(utf8);
    if (body.empty()) return;
    std::vector<unsigned char> m{kMsgChat};
    m.insert(m.end(), body.begin(), body.end());
    tr_.send(m);
}

void LockstepSession::sendRematch() {
    iWantRematch_ = true;
    tr_.send({kMsgRematch});
}

void LockstepSession::sendLeave() { tr_.send({kMsgLeave}); }

std::vector<std::string> LockstepSession::takeChat() {
    std::vector<std::string> r(chat_.begin(), chat_.end());
    chat_.clear();
    return r;
}

bool LockstepSession::handle(const std::vector<unsigned char>& m) {
    if (m.empty()) return false;
    if (m[0] == kMsgChat) {
        const std::string body = sanitizeChat(std::string(m.begin() + 1, m.end()));
        if (!body.empty()) {
            chat_.push_back(body);
            if (chat_.size() > kChatQueueMax) chat_.pop_front();
        }
        return true;
    }
    if (m[0] == kMsgRematch || m[0] == kMsgLeave) {
        if (m.size() != 1) return false;
        (m[0] == kMsgRematch ? peerWantsRematch_ : peerLeft_) = true;
        return true;
    }
    if (m[0] == kMsgSum) {
        if (m.size() != 13) return false;
        const int t = static_cast<int>(getU32(m, 1));
        if (t != nextPeerSum_) return false;
        uint64_t x = 0;
        for (int k = 0; k < 8; ++k) x |= static_cast<uint64_t>(m[5 + static_cast<size_t>(k)]) << (8 * k);
        nextPeerSum_ += kChecksumEveryTurns;
        peerSums_[t] = x;
        checkSum(t);
        return true;
    }
    if (m[0] != kMsgOps || m.size() < 7) return false;
    const int t = static_cast<int>(getU32(m, 1));
    if (t != nextPeerOps_) return false;
    const size_t n = static_cast<size_t>(m[5]) | (static_cast<size_t>(m[6]) << 8);
    size_t pos = 7;
    std::vector<Command> cmds;
    for (size_t i = 0; i < n; ++i) {
        Command c;
        if (!decodeCommand(m, pos, c)) return false;
        cmds.push_back(std::move(c));
    }
    if (pos != m.size()) return false;
    ++nextPeerOps_;
    peerOps_[t] = std::move(cmds);
    return true;
}

void LockstepSession::receiveAll() {
    std::vector<unsigned char> m;
    while (!failed_ && tr_.receive(m)) {
        if (!handle(m)) failed_ = true;
        // 再戦・退出のあとのメッセージは新しい対戦のものかもしれないので、ここでは読まない
        else if (m[0] == kMsgRematch || m[0] == kMsgLeave) break;
    }
}

void LockstepSession::checkSum(int t) {
    const auto mine = mySums_.find(t);
    const auto peer = peerSums_.find(t);
    if (mine == mySums_.end() || peer == peerSums_.end()) return;
    if (mine->second != peer->second) desynced_ = true;
    mySums_.erase(mine);
    peerSums_.erase(peer);
}

int LockstepSession::update(int maxTurns) {
    waiting_ = false;
    if (failed_) return 0;
    if (!started_) {
        started_ = true;
        for (; sentOps_ < kInputDelayTurns; ++sentOps_) {
            std::vector<unsigned char> m{kMsgOps};
            putU32(m, static_cast<uint32_t>(sentOps_));
            m.push_back(0);
            m.push_back(0);
            tr_.send(m);
        }
    }
    int done = 0;
    while (done < maxTurns) {
        receiveAll();
        if (failed_ || battle_.winner() != -1) break;
        const int t = turn_;
        if (sentOps_ == t + kInputDelayTurns) {
            std::vector<unsigned char> m{kMsgOps};
            putU32(m, static_cast<uint32_t>(sentOps_));
            m.push_back(static_cast<unsigned char>(queue_.size() & 0xFF));
            m.push_back(static_cast<unsigned char>(queue_.size() >> 8));
            for (const Command& c : queue_) {
                const std::vector<unsigned char> e = encodeCommand(c);
                m.insert(m.end(), e.begin(), e.end());
            }
            myOps_[sentOps_] = std::move(queue_);
            queue_.clear();
            ++sentOps_;
            tr_.send(m);
        }
        if (nextPeerOps_ <= t) {
            waiting_ = true;
            break;
        }
        const std::vector<Command> mine = myOps_.count(t) ? myOps_[t] : std::vector<Command>{};
        const std::vector<Command> theirs = peerOps_[t];
        myOps_.erase(t);
        peerOps_.erase(t);
        for (int team = 0; team < 2; ++team)
            for (const Command& c : team == team_ ? mine : theirs) {
                history_.push_back({battle_.tickCount(), team, c});
                applyCommand(battle_, team, c);
            }
        for (int k = 0; k < kTurnTicks; ++k) battle_.tick();
        ++turn_;
        ++done;
        if (turn_ % kChecksumEveryTurns == 0) {
            const uint64_t sum = battleChecksum(battle_);
            std::vector<unsigned char> m{kMsgSum};
            putU32(m, static_cast<uint32_t>(turn_));
            putU64(m, sum);
            tr_.send(m);
            mySums_[turn_] = sum;
            checkSum(turn_);
        }
    }
    return done;
}

}  // namespace tdos
