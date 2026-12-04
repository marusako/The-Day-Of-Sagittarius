#include "core/version.h"
#include "test_main.h"

#include <cctype>
#include <string>

using namespace tdos;

namespace {
std::string S(const char* s) { return std::string(s); }
}  // namespace

// "MAJOR.MINOR.PATCH"（数字 3 つを '.' でつなぐ）であること。
TEST(version_string_is_three_numbers) {
    const std::string v = S(kVersionString);
    int dots = 0;
    bool partHasDigit = false;
    bool ok = !v.empty();
    for (char ch : v) {
        if (ch == '.') {
            if (!partHasDigit) ok = false;
            ++dots;
            partHasDigit = false;
        } else if (std::isdigit(static_cast<unsigned char>(ch))) {
            partHasDigit = true;
        } else {
            ok = false;
        }
    }
    if (!partHasDigit) ok = false;
    CHECK(ok);
    CHECK_EQ(dots, 2);
}

TEST(version_initial_value) {
    CHECK_EQ(S(kVersionString), S("0.2.0"));
}

TEST(version_releases_url_is_https) {
    const std::string u = S(kReleasesUrl);
    CHECK(u.size() > 8);
    CHECK_EQ(u.substr(0, 8), S("https://"));
}

TEST(version_game_title) {
    CHECK_EQ(S(kGameTitle), S("TDOS-α版"));
}

// α版の配布先と配布物の名前。GitHub の配布ファイル名は ASCII にする（他の文字は置き換えられうる）。
TEST(update_source_is_alpha_release) {
    CHECK_EQ(S(kUpdateBaseUrl), S("https://github.com/marusako/The-Day-Of-Sagittarius/releases/download/alpha/"));
    CHECK_EQ(S(kUpdateZipName), S("TDOS-alpha.zip"));
    CHECK_EQ(S(kUpdateExeName), S("TDOS-alpha.exe"));
}
