# 段階 24: 武装の ON/OFF と円

## core（テストあり）
1. レーザー（砲撃）の射程 `kShellRange` を 350 → 600 にする（弾の速さ 400・火力 200・CT `kCannonIntervalTicks`=15 tick=0.5 秒は今のまま）。ミサイルは射程 500・速さ 200・基準火力 1000・CT は設定（既定 2.0 秒）のまま。つまり 火力 レーザー＜ミサイル / 射程 レーザー＞ミサイル / CT レーザー＜ミサイル / 速さ レーザー＞ミサイル が成り立つ（`tuning.h` に定数の関係を保つことを書く）。
2. `view.h` に追加（人間側の「攻撃 ON」の艦隊に毎 tick 撃たせる関数）:
   `void autoFireFor(Battle& b, const std::vector<int>& laserFleetIds, const std::vector<int>& missileFleetIds, int targetId);`
   - laserFleetIds の各艦隊について `orderCannon(b, id, targetId)`、missileFleetIds の各艦隊について `orderTorpidAt(b, id, targetId)` を行う（targetId が撃てなければ最寄りの見える敵。-1 でもよい）。
   - 死んでいる・存在しない id は無視する。クールタイム・弾切れ・射程外・見えない敵は、各 order 関数の今まで通りの扱いで撃たれない（戻り値なし）。
   - CPU の AI（`runAi`・`runAutoFire`）は変えない。常時攻撃のまま。

## win
1. `App` に、艦隊 id ごとの `laserOn` / `missileOn`（既定 OFF）を持つ。戦闘開始・ロードで全部 OFF。
2. Q = レーザー切替、E = ミサイル切替（操作中のグループ `targetsOf` の各艦隊を切り替える。全員 ON なら OFF に、そうでなければ ON に）。COMMAND の LASER / TORPID ボタンも同じ切替で、ON のときは点灯（明るい色）で表示する。キー名: 設定の `Action::Cannon` は「レーザー切替」、`Action::Torpid` は「ミサイル切替」に表示名を変える（`settings.cpp` の `actionLabel`。tests/test_settings.cpp の期待も更新）。
3. 毎 tick（ポーズ・終了後を除く）、ON の艦隊について `autoFireFor` を呼ぶ（クリックで選んだ敵 `app.targetId` を優先）。長門モードの一括操作も同じ切替にする。
4. 円（`render.cpp`。GDI のみ・msimg32 不可）
   - 視界円: 味方全艦隊の索敵半径の円の和集合の内側を「明るく」描く。内側は背景を明るい濃紺に、グリッドを明るいシアンに。外側は今まで通り暗い。`CreateEllipticRgn` と `CombineRgn(RGN_OR)` で作ったリージョンでクリップして、背景とグリッドを 2 回描く。
   - 射程円: 選択中の艦隊だけ、ミサイル円（射程 500）とレーザー円（射程 600）を線で描く（色を分ける）。
   - 視界の輪郭線も選択中の艦隊だけ（今まで通り）。艦隊円は段階 25。
