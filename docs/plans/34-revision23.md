# 修正プラン 23（段階 49: 分隊まわりの見直し・ミサイルの簡素化・「開発」ウィンドウ）

## Context
23 回目の依頼（7 点）。AskUserQuestion の答え: 分隊の速力は既定 5 で「武装」ページで変えられる／開発用設定は「設定」から出して上帯の新しい「開発」から開くウィンドウへ移す／視界外で隠すのは敵のミサイル・レーザーだけ／既定値ボタンは「現在の調整値を既定値として書き出す」。見込み費用 $6〜9（20 ドル未満）。大きいので core と win を分けて実装する。

## A. core
1. **分隊どうしは重ならない**: `Battle::separateFleets`（sim.cpp）に分隊（index≥2）どうしの規則を足す。味方・敵・同 player を問わず、距離が `2 × kSquadRadius`（12、tuning.h）未満なら半分ずつ放射状に押して離す（同位置は既存のハッシュで向きを決める）。既存の「他人の艦隊円に入れない」「主艦隊どうし」の規則はそのまま。集合で艦隊円に入って消える動きを妨げないこと（押し離しは距離 12 まで）。
2. **分隊の速力を tune 化**: `WeaponTuning::squadSpeed`（範囲 1〜10、既定 5、`tune.squadSpeed`）。`applySquadSpeed` は移動中・集合中なら `tune.squadSpeed`、停止中は 0。艦隊の最大速度 4（`kMaxSpeed`、`clampSpeed`）は変えない。分隊の `speedLevel` は 4 を超えるので、`fleetSpeed` と SAVE の検証（`speedLevel > kMaxSpeed` 拒否、sim.cpp:137）は分隊だけ上限を `kMaxSquadSpeed`（10）にして通す。`searchRadiusFor` は 0〜4 にクランプのまま（分隊の視界は固定半径なので影響なし）。
3. **ミサイルの簡素化**: `WeaponTuning::missileHitRadius`・`missileDamageRatio`（と `kDefaultMissileDamageRatio`・`kMissileHitRadius` の使用）を削除。着弾は「距離 ≤ 1 tick の進み」だけで判定し、当たった分隊は即撃破（隻数を 0 に、`recordHit`）。レーザー倍率はミサイルに影響しない。`settings.cpp` の `kTuneItems` から 2 項目を削除（旧 `tune.missileHitRadius`/`tune.missileDamageRatio` は読み捨て）。
4. **ロックした分だけ発射**: `int Battle::fireMissileVolley(int fleetId, const std::vector<int>& targets)` を新設。分隊が、クールダウン中でなく弾があるとき、`targets` のうち有効（敵の分隊・見えている・射程内）なものへ 1 つにつき 1 発（弾が尽きたらそこまで、順番どおり）を同じ tick に発射し、クールダウンは全部撃ったあと 1 回だけ設定。戻り値は発射数。`orderTorpidAt`（view.cpp）は、ロック（locked）に有効な分隊が 1 つ以上あれば volley、なければ今まで通り最寄りの 1 発。AI は `fireMissile` のまま。
5. **視界の点判定**: `bool Battle::isPointVisible(int team, Vec2 p) const`（その team の生きている全艦隊の `searchRadiusOf` の和集合に p が入るか。`isVisible` と同じ半径）。

