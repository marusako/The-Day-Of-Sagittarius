#include "core/replay.h"

#include <cstdio>
#include <cstdlib>

namespace tdos {

namespace {

const char* const kHeader = "TDOS-REPLAY 1";
const char* const kHex = "0123456789abcdef";

std::string hexOf(const std::vector<unsigned char>& v) {
    std::string s;
    for (unsigned char c : v) {
        s += kHex[c >> 4];
        s += kHex[c & 15];
    }
    return s;
}

int nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool bytesOf(const std::string& s, std::vector<unsigned char>& v) {
    if (s.size() % 2 != 0) return false;
    v.clear();
    for (size_t i = 0; i < s.size(); i += 2) {
        const int h = nibble(s[i]), l = nibble(s[i + 1]);
        if (h < 0 || l < 0) return false;
        v.push_back(static_cast<unsigned char>(h * 16 + l));
    }
    return true;
}

std::string dbl(double x) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.17g", x);
    return buf;
}

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> v;
    std::string cur;
    for (char ch : s) {
        if (ch == ' ') {
            if (!cur.empty()) v.push_back(cur);
            cur.clear();
        } else {
            cur += ch;
        }
    }
    if (!cur.empty()) v.push_back(cur);
    return v;
}

bool toInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long x = std::strtol(s.c_str(), &end, 10);
    if (*end != '\0' || x < -2147483647L || x > 2147483647L) return false;
    out = static_cast<int>(x);
    return true;
}

bool toDouble(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return *end == '\0';
}

bool toU64Hex(const std::string& s, unsigned long long& out) {
    if (s.size() != 16) return false;
    unsigned long long x = 0;
    for (char c : s) {
        const int n = nibble(c);
        if (n < 0) return false;
        x = (x << 4) | static_cast<unsigned long long>(n);
    }
    out = x;
    return true;
}

std::string hex64(unsigned long long x) {
    std::string s(16, '0');
    for (int i = 15; i >= 0; --i) {
        s[static_cast<size_t>(i)] = kHex[x & 15];
        x >>= 4;
    }
    return s;
}

// 行を 1 行ずつ取り出す。
struct Lines {
    std::vector<std::string> v;
    size_t pos = 0;
    bool next(std::string& line) {
        if (pos >= v.size()) return false;
        line = v[pos++];
        return true;
    }
};

// "key rest..." の行を読み、key が合えば rest のトークンを返す。
bool keyed(Lines& ls, const char* key, std::vector<std::string>& tokens, std::string* error) {
    std::string line;
    if (!ls.next(line)) {
        if (error) *error = std::string("行が足りません: ") + key;
        return false;
    }
    tokens = split(line);
    if (tokens.empty() || tokens[0] != key) {
        if (error) *error = std::string("項目が違います（期待: ") + key + "）";
        return false;
    }
    tokens.erase(tokens.begin());
    return true;
}

bool intLine(Lines& ls, const char* key, int& out, std::string* error) {
    std::vector<std::string> t;
    if (!keyed(ls, key, t, error)) return false;
    if (t.size() != 1 || !toInt(t[0], out)) {
        if (error) *error = std::string("値が不正です: ") + key;
        return false;
    }
    return true;
}

}  // namespace

