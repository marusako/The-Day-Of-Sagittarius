#pragma once

#include <cmath>

namespace tdos {

// 推測の初期値。数値の調整はここだけで行う。
constexpr int kTicksPerSec = 30;
constexpr int kTimeLimitSeconds = 600;  // 対戦の制限時間（10 分。段階 131）。時間切れは ★1-1 の隻数が多いほうの勝ち、同数なら引き分け
constexpr int kDrawWinner = 2;           // Battle::winner() が引き分けのときの値（0 = 味方側の勝ち、1 = 敵側の勝ち）
// マップの寸法は 1 チームの人数（1・3・5）で 3 段階。それ以外は 1v1 と同じ。
constexpr double mapWidthFor(int playersPerTeam) {
    return playersPerTeam == 3 ? 5600.0 : playersPerTeam == 5 ? 8800.0 : 4000.0;  // 28・44・20 マス（1 マス = kGridStep）。4 の倍数
}
constexpr double mapHeightFor(int playersPerTeam) {
    return playersPerTeam == 3 ? 10400.0 : playersPerTeam == 5 ? 12800.0 : 7200.0;  // 52・64・36 マス。4 の倍数
}
constexpr double kEnemyBaseRatio = 0.1;  // 敵の本拠（初期位置）の y の、マップの高さに対する割合
constexpr double kAllyBaseRatio = 0.9;   // 味方の本拠の y の割合
constexpr double enemyBaseYFor(int playersPerTeam) { return mapHeightFor(playersPerTeam) * kEnemyBaseRatio; }
constexpr double allyBaseYFor(int playersPerTeam) { return mapHeightFor(playersPerTeam) * kAllyBaseRatio; }
// レーザーの火力の速度による倍率（撃つ旗艦の速度 0〜kMaxSpeed）。速度 0 が 1.0、1 上がるごとに 0.1 下がる（速度 2 で 0.8、速度 4 で 0.6）。
// 段階 157 で速さを 2 倍にした（今の 2 速 = 旧 4 速）ので、同じ速さなら同じ火力になるよう、1 レベルあたりを 0.05 から 0.1 にした。
inline double laserSpeedFactor(int speedLevel) { return 1.0 - 0.1 * (speedLevel < 0 ? 0 : speedLevel > 4 ? 4 : speedLevel); }
// 対戦開始時の旗艦の速度レベル（段階 157。旧 4 速と同じ速さ）。
constexpr int kStartSpeed = 2;
// 旗艦が沈んだ艦隊の分隊は、kOrphanSinkIntervalTicks ごとに kOrphanSinkPerStep 隻ずつ連鎖して沈む（0.5 秒ごとに 2 隻）。
constexpr int kOrphanSinkIntervalTicks = 15;
constexpr int kOrphanSinkPerStep = 2;
constexpr double kSearchRadius = 300.0;
// 旗艦の 1 レベルの速さにかける係数。速さ = レベル × (10 + 速度配分 × 0.4) × この値。速度配分 34 で 1 レベル約 7.8/秒（段階 143。配分 0 は 3.3、100 は 16.5）。マップ・距離の縮尺（原作のマス）に合わせた値
constexpr double kSpeedScale = 0.66;  // 速度 1 レベル分の速さの係数。段階 157 で 0.33 から 2 倍（旧 4 速 = 今の 2 速）
constexpr double kMissileRange = 900.0;  // ミサイルの射程（半径。直径 9 マス）。分隊だけを撃つ
constexpr double kMissileSpeed = 200.0;
constexpr int kMapViewWidth = 518;  // MAP の描画幅（px）。win の computeLayout(800, 600) の lay.map の幅と同じ
// 拡大（1 ワールド単位あたりの px）。表示の ×1.0 は、段階 106 までの ×1.0（1v1 の横幅の 2 倍の拡大）の 0.875 倍（段階 111。段階 107 で 1.75 倍にし、段階 111 でその半分にした）。
constexpr double kZoomReferenceWidth = 3600.0;  // 拡大の基準の幅（段階 109 までの 1v1 の幅。マップの幅が変わっても ×1 の大きさを変えない）
constexpr double kDefaultZoom = 0.875 * 2.0 * kMapViewWidth / kZoomReferenceWidth;  // 表示 ×1.0（1 マス ≈ 50px。段階 111 で、直前の ×0.5 を新しい ×1 にした）
constexpr double kZoomStep = kDefaultZoom / 2;  // ホイール 1 ノッチ（表示の 0.5 ぶん）。段は ×0.5・×1・×1.5・×2.0・×2.5 の 5 つ（段階 108 で 4 つ、段階 119 で ×2.5 を追加）
constexpr double kZoomMin = kZoomStep;          // 表示 ×0.5
constexpr double kZoomMax = 5 * kZoomStep;      // 表示 ×2.5
constexpr int kLostMarkTicks = 3 * kTicksPerSec;  // 見失った敵の記録が残る時間
constexpr double kLaserRange = 900.0;  // レーザーの射程（半径。直径 9 マス）。旗艦だけを撃つ
constexpr int kDefaultLaserMultiplier = 10;  // レーザー火力の倍率（整数）。毎秒の火力 = 攻撃 × (200 − 攻撃) × これ × 防御の効き(千分率) / 200000
constexpr int kAiIntervalTicks = 10;
constexpr double kGridStep = 200.0;           // グリッドの 1 マス（ワールド座標）。円の大きさはマス数で決める
constexpr double kMissileLostTurnRate = 1.0;  // 視界を外れたミサイルが回れる角速度（rad/秒）。速度 2 は当たり、速度 4 で横へ動く目標は外れる（仮。tests の rev8_ の場面で調整）
constexpr double kMissileMaxTravel = kMissileRange + 10.0;   // 誘導が弱まった（lost）ミサイルの最大飛距離（射程より少し長い）。超えたら消える（仮。実機で調整）
constexpr double kFleetRadius = 20.0;   // 旗艦の本体の大きさ（他人の旗艦・分隊はこれより重ならない）
constexpr double kSquadRadius = 6.0;    // 分隊の大きさ（分隊どうしはこの 2 倍より近づけない）
constexpr int kDefaultSquadSpeed = 4;   // 分隊の移動中の速度レベル（段階 133。艦隊の最速と同じ。集合中はこれより 1 速い。それまでは 5）
constexpr int kSquadGatherSpeed = 6;   // 集合中の分隊の速度レベル（段階 135。艦隊最速の 1.5 倍。squadSpeed + 1 のほうが大きければそちら）
constexpr int kSquadRelaunchSeconds = 20;  // ミサイルで撃破された分隊の枠が、再発艦に使えるようになるまでの時間（段階 135）
constexpr int kMaxSquadSpeed = 10;      // 分隊の速度レベルの上限（旗艦の上限は rules.h の kMaxSpeed）
constexpr double kFleetCircleRadius = 100.0;  // 艦隊円の半径。分隊はこの中に出現し、集合した分隊がここに入ると合体する

// 実行中に変えられる武装・視界・速度の調整値（開発版の設定で調整）。既定値は上の定数と同じ。
struct WeaponTuning {
    int laserMultiplier = kDefaultLaserMultiplier;  // 攻撃の配分値に掛ける整数倍（1〜100）。laserPerSecond を参照
    int laserRange = static_cast<int>(kLaserRange);
    int missileRange = static_cast<int>(kMissileRange);
    int torpidCount = 10;                                   // TORPID を発動できる回数（旗艦ごと。補充なし。段階 134。クールタイムは無い）
    int missileSpeed = static_cast<int>(kMissileSpeed);
    int fleetCircleRadius = static_cast<int>(kFleetCircleRadius);
    int fleetSearchRadius = static_cast<int>(kSearchRadius);  // 艦隊の視界円の半径（速度に関係なく固定）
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
    t.laserMultiplier = 15;
    t.laserRange = 1000;  // 直径 10 マス
    t.missileRange = 250;  // 直径 2.5 マス（段階 129。それまでは直径 3 マス）
    t.missileSpeed = 150;
    t.fleetSearchRadius = 200;  // 直径 2 マス
    t.squadSearchRadius = 150;  // 直径 1.5 マス
    t.lockSquadMax = 2;
    t.fleetCircleRadius = 150;  // 直径 1.5 マス（段階 127。それまでは直径 1 マス）
    return t;
}

}  // namespace tdos
