#pragma once
#include <string>

#include "core/sound.h"
#include "core/tuning.h"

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
    SquadronChange,
    SwitchMain,
    LockMain,
    Torpid,
    SquadronGather  // （レーザーのキー操作は廃止。レーザーは右クリックのみ）
};
constexpr int kActionCount = 15;

// 設定画面に出す日本語名（UTF-8）。
const char* actionLabel(Action a);

// 時代フィルター（開発タブで調整）。画面ごとに 1 組。各項目の強さは 0..100、master（全体）も 0..100。
struct FilterSet {
    bool enabled = true;  // この画面にかける
    int master = 100;     // 全体の強さ（各項目に master/100 を掛ける）
    int blur = 100;       // 横ぼかし
    int shift = 100;       // 色ずれ
    int block = 100;       // ブロック劣化
    int grain = 100;       // ざらつき・色の段差
    int dirt = 100;        // 汚れ（シミ・ほこり）
    int scan = 100;        // 走査線
    int vignette = 100;    // 四隅の暗がり
    int highlight = 0;    // ハイライト（タイトルのみ）
};

// 画面ごとの既定値（全体の強さだけが違う）。
FilterSet defaultTitleFilter();
FilterSet defaultBattleFilter();

// 項目の強さ item に全体 master を掛けた実効の強さ（item * master / 100 を整数で、0..100 に丸める）。
int effectiveFilterStrength(int item, int master);

struct Settings {
    int keys[kActionCount];  // Windows の仮想キーコード
    int masterVolume;        // 0..10
    int bgmVolume;
    int seVolume;
    int seKindVolume[kSoundKinds];  // 効果音の種類ごと 0..10。順はミサイル・レーザー・分隊撃破・艦隊撃破
    std::string fleetName;  // UTF-8
    std::string armyName;   // UTF-8。空欄可（STATUS には艦隊名だけを出す）
    bool fullscreen;        // true ならフルスクリーンで起動
    bool chatFilter = true;  // 不適切な単語を * で隠す
    FilterSet titleFilter;   // タイトル画面
    FilterSet battleFilter;  // 戦闘画面
    WeaponTuning tune;  // 武装・視界・速度の調整値（開発タブ）
    SoundTune sound[kSoundKinds];  // 効果音の調整値（開発タブ）。順はミサイル・レーザー・分隊撃破・艦隊撃破
};

Settings defaultSettings();

// vk が 1..255 でなければ false（何も変えない）。他の操作が vk を使っていたらキーを入れ替える。
bool rebindKey(Settings& s, Action a, int vk);
// vk に割り当てられた操作。無ければ found に false を書き、PanUp を返す。
Action actionForKey(const Settings& s, int vk, bool* found);

// master, part を 0..10 に丸めて master * part（0..100）。
int effectiveVolumePercent(int master, int part);

// master, se, kind を 0..10 に丸めて master * se * kind / 10（整数の切り捨て。0..100）。
int effectiveSeKindPercent(int master, int se, int kind);

// 改行を除き、前後の空白（半角・全角スペース）を削り、10 文字（コードポイント）までにする。空なら空のまま。
std::string clampArmyName(const std::string& utf8);
// clampArmyName と同じ丸め方で、空なら既定名。
std::string clampFleetName(const std::string& utf8);

std::string serializeSettings(const Settings& s);
Settings parseSettings(const std::string& text);

// 調整値を既定値として書き出すための行（tune.<名前>=値）。値は範囲内に丸める。
// 効果音の調整値を既定値にするための行（snd.<音>.<名前>=値）。
std::string formatSoundLines(const SoundTune (&sound)[kSoundKinds]);

std::string formatTuneLines(const WeaponTuning& tune);

}  // namespace tdos