std::string serializeReplay(const ReplayData& d) {
    std::string s = std::string(kHeader) + "\n";
    auto line = [&s](const std::string& l) { s += l + "\n"; };
    line("simVersion " + std::to_string(d.simVersion));
    std::string ver = d.appVersion;
    for (char& c : ver)
        if (c == '\n' || c == '\r') c = ' ';
    line("appVersion " + ver);
    line(std::string("online ") + (d.online ? "1" : "0"));
    line("humanTeam " + std::to_string(d.humanTeam));
    const BattleConfig& c = d.config;
    const WeaponTuning& w = c.tune;
    std::string cf = "config " + std::to_string(c.playersPerTeam);
    for (int t = 0; t < 2; ++t)
        cf += " " + std::to_string(c.allocation[t].speed) + " " + std::to_string(c.allocation[t].defense) + " " +
              std::to_string(c.allocation[t].attack);
    for (int x : {w.laserMultiplier, w.laserRange, w.missileRange, w.torpidCount, w.missileSpeed, w.fleetCircleRadius,
                  w.fleetSearchRadius, w.squadSearchRadius, w.lockSquadMax, w.squadSpeed})
        cf += " " + std::to_string(x);
    cf += " " + dbl(c.mapWidth) + " " + dbl(c.mapHeight) + " " + std::to_string(c.startSpeed);
    line(cf);
    line("setup " + std::to_string(d.setup.playersChoice) + " " + std::to_string(d.setup.allyAi) + " " +
         std::to_string(d.setup.enemyAi) + " " + std::to_string(d.setup.allocation.speed) + " " +
         std::to_string(d.setup.allocation.defense) + " " + std::to_string(d.setup.allocation.attack));
    line("winner " + std::to_string(d.winner));
    line("ticks " + std::to_string(d.ticks));
    line("ops " + std::to_string(d.ops.size()));
    for (const ReplayOp& o : d.ops)
        line(std::to_string(o.tick) + " " + std::to_string(o.team) + " " + hexOf(encodeCommand(o.cmd)));
    line("control " + std::to_string(d.control.size()));
    for (const ReplayControl& r : d.control) {
        std::string l = std::to_string(r.tick) + " " + std::to_string(r.players.size());
        for (int p : r.players) l += " " + std::to_string(p);
        line(l);
    }
    line("checks " + std::to_string(d.checks.size()));
    for (const ReplayCheck& k : d.checks) line(std::to_string(k.tick) + " " + hex64(k.sum));
    line("end");
    return s;
}

