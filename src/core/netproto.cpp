#include "core/netproto.h"

#include <cmath>
#include <cstring>

namespace tdos {

namespace {

using Bytes = std::vector<unsigned char>;

constexpr size_t kMaxBuildIdBytes = 64;
constexpr size_t kMaxReasonBytes = 200;
constexpr int kTuneMax = 1000000;

void putU32(Bytes& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<unsigned char>((v >> (8 * i)) & 0xFF));
}
void putI32(Bytes& b, int v) { putU32(b, static_cast<uint32_t>(v)); }
void putF64(Bytes& b, double d) {
    uint64_t u;
    std::memcpy(&u, &d, sizeof u);
    for (int i = 0; i < 8; ++i) b.push_back(static_cast<unsigned char>((u >> (8 * i)) & 0xFF));
}
void putStr(Bytes& b, const std::string& s) {
    const size_t n = s.size() > 0xFFFF ? 0xFFFF : s.size();
    b.push_back(static_cast<unsigned char>(n & 0xFF));
    b.push_back(static_cast<unsigned char>((n >> 8) & 0xFF));
    b.insert(b.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
}

class Reader {
public:
    explicit Reader(const Bytes& b) : b_(b) {}
    bool u8(unsigned char& v) {
        if (pos_ + 1 > b_.size()) return false;
        v = b_[pos_++];
        return true;
    }
    bool u32(uint32_t& v) {
        if (pos_ + 4 > b_.size()) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(b_[pos_ + i]) << (8 * i);
        pos_ += 4;
        return true;
    }
    bool i32(int& v) {
        uint32_t u;
        if (!u32(u)) return false;
        v = static_cast<int32_t>(u);
        return true;
    }
    bool f64(double& d) {
        if (pos_ + 8 > b_.size()) return false;
        uint64_t u = 0;
        for (int i = 0; i < 8; ++i) u |= static_cast<uint64_t>(b_[pos_ + i]) << (8 * i);
        pos_ += 8;
        std::memcpy(&d, &u, sizeof d);
        return true;
    }
    bool str(std::string& s, size_t maxBytes) {
        if (pos_ + 2 > b_.size()) return false;
        const size_t n = b_[pos_] | (static_cast<size_t>(b_[pos_ + 1]) << 8);
        pos_ += 2;
        if (n > maxBytes || pos_ + n > b_.size()) return false;
        s.assign(b_.begin() + static_cast<std::ptrdiff_t>(pos_), b_.begin() + static_cast<std::ptrdiff_t>(pos_ + n));
        pos_ += n;
        return true;
    }
    bool atEnd() const { return pos_ == b_.size(); }

private:
    const Bytes& b_;
    size_t pos_ = 0;
};

bool readType(Reader& r, NetMsgType t) {
    unsigned char v;
    return r.u8(v) && v == static_cast<unsigned char>(t);
}
bool readAlloc(Reader& r, StatusAllocation& a) { return r.i32(a.speed) && r.i32(a.defense) && r.i32(a.attack); }
void putAlloc(Bytes& b, const StatusAllocation& a) {
    putI32(b, a.speed);
    putI32(b, a.defense);
    putI32(b, a.attack);
}


}  // namespace

Bytes encodeFrame(const Bytes& payload) {
    if (payload.size() > kMaxFrameBytes) return Bytes();
    Bytes f;
    f.reserve(payload.size() + 4);
    putU32(f, static_cast<uint32_t>(payload.size()));
    f.insert(f.end(), payload.begin(), payload.end());
    return f;
}

void FrameReader::append(const unsigned char* data, size_t n) {
    if (broken_) return;
    buf_.insert(buf_.end(), data, data + n);
    checkLength();
}

void FrameReader::checkLength() {
    if (buf_.size() - pos_ < 4) return;
    uint32_t len = 0;
    for (int i = 0; i < 4; ++i) len |= static_cast<uint32_t>(buf_[pos_ + i]) << (8 * i);
    if (len > kMaxFrameBytes) {
        broken_ = true;
        buf_.clear();
        pos_ = 0;
    }
}

bool FrameReader::next(Bytes& payload) {
    if (broken_ || buf_.size() - pos_ < 4) return false;
    uint32_t len = 0;
    for (int i = 0; i < 4; ++i) len |= static_cast<uint32_t>(buf_[pos_ + i]) << (8 * i);
    if (buf_.size() - pos_ - 4 < len) return false;
    payload.assign(buf_.begin() + static_cast<std::ptrdiff_t>(pos_ + 4), buf_.begin() + static_cast<std::ptrdiff_t>(pos_ + 4 + len));
    pos_ += 4 + len;
    if (pos_ == buf_.size()) {
        buf_.clear();
        pos_ = 0;
    } else if (pos_ > 65536) {
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(pos_));
        pos_ = 0;
    }
    checkLength();  // 続きの長さの欄が不正なら、ここで broken にする
    return true;
}

Bytes encodeHello(const Hello& h) {
    Bytes b;
    b.push_back(static_cast<unsigned char>(NetMsgType::Hello));
    putStr(b, h.buildId);
    putAlloc(b, h.allocation);
    putStr(b, h.names.fleetName);
    putStr(b, h.names.armyName);
    return b;
}

