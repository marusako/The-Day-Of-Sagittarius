#pragma once

namespace tdos {

// 推測の初期値。数値の調整はここだけで行う。
constexpr int kTicksPerSec = 30;
constexpr double kMapWidth = 2000.0;
constexpr double kMapHeight = 4000.0;
constexpr double kSearchRadius = 300.0;
constexpr double kSearchSlowBonusPerLevel = 0.1;
constexpr double kMissileRange = 500.0;
constexpr double kMissileSpeed = 200.0;
constexpr double kMissileHitRadius = 6.0;
constexpr int kMissilesPerFullFleet = 30;
constexpr int kMissileBaseDamage = 1000;  // 1 発の基準ダメージ（隻数）。全弾で旗艦 15000 隻を落とせる火力にする
constexpr double kDefaultZoom = 0.5;
constexpr double kZoomMin = 0.1;
constexpr double kZoomMax = 1.0;
constexpr double kZoomStep = 0.1;
constexpr int kAiIntervalTicks = 10;
constexpr int kAiScoutCount = 3;

}  // namespace tdos
