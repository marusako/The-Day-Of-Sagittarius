// 計画 72: 効果音の種類ごとの音量（core 部分）。
#include "core/settings.h"
#include "test_main.h"

#include <string>

using namespace tdos;

namespace {
const char* const kKeys[kSoundKinds] = {"volume.se.missile=", "volume.se.laser=",
                                        "volume.se.destroyed=", "volume.se.flagship="};
}

TEST(se_kind_default_all_ten) {
    Settings s = defaultSettings();
    for (int i = 0; i < kSoundKinds; ++i) CHECK_EQ(s.seKindVolume[i], 10);
}

TEST(se_kind_effective_percent) {
    CHECK_EQ(effectiveSeKindPercent(10, 10, 10), 100);
    CHECK_EQ(effectiveSeKindPercent(10, 8, 10), 80);
    CHECK_EQ(effectiveSeKindPercent(10, 8, 10), effectiveVolumePercent(10, 8));
    CHECK_EQ(effectiveSeKindPercent(10, 8, 5), 40);
    CHECK_EQ(effectiveSeKindPercent(10, 8, 0), 0);
    CHECK_EQ(effectiveSeKindPercent(5, 5, 5), 12);
    CHECK_EQ(effectiveSeKindPercent(0, 8, 10), 0);
}

TEST(se_kind_effective_percent_clamps) {
    CHECK_EQ(effectiveSeKindPercent(15, 10, 10), 100);
    CHECK_EQ(effectiveSeKindPercent(-3, 10, 10), 0);
    CHECK_EQ(effectiveSeKindPercent(10, 10, 99), 100);
}

TEST(se_kind_serialize_lines_after_volume_se) {
    Settings s = defaultSettings();
    s.seKindVolume[0] = 1;
    s.seKindVolume[1] = 2;
    s.seKindVolume[2] = 3;
    s.seKindVolume[3] = 4;
    std::string t = serializeSettings(s);
    size_t base = t.find("volume.se=");
    CHECK(base != std::string::npos);
    for (int i = 0; i < kSoundKinds; ++i) {
        std::string line = std::string(kKeys[i]) + std::to_string(i + 1);
        size_t p = t.find(line);
        CHECK(p != std::string::npos);
        if (base != std::string::npos && p != std::string::npos) CHECK(p > base);
    }
}

TEST(se_kind_roundtrip) {
    Settings s = defaultSettings();
    s.seKindVolume[0] = 0;
    s.seKindVolume[1] = 4;
    s.seKindVolume[2] = 7;
    s.seKindVolume[3] = 9;
    Settings r = parseSettings(serializeSettings(s));
    for (int i = 0; i < kSoundKinds; ++i) CHECK_EQ(r.seKindVolume[i], s.seKindVolume[i]);
}

TEST(se_kind_parse_clamps_and_ignores_non_numbers) {
    Settings r = parseSettings("format=16\nvolume.se.laser=15\nvolume.se.missile=-3\n");
    CHECK_EQ(r.seKindVolume[0], 0);
    CHECK_EQ(r.seKindVolume[1], 10);
    Settings q = parseSettings("format=16\nvolume.se.laser=loud\n");
    CHECK_EQ(q.seKindVolume[1], 10);
}

TEST(se_kind_parse_missing_keys_default_ten) {
    Settings r = parseSettings("format=16\nvolume.se=5\n");
    for (int i = 0; i < kSoundKinds; ++i) CHECK_EQ(r.seKindVolume[i], 10);
}

TEST(se_kind_parse_partial_keys) {
    Settings r = parseSettings("format=16\nvolume.se.laser=3\nvolume.se.flagship=6\n");
    CHECK_EQ(r.seKindVolume[0], 10);
    CHECK_EQ(r.seKindVolume[1], 3);
    CHECK_EQ(r.seKindVolume[2], 10);
    CHECK_EQ(r.seKindVolume[3], 6);
}
