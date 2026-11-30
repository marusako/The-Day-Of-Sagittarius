#pragma once
#include <vector>

#include "core/rules.h"
#include "core/tuning.h"

namespace tdos {

struct Vec2 {
    double x;
    double y;
};

struct Fleet {
    int id;
    int team;    // 0=味方, 1=敵
    int player;  // 1 始まり
    int index;   // 1 始まり（1 が旗艦）
    int ships;
    Vec2 pos;
    Vec2 dest;
    bool hasDest;
    int speedLevel;
    int missiles;
    bool alive;
};

struct Missile {
    int team;
    Vec2 pos;
    int targetFleetId;
    bool alive;
};

struct BattleConfig {
    int playersPerTeam = 1;
    StatusAllocation allocation[2] = {{34, 33, 33}, {34, 33, 33}};
    bool enemyCheat = false;  // 長門モードの「敵のズル」
};

// 1 秒あたりの移動距離。
double fleetSpeed(int speedLevel, int speedStat);
// 1 発で減る隻数（常に 1 以上）。
int missileDamage(int attackStat, int defenseStat);
int initialMissiles(int ships);
// 速度レベル（0..4 に丸める）ごとの索敵半径。遅いほど広い。
double searchRadiusFor(int speedLevel);

// セーブ・ロード用の、戦闘の全状態の写し。
struct BattleSnapshot {
    BattleConfig config;
    std::vector<Fleet> fleets;
    std::vector<Missile> missiles;
    int tickCount = 0;
    int winner = -1;
};

class Battle {
public:
    explicit Battle(const BattleConfig& config);

    void tick();

    const std::vector<Fleet>& fleets() const { return fleets_; }
    const std::vector<Missile>& missiles() const { return missiles_; }
    int tickCount() const { return tickCount_; }
    int elapsedSeconds() const { return tickCount_ / kTicksPerSec; }

    bool setDestination(int fleetId, Vec2 dest);
    bool setSpeed(int fleetId, int level);
    bool isVisible(int viewerTeam, int fleetId) const;
    int nearestVisibleEnemy(int fleetId) const;
    bool fireMissile(int fleetId, int targetFleetId);
    bool splitSquadron(int fleetId, int shipsEach, int count);
    // 生きている艦隊を pos（マップ内にクランプ）へ瞬間移動し、移動中の命令も取り消す。
    bool warpFleet(int fleetId, Vec2 pos);
    // 「敵のズル」の切り替え（視界のみ。残弾は変えない）。
    void setEnemyCheat(bool on) { config_.enemyCheat = on; }

    BattleSnapshot snapshot() const;
    // 検証に通れば out を置き換えて true。通らなければ false で out は変えない。
    static bool fromSnapshot(const BattleSnapshot& s, Battle& out);

    // -1=継続中、0/1=勝った team。同時に負けたら 0。
    int winner() const { return winner_; }

private:
    bool validId(int id) const { return id >= 0 && id < static_cast<int>(fleets_.size()); }
    bool aliveId(int id) const { return validId(id) && fleets_[static_cast<size_t>(id)].alive; }
    void moveFleets();
    void moveMissiles();
    void judge();

    BattleConfig config_;
    std::vector<Fleet> fleets_;
    std::vector<Missile> missiles_;
    int tickCount_ = 0;
    int winner_ = -1;
};

}  // namespace tdos
