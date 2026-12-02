# 修正プラン 15（段階 41: 武装の対象制限・射程 9 マス・迎撃・右クリックのロックオン）

## Context
15 回目の依頼（武装）。①レーザーは艦隊（旗艦）だけを撃つ。射程 9 マス ②ミサイルは分隊だけを撃つ。分隊が自分側の艦隊円内にいたら、その分隊をロックオンしたミサイルを消す（迎撃）。射程 9 マス ③ロックオンは右クリックで艦隊・分隊を選ぶ。選択済みをもう一度右クリックすると解除。
AskUserQuestion の答え: 射程は 9 マス = 1800（半径で 9 マス。1 マス = 200）／ロックオンは複数選択できる／迎撃は自分側の艦隊円／ロックオンは右クリックだけ、地図のつかみ移動は敵以外の場所で。
費用の見込み $5〜8。

## 現状（調査結果）
- tuning.h: `kLaserRange` 900、`kMissileRange` 600、`kMissileMaxTravel` 610、`kFleetCircleRadius` 100。
- sim.cpp: `fireMissile`(:417)・`fireCannon`(:432) は目標の種類を制限していない（射手が分隊なら失敗するだけ）。`moveMissiles`(:280) が `alive=false` にするのは目標死亡・命中・飛距離超過のみ。迎撃なし。
- view.cpp: `pickEnemyFleet`(:96)、`orderTorpid`/`orderCannon`/`autoFireFor`。目標は `targetId` 1 つで、撃てなければ最寄りへ。
- app.cpp: 左クリック `onLeftClick`(:425) が敵を `app.targetId` に入れる。右クリック `WM_RBUTTONDOWN`(:966) はマップのつかみ移動と CONDITION のグループ切り替え。`fixTarget`(:268) が見えなくなった目標を外す。
- ai.cpp: ミサイルは大将→旗艦→分隊の順、レーザーは最寄り。

## 1. core
- `tuning.h`: `kLaserRange = 1800`、`kMissileRange = 1800`、`kMissileMaxTravel = kMissileRange + 10`（1810）。
- `sim.cpp`:
  - `fireCannon`: 目標が旗艦（`isFlagship(t.index)`）でなければ失敗（何も変えない）。
  - `fireMissile`: 目標が分隊（`index >= 2`）でなければ失敗。
  - `processBeams`: 目標が旗艦でなくなる事は無いので変更なし。
  - 迎撃: `Battle::inOwnFleetCircle(int fleetId) const`（公開）を追加。分隊が自分側の生きている旗艦から `kFleetCircleRadius` 以下にいたら true（境界を含む。`mergeGatherers` と同じ基準）。`moveMissiles` の先頭で、目標がこの条件を満たすミサイルは `alive=false`（命中判定より先）。
  - SAVE の形式は変えない（7 のまま）。
- `view.h/.cpp`: ロックオンを複数にするため、目標を `std::vector<int>`（ロック済み id）で受ける形にする。
  - `orderCannon` / `orderTorpid` / `autoFireFor`: レーザーはロック済みのうち撃てる旗艦（射程内で最寄り）、ミサイルはロック済みのうち撃てる分隊（最寄り）を選ぶ。撃てるロック済みが無いときは、従来どおり見える敵の中から種類が合う最寄りへ（レーザー=旗艦、ミサイル=分隊）。
  - 呼び出し側のシグネチャ変更は tester が決められるよう、`autoFireFor(Battle&, ids, ids, const std::vector<int>& locked)` の形にする（旧: 目標 id 1 つ、`-1` が最寄り。空の vector が `-1` に相当）。
- `ai.cpp`: ミサイルは見える敵分隊（最寄り）だけを撃つ（旗艦・大将は撃たない）。レーザーは見える敵旗艦（射程内で最寄り）だけ。

## 2. win
- `app.h`: `targetId`（int）を `lockIds`（`std::vector<int>`）に置き換える。
- `app.cpp`:
  - 右クリック（マップ上）: `pickEnemyFleet` に当たったら、その id をロックに追加（すでに入っていれば解除）。当たらなければ従来のつかみ移動。CONDITION 行の右クリックは従来どおり。
  - 左クリック: 敵のロックオンはしない（味方の選択と移動だけ）。
  - `fixTarget`: 見えなくなった（死亡含む）敵を `lockIds` から外す。リセット・画面遷移で空にする。
  - 発射処理は `lockIds` を新しい `autoFireFor` / `orderCannon` / `orderTorpid` に渡す。
- `render.cpp`: ロック済みの敵すべてに赤い二重丸を描く。
- `settings_dialog.cpp`: 説明文を更新（右クリック=ロックオン／解除、レーザー=艦隊だけ、ミサイル=分隊だけ・艦隊円の中では迎撃される、射程 9 マス）。

## 3. 文書
- DESIGN.md に「段階 41（修正 15）」を追加し、古い射程・武装の記述（行 48・49・95・104・110 など）に「段階 41 で変更」と注記。PLAN.md に 41 行、メモリ更新。

## 進め方（role-loop）
1. `docs/plans/26-revision15.md` にこのプランを保存。
2. tester: 次を落ちるテストとして書く（既存の `test_weapons.cpp`・`test_cannon.cpp`・`test_fleet_ops.cpp`・`test_view*.cpp`・`test_ai*.cpp`・`test_revision8.cpp` のうち、射程 900/600・目標制限・旧シグネチャに依存する検査も新仕様に直す）。
   - 定数（1800・1800・1810）。レーザーは分隊を撃てず旗艦を撃てる。ミサイルは旗艦を撃てず分隊を撃てる。境界（1800 ちょうどは成功、1801 は失敗）。
   - 迎撃: 自分側旗艦の円内（半径 100、境界含む）の分隊を狙うミサイルは次の tick で `alive=false`。円の外なら当たる。敵側分隊も同様。別の艦隊のミサイルや他の分隊を狙うものは消えない。円に入った時点で飛行中のものも消える。
   - view: 複数ロックの選び方（ロック済みの最寄り優先、無ければ種類が合う最寄り、空リスト）。
   - AI: ミサイルは分隊だけ、レーザーは旗艦だけ。
3. implementer: core → win。テストは触らない。
4. 本体: core テスト 0 failures、差分確認（個人情報・テスト変更）→ commit・push → CI → dev の `build-id.txt` 一致 → 文書・メモリ更新 → 日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: 右クリックで敵（旗艦・分隊）が選ばれ赤二重丸が付く／もう一度で消える／複数付けられる／敵のいない所の右クリックで地図をつかめる／左クリックで敵をロックしない／レーザーが分隊に向かない／ミサイルが旗艦に向かない／分隊が旗艦の円に入るとミサイルが消える／射程が 9 マス。

## 留意（推測を含む）
- 視界半径（`searchRadiusFor`）は 1800 より小さい可能性が高く、その場合は「見えている敵」しか撃てないので、実質の射程は視界で決まる（視界は今回変えない）。実機で気になれば別途相談。
- ミサイルは分隊専用になり、CPU も旗艦へ撃たなくなるため、戦闘バランスが変わる（旗艦はレーザーのみで攻撃される）。
- ミサイル配列は消えた弾を取り除かないままなので、迎撃で `alive=false` が増える。SAVE 肥大の懸念は今回は触らない。
