#include "core/cheat.h"

namespace tdos {

namespace {

char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool isTrim(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

}  // namespace

bool CheatKeyBuffer::push(char c) {
    static const std::string kWord = "yuki";
    history_ += lower(c);
    if (history_.size() > kWord.size()) history_.erase(0, history_.size() - kWord.size());
    if (history_ == kWord) {
        history_.clear();
        return true;
    }
    return false;
}

CheatCommand parseCheatCommand(const std::string& text) {
    size_t b = 0;
    size_t e = text.size();
    while (b < e && isTrim(text[b])) ++b;
    while (e > b && isTrim(text[e - 1])) --e;
    std::string t;
    for (size_t i = b; i < e; ++i) t += lower(text[i]);
    if (t == "scan") return CheatCommand::Scan;
    if (t == "warp") return CheatCommand::Warp;
    if (t == "hack") return CheatCommand::Hack;
    return CheatCommand::Unknown;
}

}  // namespace tdos
