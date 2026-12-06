#include "core/save.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace tdos {

namespace {

void putReal(std::string& s, double v) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.17g", v);
    s += buf;
}

void putInt(std::string& s, long long v) { s += std::to_string(v); }

void putAlloc(std::string& s, const StatusAllocation& a) {
    putInt(s, a.speed);
    s += ' ';
    putInt(s, a.defense);
    s += ' ';
    putInt(s, a.attack);
}

// "name v1 v2 ..." の形の行を作る補助。
struct Line {
    std::string& out;
    explicit Line(std::string& o, const char* name) : out(o) { out += name; }
    Line& i(long long v) {
        out += ' ';
        putInt(out, v);
        return *this;
    }
    Line& r(double v) {
        out += ' ';
        putReal(out, v);
        return *this;
    }
    Line& a(const StatusAllocation& v) {
        out += ' ';
        putAlloc(out, v);
        return *this;
    }
    void end() { out += '\n'; }
};

// ---- 読み込み ----

struct Failure {
    std::string message;
};

class Reader {
public:
    explicit Reader(const std::string& text) {
        size_t pos = 0;
        while (pos <= text.size()) {
            size_t eol = text.find('\n', pos);
            if (eol == std::string::npos) eol = text.size();
            size_t end = eol;
            if (end > pos && text[end - 1] == '\r') --end;
            lines_.push_back(text.substr(pos, end - pos));
            pos = eol + 1;
        }
    }

    size_t remaining() const { return lines_.size() - next_; }

    // 次の行を空白で区切り、先頭の語が name で語数が 1 + argc であることを確かめる。
    std::vector<std::string> line(const char* name, size_t argc) {
        if (next_ >= lines_.size()) fail(std::string("「") + name + "」の行がありません（途中で切れています）");
        const std::string& l = lines_[next_];
        std::vector<std::string> t;
        size_t i = 0;
        while (i < l.size()) {
            while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) ++i;
            size_t b = i;
            while (i < l.size() && l[i] != ' ' && l[i] != '\t') ++i;
            if (i > b) t.push_back(l.substr(b, i - b));
        }
        if (t.empty() || t[0] != name) fail(std::string("「") + name + "」の行が見つかりません");
        if (t.size() != argc + 1) fail(std::string("「") + name + "」の値の数が正しくありません");
        ++next_;
        t.erase(t.begin());
        return t;
    }

    // 残りが空白だけの行なら true。
    bool restIsBlank() const {
        for (size_t k = next_; k < lines_.size(); ++k)
            if (lines_[k].find_first_not_of(" \t") != std::string::npos) return false;
        return true;
    }

    std::string current() const { return next_ < lines_.size() ? lines_[next_] : std::string(); }
    void advance() { ++next_; }

    [[noreturn]] static void fail(const std::string& m) { throw Failure{m}; }

private:
    std::vector<std::string> lines_;
    size_t next_ = 0;
};

int toInt(const std::string& s) {
    errno = 0;
    char* end = nullptr;
    long long v = std::strtoll(s.c_str(), &end, 10);
    if (s.empty() || *end != '\0' || errno == ERANGE || v < INT_MIN || v > INT_MAX)
        Reader::fail("整数として読めない値があります: " + s);
    return static_cast<int>(v);
}

bool toBool(const std::string& s) {
    if (s == "0") return false;
    if (s == "1") return true;
    Reader::fail("0 か 1 であるべき値が違います: " + s);
}

double toReal(const std::string& s) {
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (s.empty() || *end != '\0') Reader::fail("実数として読めない値があります: " + s);
    return v;
}

StatusAllocation toAlloc(const std::vector<std::string>& t, size_t at) {
    return StatusAllocation{toInt(t[at]), toInt(t[at + 1]), toInt(t[at + 2])};
}

int count(Reader& r, const char* name) {
    int n = toInt(r.line(name, 1)[0]);
    if (n < 0 || static_cast<size_t>(n) > r.remaining()) Reader::fail(std::string("「") + name + "」の件数が不正です");
    return n;
}

