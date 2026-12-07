#include "core/command.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include "core/view.h"

namespace tdos {

namespace {

std::vector<int> ownAlive(const Battle& b, int team, const std::vector<int>& ids) {
    std::vector<int> r;
    const std::vector<Fleet>& fs = b.fleets();
    for (int id : ids) {
        if (id < 0 || static_cast<size_t>(id) >= fs.size()) continue;
        const Fleet& f = fs[static_cast<size_t>(id)];
        if (f.alive && f.team == team) r.push_back(id);
    }
    return r;
}

void putU16(std::vector<unsigned char>& v, uint16_t x) {
    v.push_back(static_cast<unsigned char>(x & 0xFF));
    v.push_back(static_cast<unsigned char>(x >> 8));
}
void putI32(std::vector<unsigned char>& v, int x) {
    const uint32_t u = static_cast<uint32_t>(x);
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<unsigned char>((u >> (8 * i)) & 0xFF));
}
void putF64(std::vector<unsigned char>& v, double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    for (int i = 0; i < 8; ++i) v.push_back(static_cast<unsigned char>((u >> (8 * i)) & 0xFF));
}

struct Reader {
    const std::vector<unsigned char>& b;
    size_t p;
    bool need(size_t n) const { return b.size() >= p && b.size() - p >= n; }
    bool u8(unsigned char& x) {
        if (!need(1)) return false;
        x = b[p++];
        return true;
    }
    bool u16(size_t& x) {
        if (!need(2)) return false;
        x = static_cast<size_t>(b[p]) | (static_cast<size_t>(b[p + 1]) << 8);
        p += 2;
        return true;
    }
    bool i32(int& x) {
        if (!need(4)) return false;
        uint32_t u = 0;
        for (int i = 0; i < 4; ++i) u |= static_cast<uint32_t>(b[p + static_cast<size_t>(i)]) << (8 * i);
        p += 4;
        x = static_cast<int32_t>(u);
        return true;
    }
    bool f64(double& d) {
        if (!need(8)) return false;
        uint64_t u = 0;
        for (int i = 0; i < 8; ++i) u |= static_cast<uint64_t>(b[p + static_cast<size_t>(i)]) << (8 * i);
        p += 8;
        std::memcpy(&d, &u, 8);
        return true;
    }
    bool list(std::vector<int>& v) {
        size_t n;
        if (!u16(n) || n > kMaxCommandIds) return false;
        v.clear();
        for (size_t i = 0; i < n; ++i) {
            int x;
            if (!i32(x)) return false;
            v.push_back(x);
        }
        return true;
    }
};

}  // namespace

bool applyCommand(Battle& b, int team, const Command& c) {
    if (c.type == CommandType::Split) {
        if (c.ids.empty()) return false;
        const std::vector<int> own = ownAlive(b, team, {c.ids[0]});
        if (own.empty() || b.fleets()[static_cast<size_t>(own[0])].index != 1) return false;
        return b.splitSquadron(own[0], c.value);
    }
    const std::vector<int> ids = ownAlive(b, team, c.ids);
    if (ids.empty()) return false;
    switch (c.type) {
        case CommandType::Move: orderMoveFor(b, ids, c.dest); break;
        case CommandType::Speed: setSpeedFor(b, ids, c.value); break;
        case CommandType::Torpid: autoFireFor(b, {}, ids, c.locked); break;
        case CommandType::Laser: autoFireFor(b, ids, {}, c.locked); break;
        case CommandType::StopCannon:
            for (int id : ids) b.stopCannon(id);
            break;
        case CommandType::Gather: orderGatherFor(b, ids); break;
        case CommandType::ToggleGather: toggleGatherFor(b, ids); break;
        case CommandType::CancelGather:
            for (int id : ids) b.cancelGather(id);
            break;
        default: return false;
    }
    return true;
}

std::vector<unsigned char> encodeCommand(const Command& c) {
    std::vector<unsigned char> v;
    v.push_back(static_cast<unsigned char>(c.type));
    putU16(v, static_cast<uint16_t>(c.ids.size()));
    for (int id : c.ids) putI32(v, id);
    putF64(v, c.dest.x);
    putF64(v, c.dest.y);
    putI32(v, c.value);
    putU16(v, static_cast<uint16_t>(c.locked.size()));
    for (int id : c.locked) putI32(v, id);
    return v;
}

bool decodeCommand(const std::vector<unsigned char>& bytes, size_t& pos, Command& out) {
    Reader r{bytes, pos};
    Command c;
    unsigned char t;
    if (!r.u8(t) || t < 1 || t > 9) return false;
    c.type = static_cast<CommandType>(t);
    if (!r.list(c.ids)) return false;
    if (!r.f64(c.dest.x) || !r.f64(c.dest.y)) return false;
    if (!std::isfinite(c.dest.x) || !std::isfinite(c.dest.y)) return false;
    if (!r.i32(c.value)) return false;
    if (!r.list(c.locked)) return false;
    out = std::move(c);
    pos = r.p;
    return true;
}

}  // namespace tdos
