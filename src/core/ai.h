#pragma once
#include <map>
#include <set>
#include <vector>

#include "core/setup.h"
#include "core/sim.h"

namespace tdos {

struct Policy;

// AiRunner が Battle へ出した命令の記録（学習の材料）。
enum class AiCommandKind { Destination, Speed, Pace, Follow, Missile, Cannon, Split };
struct AiCommand {
    int tick;  // 命令を出した tick（Battle::tickCount()）
    int team, player;
    int fleetId;  // 命令を受けた艦隊（Missile は撃つ旗艦、Split は親の旗艦）
    AiCommandKind kind;
    double x = 0, y = 0;  // Destination の行き先。ほかは 0
    int arg = 0;          // Speed: レベル / Follow: 追う艦隊の id / Cannon: 狙う艦隊の id / Split: 出す数 / Missile: 狙った分隊の数
    double value = 0;     // Pace: 速さの倍率。ほかは 0
};

// 観測のベクトル（team・player の視点。チームから見える情報だけ）。長さは常に kObservationSize。
constexpr int kObsSquads = 19;
constexpr int kObsEnemies = 20;
constexpr int kObservationSize = 4 + 3 * kObsSquads + 3 * kObsEnemies;
std::vector<double> observe(const Battle& b, int team, int player);

// CPU の Lv（1〜4。範囲外は丸める）が持つ、旗艦を含む艦隊の合計。
int cpuUnitLimit(int level);
// CPU の初動の長さ（tick）: 旗艦（速度 2）が開始位置からマップ中央の線に着くおおよその時間。
int cpuOpeningTicks(const Battle& b, int team);

// CPU の試し用の設定（team ごと）。既定値のままなら、Lv の既定どおりに動く。
struct CpuOptions {
    int unitLimit = 0;                 // 旗艦を含む艦隊の合計の上限。0 以下なら Lv の既定（cpuUnitLimit）。1〜kMaxFleets（20）に丸める
    double leaderStandoffRatio = 0.0;  // 0 なら無効。>0 のとき、3v3・5v5 の大将（player 1）の旗艦は、ほかの味方の旗艦が
                                       // 生きている間、狙う敵旗艦へレーザー射程 × この値の距離を保つ（近ければ下がる）
    int torpidMinTargets = 0;          // 射程内（ふだんの迎撃の範囲）の敵分隊がこの数に満たないとき、TORPID を撃たない。0 と 1 は 1 隻でもいれば撃つ
    int flagshipSpeed = 0;             // 旗艦の速さのレベル（1〜4）。0 なら既定（2）。試験用
    int torpidTargetCap = 0;           // 1 回の発動で撃つ敵分隊の最大数。0 ならロック上限（lockSquadMax）。1 以上ならその数（kMaxFleets まで）
};

// 人間側の自動ミサイル。旗艦の視界の 6 割より内側に入った敵分隊だけを撃つ（CPU の行動原理⑤と同じ判断）。移動の命令は出さない。
void runAutoFire(Battle& b, int team, int player);

class AiRunner {
public:
    explicit AiRunner(const SetupConfig& config);
    // 毎 tick 呼ぶ。kAiIntervalTicks ごとに全 CPU が判断する。
    // humanControlled: ユーザーが今操作している味方（team 0）の player 番号。その艦隊（旗艦）には何も判断しない
    // （移動・速度・武器・分隊の出し直し）。分隊は、ユーザーの指示（ordered）がない間は CPU が動かす。操作をやめたら旗艦も CPU に戻る。
    void update(Battle& b, const std::set<int>& humanControlled = {});
    // true のとき、味方（team 0）の player 1 も CPU（allyAi の Lv）として判断する。既定は false（ユーザーの艦隊とみなして飛ばす）。
    // humanControlled に 1 が入っていれば、旗艦には何もしない。
    void setAllyLeadCpu(bool on) { allyLeadCpu_ = on; }