SaveData readAll(const std::string& text) {
    Reader r(text);
    if (r.current() == "TDOS-SAVE 1" || r.current() == "TDOS-SAVE 2" || r.current() == "TDOS-SAVE 3" ||
        r.current() == "TDOS-SAVE 4" || r.current() == "TDOS-SAVE 5" || r.current() == "TDOS-SAVE 6" ||
        r.current() == "TDOS-SAVE 7" || r.current() == "TDOS-SAVE 8" || r.current() == "TDOS-SAVE 9")
        Reader::fail("旧形式のセーブデータです（この版では読めません）");
    // 版 10 は fleet 行に弾数と、末尾に廃止したステルスの値がある。版 11 は弾数だけ。版 12 は弾数もない（TORPID は弾数なし）。
    const int version = r.current() == "TDOS-SAVE 10" ? 10 : r.current() == "TDOS-SAVE 11" ? 11 : 12;
    if (version == 12 && r.current() != "TDOS-SAVE 12") Reader::fail("セーブデータではないか、版数が違います");
    r.advance();

    SaveData d;
    d.setup.playersChoice = toInt(r.line("setup.playersChoice", 1)[0]);
    d.setup.nagatoMode = toBool(r.line("setup.nagatoMode", 1)[0]);
    d.setup.allyAi = toInt(r.line("setup.allyAi", 1)[0]);
    d.setup.enemyAi = toInt(r.line("setup.enemyAi", 1)[0]);
    // Lv の数を超える古い値（以前の Lv4）は、いちばん上の Lv にする
    d.setup.allyAi = std::max(0, std::min(kAiCount - 1, d.setup.allyAi));
    d.setup.enemyAi = std::max(0, std::min(kAiCount - 1, d.setup.enemyAi));
    d.setup.allocation = toAlloc(r.line("setup.allocation", 3), 0);
    d.selectedFleetId = toInt(r.line("selectedFleetId", 1)[0]);
    d.lastSquadronId = toInt(r.line("lastSquadronId", 1)[0]);
    if (d.selectedFleetId < -1 || d.lastSquadronId < -1) Reader::fail("選択中の艦隊の番号が不正です");
    {
        auto t = r.line("cameraCenter", 2);
        d.cameraCenter = Vec2{toReal(t[0]), toReal(t[1])};
    }
    d.cameraLocked = toBool(r.line("cameraLocked", 1)[0]);

    BattleSnapshot& b = d.battle;
    b.config.playersPerTeam = toInt(r.line("config.playersPerTeam", 1)[0]);
    b.config.enemyCheat = toBool(r.line("config.enemyCheat", 1)[0]);
    b.config.missileIntervalTicks = toInt(r.line("config.missileIntervalTicks", 1)[0]);
    b.config.allocation[0] = toAlloc(r.line("config.allocation0", 3), 0);
    b.config.allocation[1] = toAlloc(r.line("config.allocation1", 3), 0);
    b.tickCount = toInt(r.line("tickCount", 1)[0]);
    b.winner = toInt(r.line("winner", 1)[0]);

    int nf = count(r, "fleets");
    b.fleets.reserve(static_cast<size_t>(nf));
    for (int i = 0; i < nf; ++i) {
        auto t = r.line("fleet", version == 10 ? 20 : version == 11 ? 19 : 18);
        const size_t o = version <= 11 ? 1 : 0;  // 弾数の列があれば、その分あとの列がずれる
        Fleet f{};
        f.id = toInt(t[0]);
        f.team = toInt(t[1]);
        f.player = toInt(t[2]);
        f.index = toInt(t[3]);
        f.ships = toInt(t[4]);
        f.pos = Vec2{toReal(t[5]), toReal(t[6])};
        f.dest = Vec2{toReal(t[7]), toReal(t[8])};
        f.hasDest = toBool(t[9]);
        f.speedLevel = toInt(t[10]);
        f.alive = toBool(t[11 + o]);
        f.missileCooldown = toInt(t[12 + o]);
        f.beamCarry = toInt(t[13 + o]);
        f.heading = toReal(t[14 + o]);
        f.gathering = toBool(t[15 + o]);
        f.ordered = toBool(t[16 + o]);
        f.beamTarget = toInt(t[17 + o]);
        b.fleets.push_back(f);
    }
    int nm = count(r, "missiles");
    b.missiles.reserve(static_cast<size_t>(nm));
    for (int i = 0; i < nm; ++i) {
        auto t = r.line("missile", 9);
        Missile m{};
        m.team = toInt(t[0]);
        m.pos = Vec2{toReal(t[1]), toReal(t[2])};
        m.targetFleetId = toInt(t[3]);
        m.alive = toBool(t[4]);
        m.heading = toReal(t[5]);
        m.lost = toBool(t[6]);
        m.travelled = toReal(t[7]);
        m.shooterId = toInt(t[8]);
        // 版 10 のステルス旗艦を狙うミサイルは捨てる（ミサイルは分隊だけを撃つ）
        if (version == 10 && m.targetFleetId >= 0 && m.targetFleetId < nf && isFlagship(b.fleets[static_cast<size_t>(m.targetFleetId)].index))
            continue;
        b.missiles.push_back(m);
    }
    if (r.current() != "END") Reader::fail("終端の END がありません");
    r.advance();
    if (!r.restIsBlank()) Reader::fail("END の後ろに余分な内容があります");

    Battle probe{BattleConfig()};
    if (!Battle::fromSnapshot(b, probe)) Reader::fail("対戦の内容が不正です");
    return d;
}

}  // namespace