bool parseReplay(const std::string& text, ReplayData& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::string body = text;
    if (body.compare(0, 3, "\xEF\xBB\xBF") == 0) body.erase(0, 3);
    Lines ls;
    {
        std::string cur;
        for (char ch : body) {
            if (ch == '\n') {
                if (!cur.empty() && cur.back() == '\r') cur.pop_back();
                ls.v.push_back(cur);
                cur.clear();
            } else {
                cur += ch;
            }
        }
        if (!cur.empty()) {
            if (cur.back() == '\r') cur.pop_back();
            ls.v.push_back(cur);
        }
    }
    std::string line;
    if (!ls.next(line) || line != kHeader) return fail("先頭行が TDOS-REPLAY 1 ではありません");

    ReplayData d;
    std::vector<std::string> t;
    if (!intLine(ls, "simVersion", d.simVersion, error)) return false;
    if (!ls.next(line) || line.compare(0, 11, "appVersion ") != 0) return fail("appVersion の行がありません");
    d.appVersion = line.substr(11);
    int flag = 0;
    if (!intLine(ls, "online", flag, error)) return false;
    if (flag != 0 && flag != 1) return fail("online が不正です");
    d.online = flag == 1;
    if (!intLine(ls, "humanTeam", d.humanTeam, error)) return false;
    if (d.humanTeam != 0 && d.humanTeam != 1) return fail("humanTeam が不正です");

    if (!keyed(ls, "config", t, error)) return false;
    if (t.size() != 1 + 6 + 10 + 3) return fail("config の項目数が不正です");
    {
        BattleConfig& c = d.config;
        WeaponTuning& w = c.tune;
        int* ints[] = {&c.playersPerTeam,        &c.allocation[0].speed,  &c.allocation[0].defense, &c.allocation[0].attack,
                       &c.allocation[1].speed,   &c.allocation[1].defense, &c.allocation[1].attack,  &w.laserMultiplier,
                       &w.laserRange,            &w.missileRange,          &w.torpidCount,           &w.missileSpeed,
                       &w.fleetCircleRadius,     &w.fleetSearchRadius,     &w.squadSearchRadius,     &w.lockSquadMax,
                       &w.squadSpeed};
        for (size_t i = 0; i < 17; ++i)
            if (!toInt(t[i], *ints[i])) return fail("config の値が不正です");
        if (!toDouble(t[17], c.mapWidth) || !toDouble(t[18], c.mapHeight) || !toInt(t[19], c.startSpeed))
            return fail("config の値が不正です");
    }
    if (!keyed(ls, "setup", t, error)) return false;
    if (t.size() != 6) return fail("setup の項目数が不正です");
    {
        SetupConfig& s = d.setup;
        int* ints[] = {&s.playersChoice, &s.allyAi, &s.enemyAi, &s.allocation.speed, &s.allocation.defense, &s.allocation.attack};
        for (size_t i = 0; i < 6; ++i)
            if (!toInt(t[i], *ints[i])) return fail("setup の値が不正です");
    }
    if (!intLine(ls, "winner", d.winner, error)) return false;
    if (!intLine(ls, "ticks", d.ticks, error)) return false;
    if (d.ticks < 0) return fail("ticks が負です");

    int n = 0;
    if (!intLine(ls, "ops", n, error)) return false;
    if (n < 0) return fail("ops の件数が不正です");
    for (int i = 0; i < n; ++i) {
        if (!ls.next(line)) return fail("ops の行が足りません");
        t = split(line);
        ReplayOp o;
        std::vector<unsigned char> bytes;
        size_t pos = 0;
        if (t.size() != 3 || !toInt(t[0], o.tick) || !toInt(t[1], o.team) || o.tick < 0 || (o.team != 0 && o.team != 1) ||
            !bytesOf(t[2], bytes) || !decodeCommand(bytes, pos, o.cmd) || pos != bytes.size())
            return fail("ops の行が不正です");
        d.ops.push_back(std::move(o));
    }
    if (!intLine(ls, "control", n, error)) return false;
    if (n < 0) return fail("control の件数が不正です");
    for (int i = 0; i < n; ++i) {
        if (!ls.next(line)) return fail("control の行が足りません");
        t = split(line);
        ReplayControl r;
        int m = 0;
        if (t.size() < 2 || !toInt(t[0], r.tick) || !toInt(t[1], m) || r.tick < 0 || m < 0 || t.size() != 2 + static_cast<size_t>(m))
            return fail("control の行が不正です");
        for (size_t k = 0; k < static_cast<size_t>(m); ++k) {
            int p = 0;
            if (!toInt(t[2 + k], p)) return fail("control の行が不正です");
            r.players.push_back(p);
        }
        d.control.push_back(std::move(r));
    }
    if (!intLine(ls, "checks", n, error)) return false;
    if (n < 0) return fail("checks の件数が不正です");
    for (int i = 0; i < n; ++i) {
        if (!ls.next(line)) return fail("checks の行が足りません");
        t = split(line);
        ReplayCheck k;
        if (t.size() != 2 || !toInt(t[0], k.tick) || k.tick < 0 || !toU64Hex(t[1], k.sum)) return fail("checks の行が不正です");
        d.checks.push_back(k);
    }
    if (!ls.next(line) || line != "end") return fail("end の行がありません");
    while (ls.next(line))
        if (!line.empty()) return fail("end の後ろに余分な行があります");
    out = std::move(d);
    return true;
}

void ReplayRecorder::begin(const BattleConfig& config, const SetupConfig& setup, bool online, int humanTeam,
                           const std::string& appVersion) {
    data_ = ReplayData();
    data_.config = config;
    data_.setup = setup;
    data_.online = online;
    data_.humanTeam = humanTeam;
    data_.appVersion = appVersion;
    lastControl_.clear();
    tainted_ = false;
}

void ReplayRecorder::addOp(int tick, int team, const Command& cmd) { data_.ops.push_back({tick, team, cmd}); }

void ReplayRecorder::setControl(int tick, const std::vector<int>& players) {
    if (players == lastControl_) return;
    lastControl_ = players;
    data_.control.push_back({tick, players});
}

void ReplayRecorder::addCheck(int tick, unsigned long long sum) { data_.checks.push_back({tick, sum}); }

void ReplayRecorder::finish(int winner, int ticks) {
    data_.winner = winner;
    data_.ticks = ticks;
}

}  // namespace tdos
