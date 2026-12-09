#include "core/settings.h"

#include <cstddef>

namespace tdos {

namespace {

const char* const kDefaultFleetName = "第1艦隊";
constexpr size_t kMaxNameChars = 10;
const char kWideSpace[] = "\xE3\x80\x80";  // U+3000


int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

bool isSpaceAt(const std::string& s, size_t i) { return s[i] == ' '; }

bool startsWideSpace(const std::string& s, size_t i) {
    return i + 3 <= s.size() && s.compare(i, 3, kWideSpace) == 0;
}

std::string trimSpaces(const std::string& s) {
    size_t b = 0;
    size_t e = s.size();
    for (;;) {
        if (b < e && isSpaceAt(s, b)) {
            ++b;
        } else if (b < e && startsWideSpace(s, b)) {
            b += 3;
        } else {
            break;
        }
    }
    for (;;) {
        if (e > b && s[e - 1] == ' ') {
            --e;
        } else if (e >= b + 3 && s.compare(e - 3, 3, kWideSpace) == 0) {
            e -= 3;
        } else {
            break;
        }
    }
    return s.substr(b, e - b);
}

// 符号つき 10 進整数のみ受け付ける。桁あふれは 1000000 に飽和させる。
bool parseInt(const std::string& s, int& out) {
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) {
        neg = s[i] == '-';
        ++i;
    }
    if (i >= s.size()) return false;
    long v = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        if (v < 1000000) v = v * 10 + (s[i] - '0');
    }
    if (v > 1000000) v = 1000000;
    out = static_cast<int>(neg ? -v : v);
    return true;
}

const int kFilterItemCount = 8;
const char* const kFilterItemNames[kFilterItemCount] = {"blur", "shift", "block", "grain",
                                                        "dirt", "scan", "vignette", "highlight"};

int& filterItem(FilterSet& f, int i) {
    int* p[kFilterItemCount] = {&f.blur, &f.shift, &f.block, &f.grain, &f.dirt, &f.scan, &f.vignette, &f.highlight};
    return *p[i];
}
int filterItem(const FilterSet& f, int i) { return filterItem(const_cast<FilterSet&>(f), i); }

// 新形式（filter.<画面>.…）と旧形式（filter.…）を別々に集めるための枠。
// 欄 0 = enabled、1 = master、2.. = 各項目。
struct FilterField {
    bool has = false;
    int value = 0;
};
using FilterFields = FilterField[2 + kFilterItemCount];

bool parseEnabled(const std::string& value, int& out) {
    if (value == "0") { out = 0; return true; }
    if (value == "1") { out = 1; return true; }
    return false;
}

void applyFilterFields(FilterSet& f, const FilterFields& fields) {
    if (fields[0].has) f.enabled = fields[0].value != 0;
    if (fields[1].has) f.master = fields[1].value;
    for (int i = 0; i < kFilterItemCount; ++i)
        if (fields[2 + i].has) filterItem(f, i) = fields[2 + i].value;
}

// "title." / "battle." の後ろ（enabled / master / 項目名）を欄に入れる。
void readFilterField(FilterFields& fields, const std::string& key, const std::string& value) {
    int v = 0;
    if (key == "enabled") {
        if (parseEnabled(value, v)) fields[0] = {true, v};
    } else if (key == "master") {
        if (parseInt(value, v)) fields[1] = {true, clampInt(v, 0, 100)};
    } else {
        for (int i = 0; i < kFilterItemCount; ++i)
            if (key == kFilterItemNames[i] && parseInt(value, v)) fields[2 + i] = {true, clampInt(v, 0, 100)};
    }
}

void appendFilterSet(std::string& t, const char* screen, const FilterSet& f) {
    const std::string p = std::string("filter.") + screen + ".";
    t += p + "enabled=" + (f.enabled ? "1" : "0") + "\n";
    t += p + "master=" + std::to_string(clampInt(f.master, 0, 100)) + "\n";
    for (int i = 0; i < kFilterItemCount; ++i)
        t += p + kFilterItemNames[i] + "=" + std::to_string(clampInt(filterItem(f, i), 0, 100)) + "\n";
}

