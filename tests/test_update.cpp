#include "core/update.h"
#include "test_main.h"

#include <string>

using namespace tdos;

namespace {
const std::string A40 = "0123456789abcdef0123456789abcdef01234567";
const std::string B40 = "fedcba9876543210fedcba9876543210fedcba98";
std::string up(std::string s) {
    for (auto& c : s)
        if (c >= 'a' && c <= 'f') c = static_cast<char>(c - 'a' + 'A');
    return s;
}
const std::string H64 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
}  // namespace

TEST(update_differing_ids_update) { CHECK(shouldUpdate(A40, B40)); }
TEST(update_same_ids_no_update) { CHECK(!shouldUpdate(A40, A40)); }
TEST(update_case_insensitive_same) {
    CHECK(!shouldUpdate(A40, up(A40)));
    CHECK(!shouldUpdate(up(A40), A40));
}
TEST(update_remote_must_be_40_hex) {
    CHECK(!shouldUpdate(A40, A40.substr(0, 39)));
    CHECK(!shouldUpdate(A40, B40 + "0"));
    CHECK(!shouldUpdate(A40, "g" + B40.substr(1)));
    CHECK(!shouldUpdate(A40, ""));
    CHECK(!shouldUpdate(A40, "   \n"));
    CHECK(!shouldUpdate(A40, "<html>not found</html>"));
}
TEST(update_remote_whitespace_trimmed) {
    CHECK(shouldUpdate(A40, B40 + "\n"));
    CHECK(shouldUpdate(A40, " \t" + B40 + "\r\n"));
    CHECK(!shouldUpdate(A40, A40 + "\r\n"));
    CHECK(!shouldUpdate(A40, A40.substr(0, 39) + "\n"));
}
TEST(update_local_empty_or_dev_no_update) {
    CHECK(!shouldUpdate("", B40));
    CHECK(!shouldUpdate("   ", B40));
    CHECK(!shouldUpdate("dev", B40));
    CHECK(!shouldUpdate(" dev\n", B40));
    CHECK(!shouldUpdate("\tdev ", B40));
}
TEST(update_local_non_hex_still_compared) {
    CHECK(shouldUpdate("unknown", B40));
    CHECK(shouldUpdate("abc123", B40));
    CHECK(shouldUpdate(A40.substr(0, 39), A40));
}
TEST(update_local_whitespace_trimmed_when_compared) {
    CHECK(!shouldUpdate(" " + A40 + "\n", A40));
}

TEST(sha256_basic_format) { CHECK_EQ(parseSha256File(H64 + "  win.zip\n"), H64); }
TEST(sha256_crlf) { CHECK_EQ(parseSha256File(H64 + "  win.zip\r\n"), H64); }
TEST(sha256_uppercase_to_lower) { CHECK_EQ(parseSha256File(up(H64) + "  win.zip\n"), H64); }
TEST(sha256_surrounding_whitespace) {
    CHECK_EQ(parseSha256File("  \t" + H64 + "  win.zip  \n\n"), H64);
}
TEST(sha256_only_first_word) {
    CHECK_EQ(parseSha256File(H64 + " *other name.zip extra\n"), H64);
}
TEST(sha256_hex_only_line) {
    CHECK_EQ(parseSha256File(H64), H64);
    CHECK_EQ(parseSha256File(H64 + "\n"), H64);
}
TEST(sha256_invalid_returns_empty) {
    CHECK_EQ(parseSha256File(H64.substr(0, 63) + "  win.zip\n"), std::string());
    CHECK_EQ(parseSha256File(H64 + "0  win.zip\n"), std::string());
    CHECK_EQ(parseSha256File("g" + H64.substr(1) + "  win.zip\n"), std::string());
    CHECK_EQ(parseSha256File(""), std::string());
    CHECK_EQ(parseSha256File("  \r\n\t"), std::string());
    CHECK_EQ(parseSha256File("win.zip\n"), std::string());
}
