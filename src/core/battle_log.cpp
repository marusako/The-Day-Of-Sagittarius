#include "core/battle_log.h"

#include <algorithm>

#include "core/settings.h"

namespace tdos {

bool DiscoverTracker::update(int now, int id, bool visible) {
    const auto it = states_.find(id);
    if (it == states_.end()) {
        if (visible) states_[id] = State{true, now};
        return visible;
    }
    State& s = it->second;
    bool report = false;
    if (visible) {
        report = !s.visible && now - s.lastSeen >= kDiscoverGapTicks;
        s.lastSeen = now;
    }
    s.visible = visible;
    return report;
}

void DiscoverTracker::prime(int now, int id, bool visible) {
    if (visible) states_[id] = State{true, now};
}

namespace {

std::string fleetLabel(int player) { return player == 1 ? "主艦隊" : "第" + std::to_string(player) + "艦隊"; }

const Fleet* findFleet(const Battle& b, int id) {
    for (const Fleet& f : b.fleets())
        if (f.id == id) return &f;
    return nullptr;
}

}  // namespace

BattleLogWatcher::BattleLogWatcher(int humanTeam, bool announceStart) : humanTeam_(humanTeam), announceStart_(announceStart) {}

std::vector<LogLine> BattleLogWatcher::update(const Battle& b, const std::vector<BattleEvent>& events) {
    std::vector<LogLine> out;
    const int now = b.tickCount();
    auto add = [&](LogKind k, const std::string& t) {
        LogLine l;
        l.tick = now;
        l.kind = k;
        l.text = t;
        out.push_back(l);
    };
    const bool primeOnly = first_ && !announceStart_;
    if (first_) {
        if (announceStart_) add(LogKind::System, "開戦");
        else lastWinner_ = b.winner();
        first_ = false;
    }
    for (const BattleEvent& e : events) {
        if (e.type != BattleEventType::Destroyed || e.squad) continue;
        const Fleet* f = findFleet(b, e.fleetId);
        if (!f) continue;
        add(LogKind::Sink, std::string(e.team == humanTeam_ ? "味方" : "敵") + fleetLabel(f->player) + "が轟沈");
    }
    for (const Fleet& f : b.fleets()) {
        if (f.team == humanTeam_ || f.index != 1) continue;
        const bool vis = b.isVisible(humanTeam_, f.id);
        if (primeOnly) discover_.prime(now, f.id, vis);
        else if (discover_.update(now, f.id, vis)) add(LogKind::Discover, "敵" + fleetLabel(f.player) + "を発見");
    }
    const int w = b.winner();
    if (w != lastWinner_) {
        if (lastWinner_ == -1 && w != -1)
            add(LogKind::System, w == kDrawWinner ? "終戦: 引き分け" : w == humanTeam_ ? "終戦: 勝利" : "終戦: 敗北");
        lastWinner_ = w;
    }
    return out;
}

void LogBoard::add(const LogLine& line) {
    lines_.push_back(line);
    if (static_cast<int>(lines_.size()) > kLogHistory) lines_.erase(lines_.begin(), lines_.end() - kLogHistory);
}

namespace {
int lifeOf(const LogLine& l) { return l.kind == LogKind::Chat || l.kind == LogKind::ChatPeer ? kChatLifeTicks : kLogLifeTicks; }
}  // namespace

std::vector<LogLine> LogBoard::visible(int nowTick) const {
    std::vector<LogLine> r;
    for (const LogLine& l : lines_)
        if (nowTick - l.tick < lifeOf(l)) r.push_back(l);
    if (static_cast<int>(r.size()) > kLogMaxVisible) r.erase(r.begin(), r.end() - kLogMaxVisible);
    return r;
}

std::vector<LogLine> LogBoard::recent(int count) const {
    if (count <= 0) return {};
    const size_t n = std::min(lines_.size(), static_cast<size_t>(count));
    return std::vector<LogLine>(lines_.end() - static_cast<std::ptrdiff_t>(n), lines_.end());
}

int LogBoard::alphaOf(const LogLine& line, int nowTick) {
    const int elapsed = nowTick - line.tick;
    if (elapsed < 0) return 255;
    const int remain = lifeOf(line) - elapsed;
    if (remain <= 0) return 0;
    if (remain >= kLogFadeTicks) return 255;
    return (255 * remain + kLogFadeTicks / 2) / kLogFadeTicks;
}

namespace {

// s[i] から正しい UTF-8 の 1 文字を読む。読めたら長さ（1〜4）、不正なら 0。
int utf8Len(const std::string& s, size_t i, unsigned& cp) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    int len;
    if (c < 0x80) { cp = c; return 1; }
    if (c >= 0xC2 && c <= 0xDF) { len = 2; cp = c & 0x1F; }
    else if (c >= 0xE0 && c <= 0xEF) { len = 3; cp = c & 0x0F; }
    else if (c >= 0xF0 && c <= 0xF4) { len = 4; cp = c & 0x07; }
    else return 0;
    if (i + static_cast<size_t>(len) > s.size()) return 0;
    for (int k = 1; k < len; ++k) {
        const unsigned char d = static_cast<unsigned char>(s[i + static_cast<size_t>(k)]);
        if ((d & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (d & 0x3F);
    }
    if (len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) return 0;
    if (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return 0;
    return len;
}

}  // namespace

std::string sanitizeChat(const std::string& utf8) {
    struct Ch {
        std::string bytes;
        bool space;
    };
    std::vector<Ch> chars;
    size_t i = 0;
    while (i < utf8.size()) {
        unsigned cp = 0;
        const int len = utf8Len(utf8, i, cp);
        if (len == 0) { ++i; continue; }
        if (cp >= 0x20 && cp != 0x7F) chars.push_back({utf8.substr(i, static_cast<size_t>(len)), cp == 0x20 || cp == 0x3000});
        i += static_cast<size_t>(len);
    }
    size_t b = 0, e = chars.size();
    while (b < e && chars[b].space) ++b;
    e = std::min(e, b + static_cast<size_t>(kMaxChatChars));
    while (e > b && chars[e - 1].space) --e;
    std::string r;
    for (size_t k = b; k < e; ++k) r += chars[k].bytes;
    return r;
}

LogLine makeChatLine(int tick, const std::string& senderName, const std::string& body, bool fromPeer) {
    LogLine l;
    l.tick = tick;
    l.kind = fromPeer ? LogKind::ChatPeer : LogKind::Chat;
    const std::string text = sanitizeChat(body);
    if (!text.empty()) l.text = clampFleetName(senderName) + ": " + text;
    return l;
}

}  // namespace tdos
