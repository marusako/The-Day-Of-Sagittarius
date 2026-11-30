#pragma once
#include <string>

namespace tdos {

enum class Action {
    PanUp,
    PanDown,
    PanLeft,
    PanRight,
    Speed0,
    Speed1,
    Speed2,
    Speed3,
    Speed4,
    SquadronLaunch,
    SquadronSettings,
    SwitchMain,
    LockMain,
    Torpid,
    NextFleet
};
constexpr int kActionCount = 15;

// 設定画面に出す日本語名（UTF-8）。
const char* actionLabel(Action a);

struct Settings {
    int keys[kActionCount];  // Windows の仮想キーコード
    int masterVolume;        // 0..10
    int bgmVolume;
    int seVolume;
    std::string fleetName;  // UTF-8
    bool lockAspect;        // ウィンドウを 4:3 に固定
    int windowWidth;        // クライアント領域、320..7680
    int windowHeight;       // 240..4320
};

Settings defaultSettings();

// vk が 1..255 でなければ false（何も変えない）。他の操作が vk を使っていたらキーを入れ替える。
bool rebindKey(Settings& s, Action a, int vk);
// vk に割り当てられた操作。無ければ found に false を書き、PanUp を返す。
Action actionForKey(const Settings& s, int vk, bool* found);

// master, part を 0..10 に丸めて master * part（0..100）。
int effectiveVolumePercent(int master, int part);

// 前後の空白（半角・全角スペース）を削り、16 文字（コードポイント）までにする。空なら既定名。
std::string clampFleetName(const std::string& utf8);

std::string serializeSettings(const Settings& s);
Settings parseSettings(const std::string& text);

}  // namespace tdos