## B. win
6. **ロックした分隊の二重円**: render.cpp の `drawFleet` の `target` リング（赤い二重丸）を、分隊（小さい図形）でも目立つ大きさにする（内側 `max(ir×1.45, 8px)`、外側 `max(ir×2.0, 14px)`、太さ 2）。
7. **視界外の敵ミサイル・レーザーを非表示**: ミサイルは、味方の ものは常に、敵のものは `app.scan` または `isPointVisible(0, ms.pos)` のときだけ描く。レーザーは、味方は常に、敵は `app.scan` または射手が見えている（`isVisible(0, 射手 id)`）ときだけ描く（目標が味方でも射手が見えなければ描かない。render.cpp 457・480 付近）。
8. **「開発」ウィンドウ**: 上帯に「開発(&D)」を新設（`TDOS_DEV_FEATURES` のときだけ。`kMenuDev`）。押すと開発ダイアログが開き、タブは フィルター(タイトル)・フィルター(戦闘)・武装（今の「設定」にある 3 つを移す）。「設定」ダイアログからは開発用の 3 タブを削除（残骸を残さない）。開発ダイアログは OK／キャンセルの 2 ボタン（OK で保存して閉じる）。即時反映（開発モード ON の対戦中は動かした瞬間に `Battle::setTune`、フィルターは今まで通りライブ）、キャンセルで元に戻す、OK で対戦中なら武装・ミサイル間隔を反映、は段階 48 の仕組み（`live` コールバック）をそのまま使う。実装は settings_dialog.cpp を、設定本体と開発ダイアログに分ける（共通の部品は使い回す）。ダイアログ高さ・タブ数（7→4）の見た目を崩さない。
9. **分隊の速力の行**: 武装タブに「分隊の速力」（1〜10、整数、`TuneUnit::Plain`、`&WeaponTuning::squadSpeed`）を追加。ミサイルの「当たり判定」「火力」の行は削除。行数は 12−2+1 ＋ミサイル間隔 ＝ 12 のまま。
10. **既定値として書き出すボタン**: 開発ダイアログの武装タブに「既定値として書き出す」ボタン。押すと、現在の調整値（武装すべて＋ミサイル間隔）を `tune.<名前>=値` の行（設定ファイルの形式）にして、クリップボードへコピーし、「コピーしました」と表示。core に `std::string formatTuneLines(const WeaponTuning&, int missileIntervalTenths)`（settings.cpp。保存と同じ `kTuneItems` から作る）を置いてテストする。通常配布版へは、貼られたその行を次の更新で私がコードの既定値（tuning.h）に反映する運用（ボタン自体は設定を変えない）。

## 進め方（role-loop）
1. `docs/plans/34-revision23.md` にこのプランを保存。
2. tester（core）: ①分隊どうしの重なり（距離 12 未満が押し離される・味方どうし・敵どうし・遠ければ動かない・集合で艦隊円に入って消える動きが妨げられない）②`squadSpeed`（既定 5、範囲 1〜10、保存読込、旧 `missileHitRadius`/`missileDamageRatio` の読み捨て、分隊は 1 tick に 5 の速さで進む、艦隊の最高速は 4 のまま、SAVE で分隊 speedLevel 5〜10 が通る）③ミサイルが当たった分隊は 1 発で撃破・レーザー倍率に依存しない ④`fireMissileVolley`（2 つロック→2 発、弾 1 なら 1 発、クールダウン中は 0 発、射程外・見えない目標は除外、`orderTorpidAt` はロックがあれば全員へ・なければ最寄り 1 発）⑤`isPointVisible` ⑥`formatTuneLines`（全項目が `tune.名=値` で含まれ、旧項目が含まれない）。既存の `missileHitRadius`/`missileDamageRatio`/ミサイル HP の前提テストは新仕様に直す。
3. implementer を 2 回に分ける: (1) core、テスト 0 failures まで (2) win（6〜10）。テストは触らない。
4. 本体: core テスト 0 failures、差分確認（個人情報なし）→ commit・push → CI → dev 一致 → DESIGN.md/PLAN.md（段階 49）/メモリ更新 → 日本語で報告。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures（5v5 CPU 決着テストも。分隊の速度・重ならない規則・ミサイル即撃破で変わるため、落ちたら測って報告）。
- 実機: 分隊が重ならない／分隊が速い（既定 5、武装タブで変更可）／ロック 2 隻で E を押すと 2 発／ロックした分隊が目立つ二重円／敵の視界外のミサイル・レーザーが見えない／上帯の「開発」から 4 タブのウィンドウが開き、「設定」には開発タブがない／「既定値として書き出す」でクリップボードに行が入る／開発モード ON でスライダーが即反映。

## 留意
- 既存の保存データ（SAVE）は、分隊の速度 5 以上が入るので古いビルドでは読めない（新しい SAVE 形式の番号は上げない。検証だけ緩める）。
- 「二十円」は「二重円」と解釈した。分隊どうしの最小距離 12（半径 6×2）は仮置き（必要なら次回に調整）。

## 追記（tester の報告を受けた確定事項）
- `fireMissileVolley` の `fleetId` は撃つ側（主艦隊。分隊は撃てないのは従来どおり）、`targets` が敵の分隊。A-4 の「分隊が」は誤記。
- 1 発も撃たなければクールダウンは設定しない。無効な id（空・範囲外・-1・味方・自分・主艦隊）は除外。重複 id は 1 回だけ撃つ。
- 押し離しは中点を保って 12 以上へ。ちょうど 12 は動かさない。
- `formatTuneLines` は `settings.h`（namespace tdos）。ミサイル間隔のキーは `tune.missileInterval`（10 分の 1 秒の整数）。空でない行は 12 行。
- SAVE の分隊の `speedLevel` は 0〜10（`parseSave` も同じ）。
