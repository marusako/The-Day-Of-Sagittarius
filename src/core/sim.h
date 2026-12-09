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
    bool alive;
    int torpidLeft;       // TORPID の残り発動回数（旗艦だけ。分隊は 0）
    int relaunchAt;       // ミサイルで撃破された分隊の枠が戻る tick（0 = 撃破されていない・ペナルティなし）
    double heading;       // 向き（ラジアン）。(cos, sin) が画面座標の向き（y は下向き正）
    bool gathering;       // 分隊が主艦隊へ集合中
    bool ordered;         // 人間が味方 CPU へ出した移動・集合の指示の最中（CPU は移動を止める）
    int beamTarget = -1;  // レーザーを当て続けている敵艦隊の id（-1 なら撃っていない）
    int beamCarry = 0;    // レーザーの毎 tick 火力の端数の繰り越し（0 以上 kTicksPerSec 未満）
    double pace = 1.0;     // 移動の速さの割合（CPU の分隊が使う。セーブしない）
    int followTarget = -1;  // 追いかけている敵艦隊の id（-1 なら追従なし）。見えている間、dest が目標の位置についていく
    Vec2 followLastSeen{0.0, 0.0};  // 追従の目標を最後に見た位置（見失ったらここへ行って止まる）
    // 集合を出す前の指示・行動（集合のキャンセルで戻す。セーブしない。読み込んだあとのキャンセルはその場で止まる）
    bool preGatherSaved = false;
    bool preGatherHasDest = false;
    Vec2 preGatherDest{0.0, 0.0};
    int preGatherFollow = -1;
    bool preGatherOrdered = false;
};

struct Missile {
    int team;
    Vec2 pos;
    int targetFleetId;
    bool alive;
    double heading = 0.0;    // 進行方向（ラジアン）。lost の間の旋回に使う
    bool lost = false;       // 目標が撃った側の視界の外に一度でも出たら true（以後、旋回に上限がつく）
    double travelled = 0.0;  // 飛んだ距離。射程+10 を超えたら消える
    int shooterId = -1;      // 撃った艦
};

enum class BattleEventType { MissileFired, CannonFired, Hit, Destroyed, BeamLost, MissileIntercepted };  // BeamLost はレーザーが視界外で切れた。MissileIntercepted はミサイルが敵旗艦の艦隊円に入って消えた

// 戦闘中に起きた出来事（効果音などの通知用。snapshot には含めない）。
struct BattleEvent {
    BattleEventType type;
    int team;     // 発射と BeamLost は撃った側、Hit/Destroyed は被弾側の team
    int fleetId;  // 同上の艦隊
    bool squad = false;             // 撃破されたのが分隊の Destroyed
    Vec2 pos{0.0, 0.0};             // MissileIntercepted でミサイルが消えた位置（team=撃った側、fleetId=迎撃した敵旗艦）
};

// team 0 から見えなくなった敵の記録（画面の「？」用。snapshot には含めない）。
struct LostMark {
    int fleetId;
    Vec2 pos;  // 最後に見えていた位置
    int tick;  // 見えなくなった tick
};

struct BattleConfig {
    int playersPerTeam = 1;
    StatusAllocation allocation[2] = {{34, 33, 33}, {34, 33, 33}};
    WeaponTuning tune;  // 武装・視界・速度の調整値（既定値なら従来と同じ挙動）
    // マップの大きさ。0 なら編成の人数から決める（mapWidthFor・mapHeightFor）。テストが決まった広さの盤面を使うための指定で、
    // ゲームでは使わない。セーブには入る。
    double mapWidth = 0.0;
    double mapHeight = 0.0;
    // 旗艦の開始時の速度。-1 なら kStartSpeed（2）。テストが速度による火力の違いを避けるための指定で、ゲームでは使わない（セーブには入らない）。
    int startSpeed = -1;
};

