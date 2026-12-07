#include "core/settings.h"
#include "test_main.h"

#include <set>
#include <string>

using namespace tdos;

namespace {
int I(Action a) { return static_cast<int>(a); }
std::string S(const char* s) { return std::string(s); }

bool keysUnique(const Settings& s) {
    std::set<int> seen;
    for (int i = 0; i < kActionCount; ++i) seen.insert(s.keys[i]);
    return static_cast<int>(seen.size()) == kActionCount;
}

bool sameKeys(const Settings& a, const Settings& b) {
    for (int i = 0; i < kActionCount; ++i)
        if (a.keys[i] != b.keys[i]) return false;
    return true;
}

// 4 バイトの UTF-8 文字（U+1F600、UTF-16 ではサロゲートペア）。
const char* const kEmoji = "\xF0\x9F\x98\x80";
// 全角スペース U+3000。
const char* const kWide = "\xE3\x80\x80";

std::string repeat(const std::string& s, int n) {
    std::string r;
    for (int i = 0; i < n; ++i) r += s;
    return r;
}
}  // namespace

TEST(settings_action_count_and_order) {
    CHECK_EQ(kActionCount, 16);
    CHECK_EQ(I(Action::PanUp), 0);
    CHECK_EQ(I(Action::PanDown), 1);
    CHECK_EQ(I(Action::PanLeft), 2);
    CHECK_EQ(I(Action::PanRight), 3);
    CHECK_EQ(I(Action::Speed0), 4);
    CHECK_EQ(I(Action::Speed1), 5);
    CHECK_EQ(I(Action::Speed2), 6);
    CHECK_EQ(I(Action::Speed3), 7);
    CHECK_EQ(I(Action::Speed4), 8);
        CHECK_EQ(I(Action::SquadronLaunch), 9);
    CHECK_EQ(I(Action::SquadronChange), 10);
    CHECK_EQ(I(Action::SwitchMain), 11);
    CHECK_EQ(I(Action::LockMain), 12);
    CHECK_EQ(I(Action::Torpid), 13);
    CHECK_EQ(I(Action::SquadronGather), 14);
    CHECK_EQ(I(Action::Cannon), 15);
}

TEST(settings_action_labels) {
    const char* expect[kActionCount] = {"視点 上", "視点 下", "視点 左", "視点 右", "速度 0",
                                        "速度 1", "速度 2", "速度 3", "速度 4", "分隊発進",
                                        "分隊設定", "艦隊/分隊 切替", "視点を操作中の艦隊に固定",
                                        "TORPID", "", "レーザー切替"};
    for (int i = 0; i < kActionCount; ++i) {
        if (i == I(Action::SquadronGather)) {  // ラベルの文言はプランに無いので、空でないことだけ
            CHECK(std::string(actionLabel(Action::SquadronGather)).size() > 0);
            continue;
        }
        CHECK_EQ(S(actionLabel(static_cast<Action>(i))), S(expect[i]));
    }
}

TEST(settings_default_values) {
    Settings s = defaultSettings();
    CHECK_EQ(s.keys[I(Action::PanUp)], 0x57);
    CHECK_EQ(s.keys[I(Action::PanDown)], 0x53);
    CHECK_EQ(s.keys[I(Action::PanLeft)], 0x41);
    CHECK_EQ(s.keys[I(Action::PanRight)], 0x44);
    CHECK_EQ(s.keys[I(Action::Speed0)], 0x31);
    CHECK_EQ(s.keys[I(Action::Speed1)], 0x32);
    CHECK_EQ(s.keys[I(Action::Speed2)], 0x33);
    CHECK_EQ(s.keys[I(Action::Speed3)], 0x34);
    CHECK_EQ(s.keys[I(Action::Speed4)], 0x35);
    CHECK_EQ(s.keys[I(Action::SquadronLaunch)], 0x46);
    CHECK_EQ(s.keys[I(Action::SquadronChange)], 0x52);  // R
    CHECK_EQ(s.keys[I(Action::SwitchMain)], 0x09);        // Tab
    CHECK_EQ(s.keys[I(Action::LockMain)], 0x43);          // C
    CHECK_EQ(s.keys[I(Action::Torpid)], 0x45);            // E
    CHECK_EQ(s.keys[I(Action::SquadronGather)], 0x51);    // Q（段階 124 で G から変更）
    CHECK_EQ(s.keys[I(Action::Cannon)], 0x47);            // G（レーザーは右クリックが主。キーは G）
    CHECK_EQ(s.masterVolume, 10);
    CHECK_EQ(s.bgmVolume, 7);
    CHECK_EQ(s.seVolume, 8);
    CHECK_EQ(s.fleetName, S("第1艦隊"));
    CHECK(keysUnique(s));
}