std::string serializeSave(const SaveData& d) {
    std::string s = "TDOS-SAVE 12\n";
    Line(s, "setup.playersChoice").i(d.setup.playersChoice).end();
    Line(s, "setup.nagatoMode").i(d.setup.nagatoMode ? 1 : 0).end();
    Line(s, "setup.allyAi").i(d.setup.allyAi).end();
    Line(s, "setup.enemyAi").i(d.setup.enemyAi).end();
    Line(s, "setup.allocation").a(d.setup.allocation).end();
    Line(s, "selectedFleetId").i(d.selectedFleetId).end();
    Line(s, "lastSquadronId").i(d.lastSquadronId).end();
    Line(s, "cameraCenter").r(d.cameraCenter.x).r(d.cameraCenter.y).end();
    Line(s, "cameraLocked").i(d.cameraLocked ? 1 : 0).end();
    const BattleSnapshot& b = d.battle;
    Line(s, "config.playersPerTeam").i(b.config.playersPerTeam).end();
    Line(s, "config.enemyCheat").i(b.config.enemyCheat ? 1 : 0).end();
    Line(s, "config.missileIntervalTicks").i(b.config.missileIntervalTicks).end();
    Line(s, "config.allocation0").a(b.config.allocation[0]).end();
    Line(s, "config.allocation1").a(b.config.allocation[1]).end();
    Line(s, "tickCount").i(b.tickCount).end();
    Line(s, "winner").i(b.winner).end();
    Line(s, "fleets").i(static_cast<long long>(b.fleets.size())).end();
    for (const Fleet& f : b.fleets) {
        Line(s, "fleet")
            .i(f.id).i(f.team).i(f.player).i(f.index).i(f.ships)
            .r(f.pos.x).r(f.pos.y).r(f.dest.x).r(f.dest.y)
            .i(f.hasDest ? 1 : 0).i(f.speedLevel).i(f.alive ? 1 : 0)
            .i(f.missileCooldown).i(f.beamCarry).r(f.heading).i(f.gathering ? 1 : 0).i(f.ordered ? 1 : 0).i(f.beamTarget)
            .end();
    }
    Line(s, "missiles").i(static_cast<long long>(b.missiles.size())).end();
    for (const Missile& m : b.missiles)
        Line(s, "missile").i(m.team).r(m.pos.x).r(m.pos.y).i(m.targetFleetId).i(m.alive ? 1 : 0).r(m.heading).i(m.lost ? 1 : 0).r(m.travelled).i(m.shooterId).end();
    s += "END\n";
    return s;
}

bool parseSave(const std::string& text, SaveData& out, std::string* error) {
    try {
        out = readAll(text);
        out.setup.devMode = false;  // 開発モードは SAVE に入れない。読み込んだ戦闘は OFF
        return true;
    } catch (const Failure& f) {
        if (error) *error = f.message;
        return false;
    }
}

}  // namespace tdos