// 1 秒あたりの移動距離。
double fleetSpeed(int speedLevel, int speedStat);
// 防御の効き（千分率）。防御 d を 0..200 に丸め、50 ごとに半減する区間を直線でつなぐ（d=0 で 1000、50 で 500、100 で 250、150 で 125、200 で 62）。
int defenseFactorPermille(int defense);
// レーザーの毎秒の火力（HP/秒）= attack × max(0, 200 − attack) × multiplier × defenseFactorPermille(defense) / 200000（整数、切り捨て）。attack は撃つ側の攻撃配分（大きいほど頭打ち）、defense は相手の防御配分。
int laserPerSecond(int attack, int defense, int multiplier);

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

    // 前回の takeEvents 以降のイベントを発生順に返し、中身を空にする。
    std::vector<BattleEvent> takeEvents();

    const WeaponTuning& tune() const { return config_.tune; }
    int speedStat(int team) const { return config_.allocation[team].speed; }
    // 実行中の戦闘の調整値を差し替える（クランプはしない。呼び出し側が範囲内の値を渡す）。
    void setTune(const WeaponTuning& t);
    const std::vector<Fleet>& fleets() const { return fleets_; }
    const std::vector<Missile>& missiles() const { return missiles_; }
    // 見えなくなった敵の記録（1 敵 1 件、kLostMarkTicks の間だけ残る。再び見えるか撃破されたら消える）。
    const std::vector<LostMark>& lostMarks() const { return lostMarks_; }
    int tickCount() const { return tickCount_; }
    int elapsedSeconds() const { return tickCount_ / kTicksPerSec; }
    int remainingSeconds() const { return std::max(0, kTimeLimitSeconds - elapsedSeconds()); }  // 制限時間までの残り（秒）

    bool setDestination(int fleetId, Vec2 dest);
    // 移動の速さの割合（0〜1。CPU の分隊が持ち場に合わせて進むため）。移動や集合の指示で 1 に戻る。
    void setPace(int fleetId, double pace);
    bool setSpeed(int fleetId, int level);
    // 生きている艦隊の「指示中」フラグを変える。無効な id は無視。
    void setOrdered(int fleetId, bool on);
    bool isVisible(int viewerTeam, int fleetId) const;
    // 視界円の半径。旗艦は fleetSearchRadius、分隊は squadSearchRadius（どちらも速度に関係なく固定）。無効 id は 0。
    double searchRadiusOf(int fleetId) const;
    // p が team の生きているいずれかの艦隊の視界円（searchRadiusOf）に入るか。チートによる視界は含まない。
    bool isPointVisible(int team, Vec2 p) const;
    // チート scan 用の実行時の旗。true の間、人間側（team 0）の視界に敵（team 1）の視界も加わる。設定・セーブには入れない。
    void setScanCheat(bool on) { scanCheat_ = on; }
    bool scanCheat() const { return scanCheat_; }
    int nearestVisibleEnemy(int fleetId) const;
    // 分隊が、自分と同じ team・player の生きている旗艦の視界半径（searchRadiusOf）以下（境界含む）にいるか。無効 id・旗艦・死亡は false。
    bool inOwnFleetCircle(int fleetId) const;
    bool fireMissile(int fleetId, int targetFleetId);
    // targets のうち撃てる敵分隊へ、順に 1 発ずつ（重複は 1 回）同時に撃つ。クールダウンは全体で 1 回。戻り値は発射数。
    int fireMissileVolley(int fleetId, const std::vector<int>& targets);
    // 見えている射程内（tune().laserRange）の敵へレーザーを向け、線をつなぐだけ（ダメージは次の tick から）。以後は条件が続く限り毎 tick、毎秒火力（laserPerSecond。tune().laserMultiplier）の 1 tick 分が当たる。ミサイルの弾数は使わない。
    bool fireCannon(int fleetId, int targetFleetId);
    // レーザーを止める（beamTarget=-1。beamCarry は変えない）。不正な id は無視。
    void stopCannon(int fleetId);
    // 生きた自分側の分隊 fleetId を、生きている主艦隊へ集合させる（艦隊円に入ると消える）。条件を満たさなければ false。
    bool orderGather(int fleetId);
    // 集合中の分隊を、集合前の指示・行動に戻す（集合前の記録がなければその場で止まる）。集合中でなければ false。
    bool cancelGather(int fleetId);
    // 見えている敵艦隊 targetId を追いかける（移動地点が敵の位置についていく）。自分の team・死亡・見えていない相手は false。
    // 目標が撃破される・見えなくなると追従をやめて、最後に見えた位置まで行って止まる。移動・集合・ワープの指示で解除される。
    bool orderFollow(int fleetId, int targetId);
    // 親の隻数は減らさず、1 隻（HP1）・攻撃なしの分隊を count 個、親の艦隊円の中に出す。
    bool splitSquadron(int fleetId, int count);
    // (team, player) の、撃破されてまだ再発艦に使えない枠の数（段階 135。生きている艦隊と合わせて kMaxFleets までに数える）。
    int pendingSlots(int team, int player) const;
    // 生きている艦隊を pos（マップ内にクランプ）へ瞬間移動し、移動中の命令も取り消す。
    bool warpFleet(int fleetId, Vec2 pos);
    // 「敵のズル」の切り替え。

    BattleSnapshot snapshot() const;
    // 検証に通れば out を置き換えて true。通らなければ false で out は変えない。
    static bool fromSnapshot(const BattleSnapshot& s, Battle& out);

    // -1=継続中、0/1=勝った team。同時に負けたら 0。
    int winner() const { return winner_; }

    // マップ寸法と両軍の本拠 y（config の playersPerTeam から決まる）。
    double mapW() const { return config_.mapWidth > 0.0 ? config_.mapWidth : mapWidthFor(config_.playersPerTeam); }
    double mapH() const { return config_.mapHeight > 0.0 ? config_.mapHeight : mapHeightFor(config_.playersPerTeam); }
    double enemyBaseY() const { return mapH() * kEnemyBaseRatio; }
    double allyBaseY() const { return mapH() * kAllyBaseRatio; }