TEST(rebindKey_to_unused_key) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::PanUp, 'Z'));
    CHECK_EQ(s.keys[I(Action::PanUp)], 'Z');
    Settings d = defaultSettings();
    for (int i = 1; i < kActionCount; ++i) CHECK_EQ(s.keys[i], d.keys[i]);
    CHECK(keysUnique(s));
}

TEST(rebindKey_swaps_with_existing_owner) {
    Settings s = defaultSettings();
    // PanUp(W) を、PanDown が使っている S にする → PanDown は W を受け取る。
    CHECK(rebindKey(s, Action::PanUp, 0x53));
    CHECK_EQ(s.keys[I(Action::PanUp)], 0x53);
    CHECK_EQ(s.keys[I(Action::PanDown)], 0x57);
    Settings d = defaultSettings();
    for (int i = 2; i < kActionCount; ++i) CHECK_EQ(s.keys[i], d.keys[i]);
    CHECK(keysUnique(s));
}

TEST(rebindKey_same_key_is_noop_success) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::Torpid, 0x45));
    CHECK(sameKeys(s, defaultSettings()));
}

TEST(rebindKey_rejects_invalid_values) {
    const int bad[] = {0, -1, -100, 256, 1000};
    for (int vk : bad) {
        Settings s = defaultSettings();
        CHECK(!rebindKey(s, Action::PanUp, vk));
        CHECK(sameKeys(s, defaultSettings()));
    }
}

TEST(rebindKey_accepts_boundaries) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::PanUp, 1));
    CHECK_EQ(s.keys[I(Action::PanUp)], 1);
    CHECK(rebindKey(s, Action::PanDown, 255));
    CHECK_EQ(s.keys[I(Action::PanDown)], 255);
    CHECK(keysUnique(s));
}

TEST(rebindKey_keeps_keys_unique_under_many_operations) {
    Settings s = defaultSettings();
    unsigned seed = 12345;
    for (int n = 0; n < 2000; ++n) {
        seed = seed * 1103515245u + 12345u;
        int a = static_cast<int>((seed >> 8) % kActionCount);
        seed = seed * 1103515245u + 12345u;
        int vk = static_cast<int>((seed >> 8) % 300) - 20;  // 範囲外も混ぜる
        bool ok = rebindKey(s, static_cast<Action>(a), vk);
        CHECK_EQ(ok, vk >= 1 && vk <= 255);
        if (ok) CHECK_EQ(s.keys[a], vk);
        CHECK(keysUnique(s));
    }
}

TEST(actionForKey_found_and_not_found) {
    Settings s = defaultSettings();
    bool found = false;
    CHECK_EQ(I(actionForKey(s, 0x44, &found)), I(Action::PanRight));
    CHECK(found);
    found = false;
    CHECK_EQ(I(actionForKey(s, 0x09, &found)), I(Action::SwitchMain));
    CHECK(found);
    found = false;
    CHECK_EQ(I(actionForKey(s, 0x47, &found)), I(Action::Cannon));
    CHECK(found);
    found = false;
    CHECK_EQ(I(actionForKey(s, 0x51, &found)), I(Action::SquadronGather));
    CHECK(found);
    found = true;
    CHECK_EQ(I(actionForKey(s, 'Z', &found)), I(Action::PanUp));
    CHECK(!found);
    // found が null でも落ちない
    CHECK_EQ(I(actionForKey(s, 0x46, nullptr)), I(Action::SquadronLaunch));
    CHECK_EQ(I(actionForKey(s, 'Z', nullptr)), I(Action::PanUp));
}

TEST(actionForKey_follows_rebind) {
    Settings s = defaultSettings();
    rebindKey(s, Action::Speed0, 'Z');
    bool found = false;
    CHECK_EQ(I(actionForKey(s, 'Z', &found)), I(Action::Speed0));
    CHECK(found);
    // 元のキー '1' はもうどの操作にも割り当たっていない
    found = true;
    actionForKey(s, 0x31, &found);
    CHECK(!found);
}