    // team（0 か 1。範囲外は無視）の CPU の試し用の設定。
    void setTeamOptions(int team, const CpuOptions& o) {
        if (team == 0 || team == 1) options_[team] = o;
    }

    // 出した命令を log の末尾へ足す。nullptr（既定）なら記録しない。
    void setCommandLog(std::vector<AiCommand>* log) { log_ = log; }

    // team（0 か 1。範囲外は無視）の分隊へ、方策（docs/plans/67-deep-learning-ai.md の P2）で行動を上書きする。
    // 残差の方策（P2b。isResidualPolicy）なら、上書きの代わりに CPU が決めた行き先をずらす。
    // nullptr（既定）なら今までどおり。p は呼び出し側が持ち続ける。
    void setPolicy(int team, const Policy* p) {
        if (team == 0 || team == 1) policy_[team] = p;
    }

    // 遠回りの道の種。既定 0（ゲームは 0 のまま）。対戦の評価で種を変えると、道の当たり外れが変わる。
    void setRouteSeed(unsigned seed) { routeSeed_ = seed; }

private:
    struct Sighting {  // 敵の旗艦を最後に見た位置
        Vec2 pos;
        int tick;
    };
    struct Suspect {  // 味方の分隊が撃破された「怪しい地点」
        Vec2 pos;
        int tick;
    };
    struct LaserHit {  // 見えない敵にレーザーで撃たれた旗艦の位置と、敵への向き（単位ベクトル）
        Vec2 pos;
        Vec2 dir;
        int tick;
    };
    struct SquadTrace {  // 味方の分隊の、前回の判断のときの状態
        Vec2 pos;
        bool gathering;
    };
    struct TeamMemory {
        std::map<int, Sighting> flagships;  // 敵旗艦の id ごと
        std::map<int, SquadTrace> squads;   // 生きていた味方の分隊の id ごと
        std::vector<Suspect> suspects;
        std::map<int, LaserHit> laserHits;  // 撃たれた旗艦の id ごと
        std::map<int, std::vector<int>> watchers;  // 敵旗艦の id ごとの見張りの分隊（3v3・5v5）
        bool foundFlagship = false;         // 敵旗艦を見つけたか撃たれた（立つまでが⑧の初動）
    };
    struct Role {
        bool attack;
        int slot;  // 同じ役割の中の番号
    };
    struct Shift {  // 残差の方策: ずらす前の行き先（base）と、ずらした行き先
        Vec2 base;
        Vec2 shifted;
    };
    struct CpuMemory {
        std::map<int, Role> roles;  // 分隊の id ごと
        std::map<int, int> patrol;  // 分隊の id ごとの、巡回点の番号
        int route = -1;             // 旗艦の巡回の段階（-1 は未定）
        Vec2 waypoint{0.0, 0.0};    // 開戦時の中継点
        int live = -1;              // 遠くへ向かう途中でも行き先を変えてよい分隊（長押しの追従は同時に 1 つ）
        int liveUntil = 0;          // live を別の分隊に替えてよくなる tick
    };

    void observe(const Battle& b, int team);
    void assignWatchers(const Battle& b, int team);
    void act(Battle& b, int team, int player, bool flagshipHuman = false);
    void assignRoles(const Battle& b, CpuMemory& mem, const std::vector<int>& squads, int attackCount) const;
    void applyPolicy(Battle& b, int team, int player, bool known, Vec2 target);
    void shiftDestination(Battle& b, int id, const std::vector<double>& output);
    Vec2 routeGoal(const Battle& b, CpuMemory& mem, const Fleet& flag) const;

    SetupConfig config_;
    int players_;
    bool allyLeadCpu_ = false;
    unsigned routeSeed_ = 0;
    std::vector<AiCommand>* log_ = nullptr;
    CpuOptions options_[2];
    const Policy* policy_[2] = {nullptr, nullptr};
    TeamMemory teams_[2];
    std::map<int, CpuMemory> cpus_;  // 旗艦の id ごと
    std::map<int, Shift> shifts_;    // 分隊の id ごと
};

}  // namespace tdos
