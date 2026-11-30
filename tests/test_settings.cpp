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
    CHECK_EQ(kActionCount, 15);
    CHECK_EQ(I(Action::PanUp), 0);
    CHECK_EQ(I(Action::PanDown), 1);
    CHECK_EQ(I(Action::PanLeft), 2);
    CHECK_EQ(I(Action::PanRight), 3);
    CHECK_EQ(I(Action::Speed0), 4);
    CHECK_EQ(I(Action::Speed4), 8);
    CHECK_EQ(I(Action::Speed1), 5);
    CHECK_EQ(I(Action::Speed2), 6);
    CHECK_EQ(I(Action::Speed3), 7);
    CHECK_EQ(I(Action::Speed4), 8);
    CHECK_EQ(I(Action::SquadronLaunch), 9);
    CHECK_EQ(I(Action::SquadronSettings), 10);
    CHECK_EQ(I(Action::SwitchMain), 11);
    CHECK_EQ(I(Action::LockMain), 12);
    CHECK_EQ(I(Action::Torpid), 13);
    CHECK_EQ(I(Action::NextFleet), 14);
}

TEST(settings_action_labels) {
    const char* expect[kActionCount] = {"視点 上", "視点 下", "視点 左", "視点 右", "速度 0",
                                        "速度 1", "速度 2", "速度 3", "速度 4", "分隊発進",
                                        "分隊設定", "主艦隊/分艦隊 切替", "視点を主艦隊に固定",
                                        "TORPID 誘導", "次の艦隊"};
    for (int i = 0; i < kActionCount; ++i) {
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
    CHECK_EQ(s.keys[I(Action::SquadronSettings)], 0x45);
    CHECK_EQ(s.keys[I(Action::SwitchMain)], 0x51);
    CHECK_EQ(s.keys[I(Action::LockMain)], 0x52);
    CHECK_EQ(s.keys[I(Action::Torpid)], 0x54);
    CHECK_EQ(s.keys[I(Action::NextFleet)], 0x09);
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
    CHECK(rebindKey(s, Action::Torpid, 0x54));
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
    CHECK_EQ(I(actionForKey(s, 0x09, &found)), I(Action::NextFleet));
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

TEST(clampFleetName_16_codepoints_exact_and_17) {
    std::string ascii16 = repeat("a", 16);
    CHECK_EQ(clampFleetName(ascii16), ascii16);
    CHECK_EQ(clampFleetName(ascii16 + "b"), ascii16);
    std::string jp16 = repeat("あ", 16);
    CHECK_EQ(clampFleetName(jp16), jp16);
    CHECK_EQ(clampFleetName(jp16 + "あ"), jp16);
    CHECK_EQ(clampFleetName(jp16 + "あいう"), jp16);
}

TEST(clampFleetName_four_byte_chars) {
    std::string e16 = repeat(kEmoji, 16);
    CHECK_EQ(clampFleetName(e16), e16);
    CHECK_EQ(clampFleetName(e16 + kEmoji), e16);
    // 混在: 3 バイト文字 + 4 バイト文字で 17 文字 → 先頭 16 文字
    std::string mix = repeat(std::string("あ") + kEmoji, 8);  // 16 文字
    CHECK_EQ(clampFleetName(mix), mix);
    CHECK_EQ(clampFleetName(mix + kEmoji), mix);
    // 15 文字 + 4 バイト文字 1 つ = 16 文字はそのまま
    std::string edge = repeat("a", 15) + kEmoji;
    CHECK_EQ(clampFleetName(edge), edge);
    CHECK_EQ(clampFleetName(edge + "z"), edge);
}

TEST(clampFleetName_trim_then_cut) {
    // 先頭の空白は文字数に数えない（削ってから切る）
    std::string body = repeat("a", 16);
    CHECK_EQ(clampFleetName("  " + body + "xyz"), body);
}

// ---- serialize / parse ----

TEST(serialize_contains_expected_lines) {
    std::string t = serializeSettings(defaultSettings());
    CHECK(t.find("format=2\n") != std::string::npos);
    CHECK(t.rfind("format=2\n", 0) == 0);                // 先頭行
    CHECK(t.find("key.0=87\n") != std::string::npos);    // PanUp 'W'
    CHECK(t.find("key.9=70\n") != std::string::npos);    // SquadronLaunch 'F'
    CHECK(t.find("key.14=9\n") != std::string::npos);    // NextFleet Tab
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
    CHECK_EQ(r.fleetName, repeat("a", 16));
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
    Settings r = parseSettings("format=2\nvolume.bgm=2\nkey.0=90\n");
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
    Settings r = parseSettings("format=2\nkey.0=abc\nvolume.master=loud\nvolume.se=\nkey.1=9x\n");
    CHECK(sameKeys(r, d));
    CHECK_EQ(r.masterVolume, 10);
    CHECK_EQ(r.seVolume, 8);
}

TEST(parse_out_of_range_keys_keep_defaults) {
    Settings d = defaultSettings();
    Settings r = parseSettings("format=2\nkey.0=0\nkey.1=256\nkey.2=-5\nkey.3=99999\nkey.15=65\nkey.-1=65\n");
    CHECK(sameKeys(r, d));
}

TEST(parse_key_boundaries_accepted) {
    Settings r = parseSettings("format=2\nkey.0=1\nkey.1=255\n");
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
    Settings r = parseSettings("format=2\nkey.0=81\nkey.1=81\nkey.2=90\nvolume.bgm=3\nfleetName=Alpha\n");
    CHECK(sameKeys(r, d));
    // キー以外は生きる
    CHECK_EQ(r.bgmVolume, 3);
    CHECK_EQ(r.fleetName, S("Alpha"));
    CHECK(keysUnique(r));
}

TEST(parse_crlf_lines) {
    Settings r = parseSettings("format=2\r\nkey.0=90\r\nvolume.master=4\r\nfleetName=Bravo\r\n");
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
    CHECK_EQ(r.fleetName, repeat("b", 16));
    Settings e = parseSettings("fleetName=\n");
    CHECK_EQ(e.fleetName, S("第1艦隊"));
}

TEST(parse_no_trailing_newline) {
    Settings r = parseSettings("volume.se=3");
    CHECK_EQ(r.seVolume, 3);
}

// ---- format=2 と旧形式 ----

TEST(parse_format2_accepts_index_14_and_ignores_15) {
    Settings r = parseSettings("format=2\nkey.14=90\nkey.15=91\n");
    CHECK_EQ(r.keys[14], 90);
    CHECK(keysUnique(r));
    Settings d = defaultSettings();
    for (int i = 0; i < 14; ++i) CHECK_EQ(r.keys[i], d.keys[i]);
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

TEST(parse_format2_line_may_come_after_key_lines) {
    // 「format=2 の行が有る」ことが条件。行の位置は問わない（serialize は先頭に出す）。
    Settings r = parseSettings("key.0=90\nformat=2\n");
    CHECK_EQ(r.keys[0], 90);
}

TEST(parse_format2_duplicate_keys_still_discarded) {
    Settings r = parseSettings("format=2\nkey.13=81\nkey.14=81\nvolume.se=4\n");
    CHECK(sameKeys(r, defaultSettings()));
    CHECK_EQ(r.seVolume, 4);
}

TEST(serialize_roundtrip_all_15_keys_rebound) {
    Settings s = defaultSettings();
    for (int i = 0; i < kActionCount; ++i) CHECK(rebindKey(s, static_cast<Action>(i), 100 + i));
    Settings r = parseSettings(serializeSettings(s));
    CHECK(sameKeys(r, s));
}

// ---- 段階 9: ディスプレイ設定 ----

TEST(display_defaults) {
    Settings s = defaultSettings();
    CHECK(!s.lockAspect);
    CHECK_EQ(s.windowWidth, 1024);
    CHECK_EQ(s.windowHeight, 768);
    Settings p = parseSettings("");
    CHECK(!p.lockAspect);
    CHECK_EQ(p.windowWidth, 1024);
    CHECK_EQ(p.windowHeight, 768);
}

TEST(display_serialize_has_lines) {
    Settings s = defaultSettings();
    std::string t = serializeSettings(s);
    CHECK(t.find("display.lockAspect=0\n") != std::string::npos);
    CHECK(t.find("display.width=1024\n") != std::string::npos);
    CHECK(t.find("display.height=768\n") != std::string::npos);
    s.lockAspect = true;
    s.windowWidth = 1280;
    s.windowHeight = 960;
    t = serializeSettings(s);
    CHECK(t.find("display.lockAspect=1\n") != std::string::npos);
    CHECK(t.find("display.width=1280\n") != std::string::npos);
    CHECK(t.find("display.height=960\n") != std::string::npos);
}

TEST(display_roundtrip) {
    Settings s = defaultSettings();
    s.lockAspect = true;
    s.windowWidth = 800;
    s.windowHeight = 600;
    Settings r = parseSettings(serializeSettings(s));
    CHECK(r.lockAspect);
    CHECK_EQ(r.windowWidth, 800);
    CHECK_EQ(r.windowHeight, 600);
}

TEST(display_parse_ignores_invalid_values) {
    Settings r = parseSettings("display.lockAspect=2\ndisplay.width=abc\ndisplay.height=\n");
    CHECK(!r.lockAspect);
    CHECK_EQ(r.windowWidth, 1024);
    CHECK_EQ(r.windowHeight, 768);
    Settings q = parseSettings("display.lockAspect=yes\ndisplay.width=12x\ndisplay.height=-\n");
    CHECK(!q.lockAspect);
    CHECK_EQ(q.windowWidth, 1024);
    CHECK_EQ(q.windowHeight, 768);
    Settings n = parseSettings("display.lockAspect=-1\n");
    CHECK(!n.lockAspect);
}

TEST(display_parse_invalid_keeps_other_valid_lines) {
    Settings r = parseSettings("display.lockAspect=1\ndisplay.width=zzz\ndisplay.height=900\n");
    CHECK(r.lockAspect);
    CHECK_EQ(r.windowWidth, 1024);
    CHECK_EQ(r.windowHeight, 900);
}

TEST(display_parse_clamps_range) {
    Settings lo = parseSettings("display.width=100\ndisplay.height=10\n");
    CHECK_EQ(lo.windowWidth, 320);
    CHECK_EQ(lo.windowHeight, 240);
    Settings hi = parseSettings("display.width=99999\ndisplay.height=50000\n");
    CHECK_EQ(hi.windowWidth, 7680);
    CHECK_EQ(hi.windowHeight, 4320);
    Settings edge = parseSettings("display.width=320\ndisplay.height=4320\n");
    CHECK_EQ(edge.windowWidth, 320);
    CHECK_EQ(edge.windowHeight, 4320);
    Settings edge2 = parseSettings("display.width=7680\ndisplay.height=240\n");
    CHECK_EQ(edge2.windowWidth, 7680);
    CHECK_EQ(edge2.windowHeight, 240);
    Settings neg = parseSettings("display.width=-500\ndisplay.height=0\n");
    CHECK_EQ(neg.windowWidth, 320);
    CHECK_EQ(neg.windowHeight, 240);
}

TEST(display_read_regardless_of_format) {
    // format=2 なし（旧形式）でも、format=2 ありでも、display.* は読む
    Settings a = parseSettings("display.lockAspect=1\ndisplay.width=640\ndisplay.height=480\n");
    CHECK(a.lockAspect);
    CHECK_EQ(a.windowWidth, 640);
    CHECK_EQ(a.windowHeight, 480);
    Settings b = parseSettings("format=2\ndisplay.lockAspect=1\ndisplay.width=640\ndisplay.height=480\n");
    CHECK(b.lockAspect);
    CHECK_EQ(b.windowWidth, 640);
    CHECK_EQ(b.windowHeight, 480);
    Settings c = parseSettings("format=1\nkey.0=90\ndisplay.width=1280\n");
    CHECK_EQ(c.windowWidth, 1280);
}

TEST(display_does_not_disturb_other_settings) {
    Settings s = defaultSettings();
    s.seVolume = 3;
    s.lockAspect = true;
    s.windowWidth = 1280;
    s.windowHeight = 960;
    CHECK(rebindKey(s, Action::PanUp, 100));
    Settings r = parseSettings(serializeSettings(s));
    CHECK_EQ(r.seVolume, 3);
    CHECK_EQ(r.keys[0], 100);
    CHECK_EQ(r.windowWidth, 1280);
}
