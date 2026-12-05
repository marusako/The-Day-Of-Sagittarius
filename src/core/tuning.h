#pragma once

#include <cmath>

namespace tdos {

// 推測の初期値。数値の調整はここだけで行う。
constexpr int kTicksPerSec = 30;
// マップの寸法は 1 チームの人数（1・3・5）で 3 段階。それ以外は 1v1 と同じ。
constexpr double mapWidthFor(int playersPerTeam) {
    return playersPerTeam == 3 ? 8000.0 : playersPerTeam == 5 ? 12000.0 : 5000.0;
}
constexpr double mapHeightFor(int playersPerTeam) {
    return playersPerTeam == 3 ? 14000.0 : playersPerTeam == 5 ? 18000.0 : 10000.0;
}
constexpr double enemyBaseYFor(int playersPerTeam) { return mapHeightFor(playersPerTeam) * 0.1; }  // 敵の本拠（初期位置）の y
constexpr double allyBaseYFor(int playersPerTeam) { return mapHeightFor(playersPerTeam) * 0.9; }   // 味方の本拠（初期位置）の y
constexpr double kSearchRadius = 300.0;
constexpr double kSearchSlowBonusPerLevel = 1.0 / 12.0;
constexpr double kMissileRange = 900.0;  // ミサイルの射程（半径。直径 9 マス）。分隊だけを撃つ
constexpr double kMissileSpeed = 200.0;
constexpr int kMissilesPerFullFleet = 20;
constexpr int kMapViewWidth = 518;  // MAP の描画幅（px）。win の computeLayout(800, 600) の lay.map の幅と同じ
constexpr double kZoomMin = kMapViewWidth / mapWidthFor(1);  // 表示 ×0.5（1v1 の横が全部入る）
constexpr double kZoomStep = kZoomMin / 2;                   // ホイール 1 ノッチ（表示の 0.25 ぶん）
constexpr double kZoomMax = 4 * kZoomMin;                    // 表示 ×2.0
constexpr double kDefaultZoom = 2 * kZoomMin;                // 表示 ×1.0
constexpr int kLostMarkTicks = 3 * kTicksPerSec;  // 見失った敵の記録が残る時間
constexpr double kLaserRange = 900.0;  // レーザーの射程（半径。直径 9 マス）。旗艦だけを撃つ
constexpr int kDefaultLaserMultiplier = 10;  // レーザー火力の倍率（整数）。毎秒の火力 = 攻撃の配分値 × これ × (200 − 防御) / 200
constexpr int kDefaultMissileIntervalTicks = 60;
constexpr int kAiIntervalTicks = 10;
constexpr int kMissileMinShips = 1000;  // これ未満の隻数の艦隊はミサイルを持たない
constexpr double kGridStep = 200.0;           // グリッドの 1 マス（ワールド座標）。円の大きさはマス数で決める
constexpr double kMissileLostTurnRate = 1.0;  // 視界を外れたミサイルが回れる角速度（rad/秒）。速度 2 は当たり、速度 4 で横へ動く目標は外れる（仮。tests の rev8_ の場面で調整）
constexpr double kMissileMaxTravel = kMissileRange + 10.0;   // 誘導が弱まった（lost）ミサイルの最大飛距離（射程より少し長い）。超えたら消える（仮。実機で調整）
constexpr double kFleetRadius = 20.0;   // 艦隊の大きさ（重ならない距離の半分）
constexpr double kSquadRadius = 6.0;    // 分隊の大きさ（分隊どうしはこの 2 倍より近づけない）
constexpr int kMissileFlagshipDamage = 1000;  // ステルス中の旗艦にミサイルが当たったときに失う隻数
constexpr int kDefaultSquadSpeed = 5;   // 分隊の移動中の速度レベル
constexpr int kMaxSquadSpeed = 10;      // 分隊の速度レベルの上限（旗艦の上限は rules.h の kMaxSpeed）
constexpr double kFleetCircleRadius = 100.0;  // 艦隊円の半径。分隊はこの中に出現し、集合した分隊がここに入ると合体する

// 実行中に変えられる武装・視界・速度の調整値（開発版の設定で調整）。既定値は上の定数と同じ。
struct WeaponTuning {
    int laserMultiplier = kDefaultLaserMultiplier;  // 攻撃の配分値に掛ける整数倍（1〜100）。laserPerSecond を参照
    int laserRange = static_cast<int>(kLaserRange);
    int missileRange = static_cast<int>(kMissileRange);
    int missileSpeed = static_cast<int>(kMissileSpeed);
    int missilesPerFullFleet = kMissilesPerFullFleet;
    int fleetCircleRadius = static_cast<int>(kFleetCircleRadius);
    int fleetSearchMin = static_cast<int>(kSearchRadius);  // 艦隊の視界円の半径（速度 4）
    int fleetSearchMax = 400;                              // 艦隊の視界円の半径（速度 0）
    int squadSearchRadius = static_cast<int>(kSearchRadius);  // 分隊の視界円の半径（速度に関係なく固定）
    int lockSquadMax = 1;                                  // ロックできる敵分隊の数（win 側で使う）
    int squadSpeed = kDefaultSquadSpeed;                    // 分隊の移動中・集合中の速度レベル（1〜kMaxSquadSpeed）
};

// 円の大きさは設定画面では「直径のマス数」で扱う（1 マス = kGridStep、半径 = マス数 × 100）。0.5 マス刻み = 半径 50 刻み。
inline int radiusFromCells(double cells) { return static_cast<int>(std::floor(cells * 100.0 / 50.0 + 0.5)) * 50; }
inline double cellsFromRadius(int radius) { return radius / 100.0; }

inline WeaponTuning defaultWeaponTuning() { return WeaponTuning{}; }

// ゲーム（設定の初期値・開発機能の無い版）が使う既定値。開発版で調整した値。WeaponTuning{} はエンジンとテストの基準値。
inline WeaponTuning gameDefaultTuning() {
    WeaponTuning t;
    t.laserRange = 1200;
    t.missileRange = 400;
    t.missileSpeed = 150;
    t.squadSearchRadius = 200;
    t.lockSquadMax = 2;
    return t;
}

}  // namespace tdos