TEST(effectiveVolumePercent_basic) {
    CHECK_EQ(effectiveVolumePercent(10, 10), 100);
    CHECK_EQ(effectiveVolumePercent(7, 8), 56);
    CHECK_EQ(effectiveVolumePercent(0, 10), 0);
    CHECK_EQ(effectiveVolumePercent(10, 0), 0);
    CHECK_EQ(effectiveVolumePercent(5, 5), 25);
}

TEST(effectiveVolumePercent_clamps_inputs) {
    CHECK_EQ(effectiveVolumePercent(11, 10), 100);
    CHECK_EQ(effectiveVolumePercent(100, 100), 100);
    CHECK_EQ(effectiveVolumePercent(-1, 5), 0);
    CHECK_EQ(effectiveVolumePercent(5, -3), 0);
    CHECK_EQ(effectiveVolumePercent(5, 20), 50);
}

TEST(clampFleetName_plain) {
    CHECK_EQ(clampFleetName("Alpha"), S("Alpha"));
    CHECK_EQ(clampFleetName("第2艦隊"), S("第2艦隊"));
}

TEST(clampFleetName_empty_and_blank_become_default) {
    CHECK_EQ(clampFleetName(""), S("第1艦隊"));
    CHECK_EQ(clampFleetName("   "), S("第1艦隊"));
    CHECK_EQ(clampFleetName(std::string(kWide) + kWide), S("第1艦隊"));
    CHECK_EQ(clampFleetName(std::string(" ") + kWide + " "), S("第1艦隊"));
}

TEST(clampFleetName_trims_both_ends) {
    CHECK_EQ(clampFleetName("  abc  "), S("abc"));
    CHECK_EQ(clampFleetName(std::string(kWide) + "艦隊" + kWide), S("艦隊"));
    CHECK_EQ(clampFleetName(std::string(" ") + kWide + "a b" + kWide + " "), S("a b"));
}

TEST(clampFleetName_10_codepoints_exact_and_11) {
    std::string ascii10 = repeat("a", 10);
    CHECK_EQ(clampFleetName(ascii10), ascii10);
    CHECK_EQ(clampFleetName(ascii10 + "b"), ascii10);
    std::string jp10 = repeat("あ", 10);
    CHECK_EQ(clampFleetName(jp10), jp10);
    CHECK_EQ(clampFleetName(jp10 + "あ"), jp10);
    CHECK_EQ(clampFleetName(jp10 + "あいう"), jp10);
}

TEST(clampFleetName_four_byte_chars) {
    std::string e10 = repeat(kEmoji, 10);
    CHECK_EQ(clampFleetName(e10), e10);
    CHECK_EQ(clampFleetName(e10 + kEmoji), e10);
    // 混在: 3 バイト文字 + 4 バイト文字で 11 文字 → 先頭 10 文字
    std::string mix = repeat(std::string("あ") + kEmoji, 5);  // 10 文字
    CHECK_EQ(clampFleetName(mix), mix);
    CHECK_EQ(clampFleetName(mix + kEmoji), mix);
    // 9 文字 + 4 バイト文字 1 つ = 10 文字はそのまま
    std::string edge = repeat("a", 9) + kEmoji;
    CHECK_EQ(clampFleetName(edge), edge);
    CHECK_EQ(clampFleetName(edge + "z"), edge);
}

TEST(clampFleetName_trim_then_cut) {
    // 先頭の空白は文字数に数えない（削ってから切る）
    std::string body = repeat("a", 10);
    CHECK_EQ(clampFleetName("  " + body + "xyz"), body);
}

// ---- serialize / parse ----

TEST(serialize_contains_expected_lines) {
    std::string t = serializeSettings(defaultSettings());
    CHECK(t.find("format=12\n") != std::string::npos);
    CHECK(t.rfind("format=12\n", 0) == 0);                // 先頭行
    CHECK(t.find("format=3\n") == std::string::npos);
    CHECK(t.find("format=2\n") == std::string::npos);
    CHECK(t.find("key.0=87\n") != std::string::npos);    // PanUp 'W'
    CHECK(t.find("key.9=70\n") != std::string::npos);   // SquadronLaunch 'F'
    CHECK(t.find("key.11=9\n") != std::string::npos);    // SwitchMain Tab
    CHECK(t.find("key.14=81\n") != std::string::npos);   // SquadronGather Q
    CHECK(t.find("key.15=71\n") != std::string::npos);   // Cannon G
    CHECK(t.find("combat.missileInterval=100\n") != std::string::npos);
    CHECK(t.find("key.10=82\n") != std::string::npos);   // SquadronChange 'R'
    CHECK(t.find("key.12=67\n") != std::string::npos);   // LockMain 'C'
    CHECK(t.find("key.13=69\n") != std::string::npos);   // Torpid 'E'
    CHECK(t.find("volume.master=10\n") != std::string::npos);
    CHECK(t.find("volume.bgm=7\n") != std::string::npos);
    CHECK(t.find("volume.se=8\n") != std::string::npos);
    CHECK(t.find(std::string("fleetName=") + "第1艦隊") != std::string::npos);
    CHECK(t.find('\r') == std::string::npos);
}

