#include "core/update.h"

namespace tdos {

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool isHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

std::string trim(const std::string& s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && isSpace(s[b])) ++b;
    while (e > b && isSpace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::string toLower(std::string s) {
    for (auto& c : s) c = lower(c);
    return s;
}

bool isHexOfLength(const std::string& s, size_t n) {
    if (s.size() != n) return false;
    for (char c : s)
        if (!isHex(c)) return false;
    return true;
}

}  // namespace

bool shouldUpdate(const std::string& localBuildId, const std::string& remoteBuildId) {
    const std::string remote = trim(remoteBuildId);
    if (!isHexOfLength(remote, 40)) return false;
    const std::string local = trim(localBuildId);
    if (local.empty() || local == "dev") return false;
    return toLower(local) != toLower(remote);
}

std::string parseSha256File(const std::string& text) {
    const std::string t = trim(text);
    size_t e = 0;
    while (e < t.size() && !isSpace(t[e])) ++e;
    const std::string word = t.substr(0, e);
    return isHexOfLength(word, 64) ? toLower(word) : std::string();
}

}  // namespace tdos