private:
    bool validId(int id) const { return id >= 0 && id < static_cast<int>(fleets_.size()); }
    bool aliveId(int id) const { return validId(id) && fleets_[static_cast<size_t>(id)].alive; }
    void moveFleets();
    void mergeGatherers();
    bool isForeignFlagship(const Fleet& owner, const Fleet& f) const;
    bool isFreeSpot(const Fleet& f, Vec2 p) const;
    Vec2 squadGoal(const Fleet& f) const;
    bool isContested(const Fleet& f, Vec2 goal) const;
    Vec2 steerSquad(const Fleet& f, Vec2 goal) const;
    void updateLostMarks();
    void separateFleets(const std::vector<Vec2>& prevPos);
    bool separateSquads();
    void moveMissiles();
    bool canFireMissile(int fleetId) const;
    bool isMissileTarget(const Fleet& me, int targetFleetId) const;
    void launchMissile(Fleet& me, int targetFleetId);
    void processBeams();
    void hitByLaser(Fleet& shooter, Fleet& target);
    void judge();
    void recordHit(const Fleet& f);
    void sinkOrphanSquads();  // 旗艦が沈んだ艦隊の分隊も沈める
    Vec2 clampToMap(Vec2 p) const;

    BattleConfig config_;
    std::vector<Fleet> fleets_;
    std::vector<Missile> missiles_;
    int tickCount_ = 0;
    int winner_ = -1;
    bool scanCheat_ = false;
    std::vector<BattleEvent> events_;
    std::vector<LostMark> lostMarks_;
    std::vector<Vec2> lastSeen_;  // 添字は艦隊 id。seen_ が true の敵の、直前の tick の位置
    std::vector<bool> seen_;      // 添字は艦隊 id。直前の tick で team 0 から見えていた敵
};

}  // namespace tdos