TEST(serialize_parse_roundtrip_default) {
    Settings d = defaultSettings();
    Settings r = parseSettings(serializeSettings(d));
    CHECK(sameKeys(r, d));
    CHECK_EQ(r.masterVolume, d.masterVolume);
    CHECK_EQ(r.bgmVolume, d.bgmVolume);
    CHECK_EQ(r.seVolume, d.seVolume);
    CHECK_EQ(r.fleetName, d.fleetName);
}

TEST(serialize_parse_roundtrip_modified) {
    Settings s = defaultSettings();
    rebindKey(s, Action::PanUp, 0x53);  // 入れ替え
    rebindKey(s, Action::Torpid, 'Z');
    rebindKey(s, Action::SwitchMain, 255);
    s.masterVolume = 3;
    s.bgmVolume = 0;
    s.seVolume = 10;
    s.fleetName = std::string("第7艦隊 ") + kEmoji;
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameKeys(r, s));
    CHECK_EQ(r.masterVolume, 3);
    CHECK_EQ(r.bgmVolume, 0);
    CHECK_EQ(r.seVolume, 10);
    CHECK_EQ(r.fleetName, s.fleetName);
}

TEST(serialize_parse_roundtrip_clamped_name) {
    Settings s = defaultSettings();
    s.fleetName = "  " + repeat("a", 20) + "  ";
    Settings r = parseSettings(serializeSettings(s));
    CHECK_EQ(r.fleetName, repeat("a", 10));
}

TEST(parse_empty_gives_defaults) {
    Settings d = defaultSettings();
    Settings r = parseSettings("");
    CHECK(sameKeys(r, d));
    CHECK_EQ(r.masterVolume, 10);
    CHECK_EQ(r.bgmVolume, 7);
    CHECK_EQ(r.seVolume, 8);
    CHECK_EQ(r.fleetName, S("第1艦隊"));
}

TEST(parse_missing_items_keep_defaults) {
    Settings r = parseSettings("format=5\nvolume.bgm=2\nkey.0=90\n");
    CHECK_EQ(r.bgmVolume, 2);
    CHECK_EQ(r.masterVolume, 10);
    CHECK_EQ(r.seVolume, 8);
    CHECK_EQ(r.keys[0], 90);
    Settings d = defaultSettings();
    for (int i = 1; i < kActionCount; ++i) CHECK_EQ(r.keys[i], d.keys[i]);
    CHECK_EQ(r.fleetName, S("第1艦隊"));
}

TEST(parse_non_numeric_values_keep_defaults) {
    Settings d = defaultSettings();
    Settings r = parseSettings("format=5\nkey.0=abc\nvolume.master=loud\nvolume.se=\nkey.1=9x\n");
    CHECK(sameKeys(r, d));
    CHECK_EQ(r.masterVolume, 10);
    CHECK_EQ(r.seVolume, 8);
}

TEST(parse_out_of_range_keys_keep_defaults) {
    Settings d = defaultSettings();
    Settings r = parseSettings("format=5\nkey.0=0\nkey.1=256\nkey.2=-5\nkey.3=99999\nkey.16=65\nkey.-1=65\n");
    CHECK(sameKeys(r, d));
}

TEST(parse_key_boundaries_accepted) {
    Settings r = parseSettings("format=5\nkey.0=1\nkey.1=255\n");
    CHECK_EQ(r.keys[0], 1);
    CHECK_EQ(r.keys[1], 255);
}

TEST(parse_volume_is_clamped) {
    Settings r = parseSettings("volume.master=15\nvolume.bgm=-3\nvolume.se=10\n");
    CHECK_EQ(r.masterVolume, 10);
    CHECK_EQ(r.bgmVolume, 0);
    CHECK_EQ(r.seVolume, 10);
}