struct TuneItem {
    const char* name;
    int WeaponTuning::*field;
    int lo;
    int hi;
};
const TuneItem kTuneItems[] = {
    {"laserMultiplier", &WeaponTuning::laserMultiplier, 1, 100},
    {"laserRange", &WeaponTuning::laserRange, 300, 2500},
    {"missileRange", &WeaponTuning::missileRange, 250, 2500},
    {"torpidCount", &WeaponTuning::torpidCount, 0, 100},
    {"missileSpeed", &WeaponTuning::missileSpeed, 50, 1000},
    {"fleetCircleRadius", &WeaponTuning::fleetCircleRadius, 50, 400},
    {"fleetSearchRadius", &WeaponTuning::fleetSearchRadius, 100, 1000},
    {"squadSearchRadius", &WeaponTuning::squadSearchRadius, 100, 1000},
    {"lockSquadMax", &WeaponTuning::lockSquadMax, 0, 5},
    {"squadSpeed", &WeaponTuning::squadSpeed, 1, kMaxSquadSpeed},
};

// 調整値を範囲内に丸めて "tune.<名前>=値" の行にする。
void appendTuneLines(std::string& t, WeaponTuning tune) {
    for (const TuneItem& it : kTuneItems) tune.*it.field = clampInt(tune.*it.field, it.lo, it.hi);
    for (const TuneItem& it : kTuneItems)
        t += std::string("tune.") + it.name + "=" + std::to_string(tune.*it.field) + "\n";
}

bool keysUnique(const Settings& s) {
    for (int i = 0; i < kActionCount; ++i)
        for (int j = i + 1; j < kActionCount; ++j)
            if (s.keys[i] == s.keys[j]) return false;
    return true;
}

}  // namespace

const char* actionLabel(Action a) {
    switch (a) {
        case Action::PanUp: return "視点 上";
        case Action::PanDown: return "視点 下";
        case Action::PanLeft: return "視点 左";
        case Action::PanRight: return "視点 右";
        case Action::Speed0: return "速度 0";
        case Action::Speed1: return "速度 1";
        case Action::Speed2: return "速度 2";
        case Action::Speed3: return "速度 3";
        case Action::Speed4: return "速度 4";
        case Action::SquadronLaunch: return "分隊発進";
        case Action::SquadronChange: return "分隊設定";
        case Action::SwitchMain: return "艦隊/分隊 切替";
        case Action::LockMain: return "視点を操作中の艦隊に固定";
        case Action::Torpid: return "TORPID";
        case Action::SquadronGather: return "分隊集合";
        case Action::Cannon: return "レーザー切替";
    }
    return "";
}

FilterSet defaultTitleFilter() {
    FilterSet f;
    f.master = 70;
    return f;
}

FilterSet defaultBattleFilter() {
    FilterSet f;
    f.master = 10;
    return f;
}

int effectiveFilterStrength(int item, int master) {
    return clampInt(item * master / 100, 0, 100);
}

Settings defaultSettings() {
    Settings s;
    const int k[kActionCount] = {0x57, 0x53, 0x41, 0x44, 0x31, 0x32, 0x33, 0x34, 0x35,
                                 0x46, 0x52, 0x09, 0x43, 0x45, 0x51, 0x47};  // 集合=Q、レーザー=G（段階 124。レーザーの主な操作は右クリック）
    for (int i = 0; i < kActionCount; ++i) s.keys[i] = k[i];
    s.masterVolume = 10;
    s.bgmVolume = 7;
    s.seVolume = 8;
    for (int i = 0; i < kSoundKinds; ++i) s.seKindVolume[i] = 10;
    s.fleetName = kDefaultFleetName;
    s.armyName = "";
    s.fullscreen = false;
    s.chatFilter = true;
    s.titleFilter = defaultTitleFilter();
    s.battleFilter = defaultBattleFilter();
    s.tune = gameDefaultTuning();
    for (int k = 0; k < kSoundKinds; ++k) s.sound[k] = defaultSoundTune(static_cast<SoundId>(k + 1));
    return s;
}

bool rebindKey(Settings& s, Action a, int vk) {
    if (vk <= 0 || vk > 255) return false;
    int self = static_cast<int>(a);
    if (self < 0 || self >= kActionCount) return false;
    for (int i = 0; i < kActionCount; ++i) {
        if (i != self && s.keys[i] == vk) {
            s.keys[i] = s.keys[self];
            break;
        }
    }
    s.keys[self] = vk;
    return true;
}

Action actionForKey(const Settings& s, int vk, bool* found) {
    for (int i = 0; i < kActionCount; ++i) {
        if (s.keys[i] == vk) {
            if (found) *found = true;
            return static_cast<Action>(i);
        }
    }
    if (found) *found = false;
    return Action::PanUp;
}

int effectiveVolumePercent(int master, int part) {
    return clampInt(master, 0, 10) * clampInt(part, 0, 10);
}

