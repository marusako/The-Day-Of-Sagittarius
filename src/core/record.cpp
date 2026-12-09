#include "core/record.h"

#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <climits>

#include "core/tuning.h"

namespace tdos {

namespace {

const char kHeader[] = "TDOS-RECORD 1";

bool parseInt(const std::string& s, long& out) {
    if (s.empty()) return false;
    size_t i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i >= s.size()) return false;
    for (size_t k = i; k < s.size(); ++k)
        if (s[k] < '0' || s[k] > '9') return false;
    errno = 0;
    const long v = std::strtol(s.c_str(), nullptr, 10);
    if (errno != 0 || v > INT_MAX || v < INT_MIN) return false;
    out = v;
    return true;
}

bool parseLine(const std::string& line, MatchRecord& r) {
    std::vector<std::string> f;
    size_t start = 0;
    for (;;) {
        const size_t p = line.find('\t', start);
        if (p == std::string::npos) {
            f.push_back(line.substr(start));
            break;
        }
        f.push_back(line.substr(start, p - start));
        start = p + 1;
    }
    if (f.size() != 6) return false;
    long players, online, cpu, result, sec;
    if (!parseInt(f[1], players) || !parseInt(f[2], online) || !parseInt(f[3], cpu) || !parseInt(f[4], result) ||
        !parseInt(f[5], sec))
        return false;
    if (players != 1 && players != 3 && players != 5) return false;
    if (online != 0 && online != 1) return false;
    if (cpu < 0) return false;
    if (result < 0 || result > 2) return false;
    if (sec < 0) return false;
    r.when = f[0];
    r.players = (int)players;
    r.online = online == 1;
    r.cpuLevel = (int)cpu;
    r.result = (RecordResult)result;
    r.seconds = (int)sec;
    return true;
}

}  // namespace

RecordResult recordResultFor(int winner, int humanTeam) {
    if (winner == kDrawWinner) return RecordResult::Draw;
    return winner == humanTeam ? RecordResult::Win : RecordResult::Lose;
}

void addRecord(std::vector<MatchRecord>& all, const MatchRecord& r) {
    all.push_back(r);
    if (all.size() > (size_t)kMaxRecords) all.erase(all.begin(), all.begin() + (all.size() - kMaxRecords));
}

std::string serializeRecords(const std::vector<MatchRecord>& all) {
    std::string out = std::string(kHeader) + "\n";
    for (const MatchRecord& r : all) {
        std::string when = r.when;
        for (char& c : when)
            if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        out += when + "\t" + std::to_string(r.players) + "\t" + (r.online ? "1" : "0") + "\t" +
               std::to_string(r.cpuLevel) + "\t" + std::to_string((int)r.result) + "\t" + std::to_string(r.seconds) +
               "\n";
    }
    return out;
}

std::vector<MatchRecord> parseRecords(const std::string& text) {
    std::vector<MatchRecord> out;
    size_t pos = 0;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) pos = 3;
    bool first = true;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
            if (line != kHeader) return {};
            first = false;
            continue;
        }
        if (line.empty()) continue;
        MatchRecord r;
        if (parseLine(line, r)) out.push_back(r);
    }
    if (out.size() > (size_t)kMaxRecords) out.erase(out.begin(), out.begin() + (out.size() - kMaxRecords));
    return out;
}

int RecordTotals::winPercent() const {
    const int t = total();
    return t == 0 ? 0 : wins * 100 / t;
}

RecordTotals totalsOf(const std::vector<MatchRecord>& all, RecordFilter f) {
    RecordTotals t;
    for (const MatchRecord& r : all) {
        if (f == RecordFilter::Offline && r.online) continue;
        if (f == RecordFilter::Online && !r.online) continue;
        if (r.result == RecordResult::Win) ++t.wins;
        else if (r.result == RecordResult::Lose) ++t.losses;
        else ++t.draws;
    }
    return t;
}

std::string formatRecordLine(const MatchRecord& r) {
    std::string s = r.when + "  " + std::to_string(r.players) + "v" + std::to_string(r.players) + "  ";
    s += r.online ? "ONLINE" : "OFFLINE Lv" + std::to_string(r.cpuLevel + 1);
    s += "  ";
    s += r.result == RecordResult::Win ? "勝利" : r.result == RecordResult::Lose ? "敗北" : "引き分け";
    char buf[32];
    std::snprintf(buf, sizeof buf, "  %02d:%02d", r.seconds / 60, r.seconds % 60);
    return s + buf;
}

}  // namespace tdos
