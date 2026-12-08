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
    CHECK_EQ(S(kVersionString), S("0.6.0"));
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
    CHECK_EQ(S(kUpdateExeName), S("TDOS-\xCE\xB1.exe"));  // TDOS-α.exe（UTF-8）
}

// 段階 118: β版（友達向けの release）の配布先と名前。GitHub の「最新の正式 release」を見る（alpha は pre-release なので選ばれない）。
TEST(update_source_of_beta_is_the_latest_release) {
    const std::string url = S(kBetaChannel.updateBaseUrl);
    CHECK_EQ(url.substr(0, 8), S("https://"));
    CHECK(url.size() > 25);
    CHECK_EQ(url.substr(url.size() - 26), S("/releases/latest/download/"));
    CHECK_EQ(S(kBetaChannel.zipName), S("TDOS-beta.zip"));
    CHECK_EQ(S(kBetaChannel.exeName), S("TDOS-\xCE\xB2.exe"));  // TDOS-β.exe（UTF-8）
    CHECK_EQ(S(kBetaChannel.title), S("TDOS-β版"));
}

TEST(channels_do_not_share_download_names) {
    CHECK(S(kAlphaChannel.zipName) != S(kBetaChannel.zipName));
    CHECK(S(kAlphaChannel.exeName) != S(kBetaChannel.exeName));
    CHECK(S(kAlphaChannel.updateBaseUrl) != S(kBetaChannel.updateBaseUrl));
    for (const ChannelInfo* c : {&kAlphaChannel, &kBetaChannel}) {
        for (const char* p = c->zipName; *p; ++p) CHECK(static_cast<unsigned char>(*p) < 0x80);  // zip の名前は ASCII
    }
}

TEST(feedback_url_is_https_and_points_to_the_issue_template) {
    const std::string u = S(kFeedbackUrl);
    CHECK_EQ(u.substr(0, 8), S("https://"));
    CHECK(u.find("/issues/new") != std::string::npos);
    CHECK(u.find("template=feedback.yml") != std::string::npos);
}

// ウィンドウの題名（UTF-16）が、UTF-8 の名前と同じ文字であること（β版の題名が α版にならない）。
TEST(channel_wide_title_matches_the_title) {
    CHECK(std::wstring(kAlphaChannel.titleW) == std::wstring(L"TDOS-\u03b1\u7248"));
    CHECK(std::wstring(kBetaChannel.titleW) == std::wstring(L"TDOS-\u03b2\u7248"));
    CHECK(std::wstring(kAlphaChannel.titleW) != std::wstring(kBetaChannel.titleW));
}