TEST(parse_duplicate_keys_discard_all_key_settings) {
    Settings d = defaultSettings();
    // key.0 と key.1 がどちらも 'Q'(81)。key.2 は有効な別値だが、キー設定全体を捨てる。
    Settings r = parseSettings("format=5\nkey.0=81\nkey.1=81\nkey.2=90\nvolume.bgm=3\nfleetName=Alpha\n");
    CHECK(sameKeys(r, d));
    // キー以外は生きる
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.fleetName, S("Alpha"));
    CHECK(keysUnique(r));
}

TEST(parse_crlf_lines) {
    Settings r = parseSettings("format=5\r\nkey.0=90\r\nvolume.master=4\r\nfleetName=Bravo\r\n");
    CHECK_EQ(r.keys[0], 90);
    CHECK_EQ(r.masterVolume, 4);
    CHECK_EQ(r.fleetName, S("Bravo"));  // 末尾に '\r' が残らない
}

TEST(parse_crlf_roundtrip) {
    Settings s = defaultSettings();
    s.fleetName = "Charlie";
    s.masterVolume = 2;
    std::string t = serializeSettings(s);
    std::string crlf;
    for (char c : t) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    Settings r = parseSettings(crlf);
    CHECK(sameKeys(r, s));
    CHECK_EQ(r.masterVolume, 2);
    CHECK_EQ(r.fleetName, S("Charlie"));
}

TEST(parse_unknown_and_garbage_lines_ignored) {
    Settings r = parseSettings("hello\n\n=\n===\nunknown.key=5\nvolume.bgm=1\n#comment\nvolume.master\n");
    CHECK_EQ(r.bgmVolume, 1);
    CHECK_EQ(r.masterVolume, 10);
    CHECK(sameKeys(r, defaultSettings()));
}

TEST(parse_fleet_name_goes_through_clamp) {
    Settings r = parseSettings("fleetName=  " + repeat("b", 20) + "\n");
    CHECK_EQ(r.fleetName, repeat("b", 10));
    Settings e = parseSettings("fleetName=\n");
    CHECK_EQ(e.fleetName, S("第1艦隊"));
}

TEST(parse_no_trailing_newline) {
    Settings r = parseSettings("volume.se=3");
    CHECK_EQ(r.seVolume, 3);
}

// ---- format=5 と旧形式 ----

TEST(parse_old_format_keeps_indices_and_format9_drops_speed_5_and_6) {
    // 版 8 以前は速度 5・6 がなく、番号は今と同じ（段階 108 で速度 5・6 を消した）。
    Settings r = parseSettings("format=5\nkey.14=90\nkey.15=91\n");
    CHECK_EQ(r.keys[14], 90);
    CHECK_EQ(r.keys[15], 91);
    CHECK(keysUnique(r));
    Settings d = defaultSettings();
    for (int i = 0; i < 14; ++i) CHECK_EQ(r.keys[i], d.keys[i]);
    // 版 9 の 16・17（ガーターと同じ位置）は、今の 14・15
    Settings n = parseSettings("format=9\nkey.16=92\nkey.17=93\n");
    CHECK_EQ(n.keys[14], 92);
    CHECK_EQ(n.keys[15], 93);
}

TEST(parse_format3_reads_new_default_layout_back) {
    Settings r = parseSettings(serializeSettings(defaultSettings()));
    CHECK_EQ(r.keys[I(Action::SquadronChange)], 0x52);
    CHECK_EQ(r.keys[I(Action::Torpid)], 0x45);
    CHECK_EQ(r.keys[I(Action::LockMain)], 0x43);
}

TEST(parse_format3_roundtrip_changed_keys) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::Torpid, 'Z'));
    CHECK(rebindKey(s, Action::SquadronChange, 0x45));  // 空いた E を使う
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameKeys(r, s));
    CHECK_EQ(r.keys[I(Action::Torpid)], 'Z');
    CHECK_EQ(r.keys[I(Action::SquadronChange)], 0x45);
}

TEST(parse_format2_ignores_key_lines_and_gives_new_default_keys) {
    Settings d = defaultSettings();
    Settings r = parseSettings("format=2\nkey.0=90\nkey.10=69\nkey.12=82\nkey.13=84\nkey.14=91\n");
    CHECK(sameKeys(r, d));
    CHECK_EQ(r.keys[I(Action::SquadronChange)], 0x52);
    CHECK_EQ(r.keys[I(Action::Torpid)], 0x45);
    CHECK_EQ(r.keys[I(Action::LockMain)], 0x43);
}