int effectiveSeKindPercent(int master, int se, int kind) {
    return clampInt(master, 0, 10) * clampInt(se, 0, 10) * clampInt(kind, 0, 10) / 10;
}

std::string clampArmyName(const std::string& utf8) {
    std::string clean;
    for (char c : utf8)
        if (c != '\n' && c != '\r') clean += c;
    std::string t = trimSpaces(clean);
    size_t chars = 0;
    size_t cut = t.size();
    for (size_t i = 0; i < t.size(); ++i) {
        if ((static_cast<unsigned char>(t[i]) & 0xC0) != 0x80) {
            if (chars == kMaxNameChars) {
                cut = i;
                break;
            }
            ++chars;
        }
    }
    return trimSpaces(t.substr(0, cut));
}

std::string clampFleetName(const std::string& utf8) {
    const std::string t = clampArmyName(utf8);
    return t.empty() ? std::string(kDefaultFleetName) : t;
}

namespace {

const char* const kSoundNames[kSoundKinds] = {"missile", "laser", "destroyed", "flagship"};
struct SoundItem {
    const char* name;
    int SoundTune::*field;
};
const SoundItem kSoundItems[] = {{"wavelength", &SoundTune::wavelength}, {"volume", &SoundTune::volume},
                                 {"start", &SoundTune::start},           {"end", &SoundTune::end},
                                 {"lowCut", &SoundTune::lowCut},         {"highCut", &SoundTune::highCut},
                                 {"wobbleRate", &SoundTune::wobbleRate}, {"wobbleDepth", &SoundTune::wobbleDepth}};

}  // namespace

std::string formatSoundLines(const SoundTune (&sound)[kSoundKinds]) {
    std::string t;
    for (int k = 0; k < kSoundKinds; ++k) {
        const SoundTune c = clampSoundTune(sound[k]);
        for (const SoundItem& it : kSoundItems)
            t += std::string("snd.") + kSoundNames[k] + "." + it.name + "=" + std::to_string(c.*it.field) + "\n";
    }
    return t;
}

std::string serializeSettings(const Settings& s) {
    std::string t = "format=16\n";
    for (int i = 0; i < kActionCount; ++i)
        t += "key." + std::to_string(i) + "=" + std::to_string(s.keys[i]) + "\n";
    t += "volume.master=" + std::to_string(s.masterVolume) + "\n";
    t += "volume.bgm=" + std::to_string(s.bgmVolume) + "\n";
    t += "volume.se=" + std::to_string(s.seVolume) + "\n";
    for (int k = 0; k < kSoundKinds; ++k)
        t += std::string("volume.se.") + kSoundNames[k] + "=" + std::to_string(s.seKindVolume[k]) + "\n";
    t += "fleetName=" + clampFleetName(s.fleetName) + "\n";
    t += "armyName=" + clampArmyName(s.armyName) + "\n";
    t += std::string("display.fullscreen=") + (s.fullscreen ? "1" : "0") + "\n";
    t += std::string("chat.filter=") + (s.chatFilter ? "1" : "0") + "\n";
    appendFilterSet(t, "title", s.titleFilter);
    appendFilterSet(t, "battle", s.battleFilter);
    appendTuneLines(t, s.tune);
    t += formatSoundLines(s.sound);
    return t;
}

std::string formatTuneLines(const WeaponTuning& tune) {
    std::string t;
    appendTuneLines(t, tune);
    return t;
}