bool decodeHello(const Bytes& bytes, Hello& out) {
    Reader r(bytes);
    Hello h;
    if (!readType(r, NetMsgType::Hello) || !r.str(h.buildId, kMaxBuildIdBytes) || !readAlloc(r, h.allocation) ||
        !r.str(h.names.fleetName, kMaxNameBytes) || !r.str(h.names.armyName, kMaxNameBytes) || !r.atEnd())
        return false;
    out = h;
    return true;
}

namespace {
int* tuneFields(WeaponTuning& t, int i) {
    int* f[] = {&t.laserMultiplier, &t.laserRange,        &t.missileRange,     &t.torpidCount,  &t.missileSpeed,
                &t.fleetCircleRadius, &t.fleetSearchRadius, &t.squadSearchRadius, &t.lockSquadMax, &t.squadSpeed};
    return f[i];
}
constexpr int kTuneFieldCount = 10;
}  // namespace

Bytes encodeStart(const BattleConfig& c, const PlayerNames& hostNames) {
    Bytes b;
    b.push_back(static_cast<unsigned char>(NetMsgType::Start));
    putI32(b, c.playersPerTeam);
    putAlloc(b, c.allocation[0]);
    putAlloc(b, c.allocation[1]);
    WeaponTuning t = c.tune;
    for (int i = 0; i < kTuneFieldCount; ++i) putI32(b, *tuneFields(t, i));
    putF64(b, c.mapWidth);
    putF64(b, c.mapHeight);
    putI32(b, c.startSpeed);
    putStr(b, hostNames.fleetName);
    putStr(b, hostNames.armyName);
    return b;
}

bool decodeStart(const Bytes& bytes, BattleConfig& out, PlayerNames* hostNames) {
    Reader r(bytes);
    BattleConfig c;
    if (!readType(r, NetMsgType::Start) || !r.i32(c.playersPerTeam) || !readAlloc(r, c.allocation[0]) || !readAlloc(r, c.allocation[1])) return false;
    for (int i = 0; i < kTuneFieldCount; ++i) {
        int v;
        if (!r.i32(v) || v < 0 || v > kTuneMax) return false;
        *tuneFields(c.tune, i) = v;
    }
    PlayerNames names;
    if (!r.f64(c.mapWidth) || !r.f64(c.mapHeight) || !r.i32(c.startSpeed) || !r.str(names.fleetName, kMaxNameBytes) ||
        !r.str(names.armyName, kMaxNameBytes) || !r.atEnd())
        return false;
    if (c.playersPerTeam != 1 || !isValidAllocation(c.allocation[0]) || !isValidAllocation(c.allocation[1])) return false;
    if (!std::isfinite(c.mapWidth) || !std::isfinite(c.mapHeight) || c.mapWidth < 0.0 || c.mapHeight < 0.0) return false;
    if (c.startSpeed < -1 || c.startSpeed > kMaxSpeed) return false;
    out = c;
    if (hostNames) *hostNames = names;
    return true;
}

Bytes encodeReject(const std::string& reason) {
    Bytes b;
    b.push_back(static_cast<unsigned char>(NetMsgType::Reject));
    putStr(b, reason);
    return b;
}

bool decodeReject(const Bytes& bytes, std::string& reason) {
    Reader r(bytes);
    std::string s;
    if (!readType(r, NetMsgType::Reject) || !r.str(s, kMaxReasonBytes) || !r.atEnd()) return false;
    reason = s;
    return true;
}

namespace {
const char* const kBadMessage = "通信の内容が正しくありません";
}

OnlineHandshake::OnlineHandshake(Role role, const std::string& buildId, const StatusAllocation& myAllocation, const WeaponTuning& tune,
                                 const PlayerNames& myNames)
    : role_(role), buildId_(buildId), alloc_(myAllocation), tune_(tune), myNames_(myNames) {}

void OnlineHandshake::update(Transport& t) {
    if (done_ || failed_) return;
    if (role_ == Role::Guest) {
        if (!sentHello_) {
            t.send(encodeHello(Hello{buildId_, alloc_, myNames_}));
            sentHello_ = true;
        }
        Bytes m;
        if (!t.receive(m)) return;
        BattleConfig c;
        std::string reason;
        PlayerNames hostNames;
        if (decodeStart(m, c, &hostNames)) {
            config_ = c;
            peerNames_ = hostNames;
            done_ = true;
        } else if (decodeReject(m, reason)) {
            fail(reason);
        } else {
            fail(kBadMessage);
        }
        return;
    }
    Bytes m;
    if (!t.receive(m)) return;
    Hello h;
    if (!decodeHello(m, h)) {
        fail(kBadMessage);
        return;
    }
    if (h.buildId != buildId_) {
        const std::string why = "相手のバージョンが違います";
        t.send(encodeReject(why));
        fail(why);
        return;
    }
    if (!isValidAllocation(h.allocation)) {
        const std::string why = "編成が正しくありません";
        t.send(encodeReject(why));
        fail(why);
        return;
    }
    BattleConfig c;
    c.playersPerTeam = 1;
    c.allocation[0] = alloc_;
    c.allocation[1] = h.allocation;
    c.tune = tune_;
    config_ = c;
    peerNames_ = h.names;
    t.send(encodeStart(c, myNames_));
    done_ = true;
}

}  // namespace tdos