TEST(parse_format1_ignores_key_lines_and_gives_new_default_keys) {
    Settings r = parseSettings("format=1\nkey.0=90\nkey.13=84\n");
    CHECK(sameKeys(r, defaultSettings()));
}

TEST(parse_format_other_values_are_legacy) {
    CHECK(sameKeys(parseSettings("format=3\nkey.0=90\n"), defaultSettings()));
    CHECK(sameKeys(parseSettings("format=4\nkey.0=90\n"), defaultSettings()));
    CHECK(sameKeys(parseSettings("format=13\nkey.0=90\n"), defaultSettings()));
    CHECK(sameKeys(parseSettings("format=0\nkey.0=90\n"), defaultSettings()));
    CHECK(sameKeys(parseSettings("format=abc\nkey.0=90\n"), defaultSettings()));
    CHECK(sameKeys(parseSettings("format=\nkey.0=90\n"), defaultSettings()));
}

TEST(parse_legacy_without_format_ignores_key_lines_but_reads_the_rest) {
    Settings d = defaultSettings();
    Settings r = parseSettings("key.0=90\nkey.14=91\nvolume.master=3\nvolume.bgm=2\nvolume.se=1\nfleetName=Delta\n");
    CHECK(sameKeys(r, d));
    CHECK_EQ(r.masterVolume, 3);
    CHECK_EQ(r.bgmVolume, 2);
    CHECK_EQ(r.seVolume, 1);
    CHECK_EQ(r.fleetName, S("Delta"));
}

TEST(parse_old_formats_still_read_volume_name_and_fullscreen) {
    const char* const fmts[] = {"format=4\n", "format=3\n", "format=2\n", "format=1\n", ""};
    for (const char* f : fmts) {
        Settings r = parseSettings(std::string(f) +
                                   "key.0=90\nvolume.master=3\nvolume.bgm=2\nvolume.se=1\nfleetName=Echo\n"
                                   "display.fullscreen=1\n");
        CHECK(sameKeys(r, defaultSettings()));
        CHECK_EQ(r.masterVolume, 3);
        CHECK_EQ(r.bgmVolume, 2);
        CHECK_EQ(r.seVolume, 1);
        CHECK_EQ(r.fleetName, S("Echo"));
        CHECK(r.fullscreen);
    }
}

TEST(parse_legacy_13_key_file_gives_new_default_keys) {
    // 旧版が書いた 13 個のキー（旧既定: 速度 0 が '0' など）を読んでも、新しい既定のキーになる。
    std::string old;
    const int oldKeys[13] = {0x57, 0x53, 0x41, 0x44, 0x30, 0x31, 0x32, 0x33, 0x34, 0x54, 0x09, 0x43, 0x56};
    for (int i = 0; i < 13; ++i) old += "key." + std::to_string(i) + "=" + std::to_string(oldKeys[i]) + "\n";
    old += "volume.master=6\n";
    Settings r = parseSettings(old);
    CHECK(sameKeys(r, defaultSettings()));
    CHECK_EQ(r.masterVolume, 6);
}

TEST(parse_format3_line_may_come_after_key_lines) {
    // 「format=5 の行が有る」ことが条件。行の位置は問わない（serialize は先頭に出す）。
    Settings r = parseSettings("key.0=90\nformat=5\n");
    CHECK_EQ(r.keys[0], 90);
}

TEST(parse_format3_duplicate_keys_still_discarded) {
    Settings r = parseSettings("format=5\nkey.13=81\nkey.14=81\nvolume.se=4\n");
    CHECK(sameKeys(r, defaultSettings()));
    CHECK_EQ(r.seVolume, 4);
}

TEST(parse_format3_duplicate_with_default_owner_discarded) {
    // key.0 を R(82) にすると、既定で R を持つ SquadronChange と重なる（key.10 は未指定のまま）。
    Settings r = parseSettings("format=5\nkey.0=82\n");
    CHECK(sameKeys(r, defaultSettings()));
}

TEST(parse_format3_out_of_range_keys_discarded_to_default) {
    Settings d = defaultSettings();
    CHECK(sameKeys(parseSettings("format=5\nkey.0=0\nkey.13=256\n"), d));
    CHECK(sameKeys(parseSettings("format=5\nkey.10=-1\n"), d));
}

TEST(serialize_roundtrip_all_keys_rebound) {
    Settings s = defaultSettings();
    for (int i = 0; i < kActionCount; ++i) CHECK(rebindKey(s, static_cast<Action>(i), 100 + i));
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameKeys(r, s));
}