Settings parseSettings(const std::string& text) {
    Settings r = defaultSettings();
    Settings fileKeys = defaultSettings();
    bool format5 = false;  // 5 以降はキーの割り当てを読む
    int format = 0;        // 版。既定値を変えた項目の行は、変える前の版のものを読み捨てる（版の行が無ければ読む）
    FilterFields newFields[2];  // [0] = タイトル、[1] = 戦闘
    FilterFields legacyFields;
    bool legacyEnabled[2] = {false, false};
    int legacyEnabledValue[2] = {1, 1};
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        std::string name = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        int v = 0;
        if (name == "format") {
            if (parseInt(value, v)) format5 = v >= 5 && v <= 16, format = v;
        } else if (name.compare(0, 4, "key.") == 0) {
            int idx = 0;
            std::string num = name.substr(4);
            if (num.empty() || num[0] == '-' || num[0] == '+') continue;
            if (!parseInt(num, idx) || idx < 0) continue;
            if (format == 9) {  // 版 9 は速度 5・6 の操作（番号 9・10）があった。捨てて、それより後ろを 2 つ前へ詰める
                if (idx >= 9 && idx <= 10) continue;
                if (idx >= 11) idx -= 2;
            }
            if (idx >= kActionCount) continue;
            if (!parseInt(value, v) || v < 1 || v > 255) continue;
            fileKeys.keys[idx] = v;
        } else if (name == "volume.master") {
            if (parseInt(value, v)) r.masterVolume = clampInt(v, 0, 10);
        } else if (name == "volume.bgm") {
            if (parseInt(value, v)) r.bgmVolume = clampInt(v, 0, 10);
        } else if (name == "volume.se") {
            if (parseInt(value, v)) r.seVolume = clampInt(v, 0, 10);
        } else if (name.compare(0, 10, "volume.se.") == 0) {
            for (int k = 0; k < kSoundKinds; ++k)
                if (name == std::string("volume.se.") + kSoundNames[k] && parseInt(value, v))
                    r.seKindVolume[k] = clampInt(v, 0, 10);
        } else if (name == "chat.filter") {
            if (parseInt(value, v)) r.chatFilter = v != 0;
        } else if (name == "display.fullscreen") {
            if (value == "0") r.fullscreen = false;
            if (value == "1") r.fullscreen = true;
        } else if (name.compare(0, 13, "filter.title.") == 0) {
            readFilterField(newFields[0], name.substr(13), value);
        } else if (name.compare(0, 14, "filter.battle.") == 0) {
            readFilterField(newFields[1], name.substr(14), value);
        } else if (name == "filter.title") {
            if (parseEnabled(value, v)) legacyEnabled[0] = true, legacyEnabledValue[0] = v;
        } else if (name == "filter.battle") {
            if (parseEnabled(value, v)) legacyEnabled[1] = true, legacyEnabledValue[1] = v;
        } else if (name.compare(0, 7, "filter.") == 0) {
            std::string item = name.substr(7);
            for (int i = 0; i < kFilterItemCount; ++i)
                if (item == kFilterItemNames[i] && parseInt(value, v)) legacyFields[2 + i] = {true, clampInt(v, 0, 100)};
        } else if (name.compare(0, 5, "tune.") == 0) {
            std::string item = name.substr(5);
            for (const TuneItem& it : kTuneItems)
                if (item == it.name && (format == 0 || format >= 12 || item != "fleetCircleRadius") && (format == 0 || format >= 13 || item != "missileRange") && (format == 0 || format >= 14 || item != "squadSpeed") && (format == 0 || format >= 15 || item != "torpidCount") && (format == 0 || format >= 16 || item != "laserMultiplier") && parseInt(value, v)) r.tune.*it.field = clampInt(v, it.lo, it.hi);
        } else if (name.compare(0, 4, "snd.") == 0) {  // 前の版の se.*・sample.*・sound.*・synth.*・tone.* の行は読み捨てる
            for (int k = 0; k < kSoundKinds; ++k)
                for (const SoundItem& it : kSoundItems)
                    if (name == std::string("snd.") + kSoundNames[k] + "." + it.name && parseInt(value, v)) {
                        r.sound[k].*it.field = v;
                        r.sound[k] = clampSoundTune(r.sound[k]);
                    }
        } else if (name == "fleetName") {
            r.fleetName = clampFleetName(value);
        } else if (name == "armyName") {
            r.armyName = clampArmyName(value);
        }
    }
    // 旧形式（filter.title=0/1 など）は両画面の初期値。新形式の行があればそちらが勝つ。
    for (int scr = 0; scr < 2; ++scr) {
        FilterSet& f = scr == 0 ? r.titleFilter : r.battleFilter;
        FilterFields legacy;
        for (int i = 2; i < 2 + kFilterItemCount; ++i) legacy[i] = legacyFields[i];
        if (legacyEnabled[scr]) legacy[0] = {true, legacyEnabledValue[scr]};
        applyFilterFields(f, legacy);
        applyFilterFields(f, newFields[scr]);
    }
    if (format5 && keysUnique(fileKeys)) {
        for (int i = 0; i < kActionCount; ++i) r.keys[i] = fileKeys.keys[i];
        // 版 10 までの既定（集合=G、レーザー=Q）のままなら、新しい既定（集合=Q、レーザー=G）にする。変えてあるキーはそのまま
        if (format < 11 && r.keys[static_cast<int>(Action::SquadronGather)] == 0x47 && r.keys[static_cast<int>(Action::Cannon)] == 0x51) {
            r.keys[static_cast<int>(Action::SquadronGather)] = 0x51;
            r.keys[static_cast<int>(Action::Cannon)] = 0x47;
        }
    }
    return r;
}

}  // namespace tdos
