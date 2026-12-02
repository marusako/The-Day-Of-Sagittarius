#include "core/settings.h"

#include <cstddef>

namespace tdos {

namespace {

const char* const kDefaultFleetName = "第1艦隊";
constexpr size_t kMaxNameChars = 16;
const char kWideSpace[] = "\xE3\x80\x80";  // U+3000

constexpr int kDefaultMissileInterval = 20;
constexpr int kMinMissileInterval = 5;
constexpr int kMaxMissileInterval = 100;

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

int& filterItem(FilterSettings& f, int i) {
    int* p[kFilterItemCount] = {&f.blur, &f.shift, &f.block, &f.grain, &f.dirt, &f.scan, &f.vignette, &f.highlight};
    return *p[i];
}
int filterItem(const FilterSettings& f, int i) { return filterItem(const_cast<FilterSettings&>(f), i); }

struct TuneItem {
    const char* name;
    int WeaponTuning::*field;
    int lo;
    int hi;
};
const TuneItem kTuneItems[] = {
    {"laserRange", &WeaponTuning::laserRange, 600, 5000},
    {"missileRange", &WeaponTuning::missileRange, 600, 5000},
    {"laserDamage", &WeaponTuning::laserDamage, 1, 5000},
    {"missileDamage", &WeaponTuning::missileDamage, 1, 5000},
    {"laserInterval", &WeaponTuning::laserInterval, 1, 200},
    {"missileSpeed", &WeaponTuning::missileSpeed, 50, 1000},
    {"missileHitRadius", &WeaponTuning::missileHitRadius, 1, 50},
    {"missilesPerFullFleet", &WeaponTuning::missilesPerFullFleet, 0, 100},
    {"fleetCircleRadius", &WeaponTuning::fleetCircleRadius, 50, 400},
    {"searchPercent", &WeaponTuning::searchPercent, 50, 200},
    {"speedPercent", &WeaponTuning::speedPercent, 50, 200},
    {"lockSquadMax", &WeaponTuning::lockSquadMax, 0, 5},
};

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
        case Action::SquadronDetach: return "分隊切り離し";
        case Action::SwitchMain: return "艦隊/分隊 切替";
        case Action::LockMain: return "視点を操作中の艦隊に固定";
        case Action::Torpid: return "ミサイル";
        case Action::SquadronGather: return "分隊集合";
        case Action::Cannon: return "レーザー切替";
    }
    return "";
}

FilterSettings defaultFilterSettings() {
    FilterSettings f;
    f.title = true;
    f.battle = true;
    f.blur = f.shift = f.block = f.grain = f.dirt = f.scan = f.vignette = f.highlight = 90;
    return f;
}

Settings defaultSettings() {
    Settings s;
    const int k[kActionCount] = {0x57, 0x53, 0x41, 0x44, 0x31, 0x32, 0x33, 0x34,
                                 0x35, 0x46, 0x52, 0x09, 0x43, 0x45, 0x47, 0x51};
    for (int i = 0; i < kActionCount; ++i) s.keys[i] = k[i];
    s.masterVolume = 10;
    s.bgmVolume = 7;
    s.seVolume = 8;
    s.fleetName = kDefaultFleetName;
    s.fullscreen = false;
    s.missileInterval = kDefaultMissileInterval;
    s.filter = defaultFilterSettings();
    s.tune = defaultWeaponTuning();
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

std::string clampFleetName(const std::string& utf8) {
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
    t = trimSpaces(t.substr(0, cut));
    return t.empty() ? std::string(kDefaultFleetName) : t;
}

std::string serializeSettings(const Settings& s) {
    std::string t = "format=5\n";
    for (int i = 0; i < kActionCount; ++i)
        t += "key." + std::to_string(i) + "=" + std::to_string(s.keys[i]) + "\n";
    t += "volume.master=" + std::to_string(s.masterVolume) + "\n";
    t += "volume.bgm=" + std::to_string(s.bgmVolume) + "\n";
    t += "volume.se=" + std::to_string(s.seVolume) + "\n";
    t += "fleetName=" + clampFleetName(s.fleetName) + "\n";
    t += std::string("display.fullscreen=") + (s.fullscreen ? "1" : "0") + "\n";
    t += "combat.missileInterval=" + std::to_string(clampInt(s.missileInterval, kMinMissileInterval, kMaxMissileInterval)) + "\n";
    const FilterSettings& f = s.filter;
    t += std::string("filter.title=") + (f.title ? "1" : "0") + "\n";
    t += std::string("filter.battle=") + (f.battle ? "1" : "0") + "\n";
    for (int i = 0; i < kFilterItemCount; ++i)
        t += std::string("filter.") + kFilterItemNames[i] + "=" + std::to_string(clampInt(filterItem(f, i), 0, 100)) + "\n";
    for (const TuneItem& it : kTuneItems)
        t += std::string("tune.") + it.name + "=" + std::to_string(clampInt(s.tune.*it.field, it.lo, it.hi)) + "\n";
    return t;
}

Settings parseSettings(const std::string& text) {
    Settings r = defaultSettings();
    Settings fileKeys = defaultSettings();
    bool format5 = false;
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
            if (parseInt(value, v) && v == 5) format5 = true;
        } else if (name.compare(0, 4, "key.") == 0) {
            int idx = 0;
            std::string num = name.substr(4);
            if (num.empty() || num[0] == '-' || num[0] == '+') continue;
            if (!parseInt(num, idx) || idx < 0 || idx >= kActionCount) continue;
            if (!parseInt(value, v) || v < 1 || v > 255) continue;
            fileKeys.keys[idx] = v;
        } else if (name == "volume.master") {
            if (parseInt(value, v)) r.masterVolume = clampInt(v, 0, 10);
        } else if (name == "volume.bgm") {
            if (parseInt(value, v)) r.bgmVolume = clampInt(v, 0, 10);
        } else if (name == "volume.se") {
            if (parseInt(value, v)) r.seVolume = clampInt(v, 0, 10);
        } else if (name == "display.fullscreen") {
            if (value == "0") r.fullscreen = false;
            if (value == "1") r.fullscreen = true;
        } else if (name == "combat.missileInterval") {
            if (parseInt(value, v)) r.missileInterval = clampInt(v, kMinMissileInterval, kMaxMissileInterval);
        } else if (name == "filter.title") {
            if (value == "0") r.filter.title = false;
            if (value == "1") r.filter.title = true;
        } else if (name == "filter.battle") {
            if (value == "0") r.filter.battle = false;
            if (value == "1") r.filter.battle = true;
        } else if (name.compare(0, 7, "filter.") == 0) {
            std::string item = name.substr(7);
            for (int i = 0; i < kFilterItemCount; ++i)
                if (item == kFilterItemNames[i] && parseInt(value, v)) filterItem(r.filter, i) = clampInt(v, 0, 100);
        } else if (name.compare(0, 5, "tune.") == 0) {
            std::string item = name.substr(5);
            for (const TuneItem& it : kTuneItems)
                if (item == it.name && parseInt(value, v)) r.tune.*it.field = clampInt(v, it.lo, it.hi);
        } else if (name == "fleetName") {
            r.fleetName = clampFleetName(value);
        }
    }
    if (format5 && keysUnique(fileKeys)) {
        for (int i = 0; i < kActionCount; ++i) r.keys[i] = fileKeys.keys[i];
    }
    return r;
}

}  // namespace tdos