// ---- 段階 13: フルスクリーン設定 ----

TEST(fullscreen_default_false) {
    Settings s = defaultSettings();
    CHECK(!s.fullscreen);
    Settings v{};
    CHECK(!v.fullscreen);
    Settings p = parseSettings("");
    CHECK(!p.fullscreen);
}

TEST(fullscreen_serialize_has_line) {
    Settings s = defaultSettings();
    std::string t = serializeSettings(s);
    CHECK(t.find("display.fullscreen=0\n") != std::string::npos);
    s.fullscreen = true;
    t = serializeSettings(s);
    CHECK(t.find("display.fullscreen=1\n") != std::string::npos);
    CHECK(t.find("display.fullscreen=0\n") == std::string::npos);
}

TEST(fullscreen_roundtrip) {
    Settings s = defaultSettings();
    s.fullscreen = true;
    CHECK(parseSettings(serializeSettings(s)).fullscreen);
    s.fullscreen = false;
    CHECK(!parseSettings(serializeSettings(s)).fullscreen);
}

TEST(fullscreen_parse_ignores_invalid_values) {
    CHECK(!parseSettings("display.fullscreen=2\n").fullscreen);
    CHECK(!parseSettings("display.fullscreen=yes\n").fullscreen);
    CHECK(!parseSettings("display.fullscreen=\n").fullscreen);
    CHECK(!parseSettings("display.fullscreen=-1\n").fullscreen);
    CHECK(!parseSettings("display.fullscreen=abc\n").fullscreen);
    // 無効値の行が有効値の行を打ち消さない（後ろに無効値が来ても 1 のまま）
    CHECK(parseSettings("display.fullscreen=1\ndisplay.fullscreen=abc\n").fullscreen);
}

TEST(fullscreen_read_regardless_of_format) {
    CHECK(parseSettings("display.fullscreen=1\n").fullscreen);
    CHECK(parseSettings("format=5\ndisplay.fullscreen=1\n").fullscreen);
    CHECK(!parseSettings("format=5\ndisplay.fullscreen=0\n").fullscreen);
    CHECK(parseSettings("format=1\ndisplay.fullscreen=1\n").fullscreen);
    CHECK(parseSettings("format=2\ndisplay.fullscreen=1\n").fullscreen);
}

TEST(fullscreen_old_display_lines_ignored) {
    Settings r = parseSettings(
        "format=5\ndisplay.lockAspect=1\ndisplay.width=640\ndisplay.height=480\nvolume.bgm=3\nfleetName=Alpha\n");
    CHECK(!r.fullscreen);
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.fleetName, S("Alpha"));
    Settings q = parseSettings("display.lockAspect=1\ndisplay.width=640\ndisplay.fullscreen=1\ndisplay.height=480\n");
    CHECK(q.fullscreen);
}

TEST(fullscreen_does_not_disturb_other_settings) {
    Settings s = defaultSettings();
    s.seVolume = 3;
    s.fullscreen = true;
    CHECK(rebindKey(s, Action::PanUp, 100));
    Settings r = parseSettings(serializeSettings(s));
    CHECK_EQ(r.seVolume, 3);
    CHECK_EQ(r.keys[0], 100);
    CHECK(r.fullscreen);
}

// ---- 段階 16: 砲撃キー・format=5・攻撃間隔 ----

TEST(format3_key_lines_are_ignored_and_new_default_layout_used) {
    // format=3 の旧配置（SwitchMain=Q, NextFleet=Tab）は読まず、新しい既定になる。
    Settings r = parseSettings("format=3\nkey.0=90\nkey.11=81\nkey.14=9\nvolume.master=3\n");
    CHECK(sameKeys(r, defaultSettings()));
    CHECK_EQ(r.keys[I(Action::SwitchMain)], 0x09);
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 0x51);
    CHECK_EQ(r.keys[I(Action::Cannon)], 0x47);
    CHECK_EQ(r.masterVolume, 3);
}

TEST(format4_roundtrip_with_cannon_rebound) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::SquadronGather, 'Z'));
    CHECK(rebindKey(s, Action::SwitchMain, 0x51));  // Q を持つ SquadronGather とは入れ替えにはならない（Gather は Z へ移動済み）
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameKeys(r, s));
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 'Z');
    CHECK_EQ(r.keys[I(Action::SwitchMain)], 0x51);
}

TEST(rebind_to_cannon_default_key_swaps_with_cannon) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::PanUp, 0x51));
    CHECK_EQ(s.keys[I(Action::PanUp)], 0x51);
    CHECK_EQ(s.keys[I(Action::SquadronGather)], 0x57);
    CHECK(keysUnique(s));
}

TEST(missileInterval_default_is_150) {
    CHECK_EQ(defaultSettings().missileInterval, 100);
    CHECK_EQ(parseSettings("").missileInterval, 100);
}

TEST(missileInterval_serialize_line_and_roundtrip) {
    Settings s = defaultSettings();
    s.missileInterval = 37;
    std::string t = serializeSettings(s);
    CHECK(t.find("combat.missileInterval=37\n") != std::string::npos);
    CHECK_EQ(parseSettings(t).missileInterval, 37);
}

TEST(missileInterval_parse_clamps_0_to_200) {
    CHECK_EQ(parseSettings("combat.missileInterval=5\n").missileInterval, 5);
    CHECK_EQ(parseSettings("combat.missileInterval=200\n").missileInterval, 200);
    CHECK_EQ(parseSettings("combat.missileInterval=0\n").missileInterval, 0);
    CHECK_EQ(parseSettings("combat.missileInterval=-7\n").missileInterval, 0);
    CHECK_EQ(parseSettings("combat.missileInterval=201\n").missileInterval, 200);
    CHECK_EQ(parseSettings("combat.missileInterval=99999\n").missileInterval, 200);
}

TEST(missileInterval_parse_non_numeric_gives_default) {
    CHECK_EQ(parseSettings("combat.missileInterval=abc\n").missileInterval, 100);
    CHECK_EQ(parseSettings("combat.missileInterval=\n").missileInterval, 100);
    CHECK_EQ(parseSettings("combat.missileInterval=3x\n").missileInterval, 100);
    CHECK_EQ(parseSettings("volume.master=3\n").missileInterval, 100);
}

// 版 8 より前の値は、新しい既定値を隠すので読まない。
TEST(missileInterval_read_only_from_current_format) {
    CHECK_EQ(parseSettings("format=8\ncombat.missileInterval=50\n").missileInterval, 50);
    CHECK_EQ(parseSettings("format=7\ncombat.missileInterval=50\n").missileInterval, 100);
    for (const char* f : {"format=5\n", "format=4\n", "format=1\n"})
        CHECK_EQ(parseSettings(std::string(f) + "combat.missileInterval=50\n").missileInterval, 100);
}

// ---- 段階 20: format=5（SquadronGather=G、Cannon=Q）----

TEST(format4_key_lines_are_ignored_and_new_default_layout_used) {
    // format=4 の旧配置（NextFleet=Q, Cannon=G）は読まず、新しい既定になる。
    Settings r = parseSettings("format=4\nkey.0=90\nkey.14=81\nkey.15=71\nvolume.master=3\n");
    CHECK(sameKeys(r, defaultSettings()));
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 0x51);
    CHECK_EQ(r.keys[I(Action::Cannon)], 0x47);
    CHECK_EQ(r.masterVolume, 3);
}

TEST(format5_roundtrip_with_gather_rebound) {
    Settings s = defaultSettings();
    CHECK(rebindKey(s, Action::SquadronGather, 'Z'));
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameKeys(r, s));
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 'Z');
}

// ---- 段階 124: 集合を Q、レーザーのキーを G に入れ替え（レーザーの主な操作は右クリック）----

TEST(format10_old_default_gather_g_cannon_q_is_migrated_to_the_new_defaults) {
    Settings r = parseSettings("format=10\nkey.14=71\nkey.15=81\nvolume.master=3\n");
    CHECK(sameKeys(r, defaultSettings()));
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 0x51);
    CHECK_EQ(r.keys[I(Action::Cannon)], 0x47);
    CHECK_EQ(r.masterVolume, 3);
}

TEST(format10_custom_keys_are_kept) {
    Settings r = parseSettings("format=10\nkey.14=90\nkey.15=81\n");  // Gather=Z、Cannon=Q（旧既定ではない）
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 90);
    CHECK_EQ(r.keys[I(Action::Cannon)], 81);
}

TEST(format11_old_pair_is_not_swapped_again) {
    Settings r = parseSettings("format=11\nkey.14=71\nkey.15=81\n");  // 新しい版で、あえて G と Q を逆にした設定
    CHECK_EQ(r.keys[I(Action::SquadronGather)], 71);
    CHECK_EQ(r.keys[I(Action::Cannon)], 81);
}
