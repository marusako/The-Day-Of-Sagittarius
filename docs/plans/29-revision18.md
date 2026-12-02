# 修正プラン 18（段階 44: 火力＝HP、レーザーは毎秒火力、円の数値は直径のマス数）

## Context
18 回目の依頼（武装設定まわりの意味の整理）。
- 火力＝HP1。ダメージの数値がそのまま減る HP（隻数。1 隻＝HP1）。
- レーザー間隔を消し、レーザー火力は「1 秒間に与える火力」にする。
- 射程は（レーザー・ミサイルとも）円。円の数値は「直径のマス数」（1 マス＝200）。
AskUserQuestion の答え: 射程の既定は**直径 9 マス（今の半分）**／攻撃・防御の配分の影響は**残す**／マスの刻みは **0.5 マス**。
追加の指示: ミサイルの火力は「レーザー 1 秒の火力の何倍か」で調整する（ステータス配分の火力値の影響は残したまま）。
費用の見込み $5〜8。

## 現状
- `WeaponTuning`（src/core/tuning.h）はワールド座標の半径 int（laserRange/missileRange 1800、fleetCircleRadius 100、視界 300/400/300）。`laserInterval`（8 tick）と `Fleet::cannonCooldown` で「間隔ごとに 1 回 `laserDamage`（100）」。ダメージ = 火力×(50+攻撃)/(50+相手の防御)（`laserDamage()`/`missileDamage()`、sim.cpp:22-32）。
- レーザーは線方式。`fireCannon` で線がつながり即 1 回、以後 `processBeams`（sim.cpp:~345）が間隔ごと。`cannonCooldown` は sim.cpp:143/172/343/359/461、ai.cpp:40、save.cpp:190/247 で使用（SAVE format 7）。
- 射程円・艦隊円は render.cpp:297-301 で `半径×zoom`。設定ダイアログの表は settings_dialog.cpp:~291（`kTuneRows`）、保存は settings.cpp:~127（`kTuneItems`）。

## 1. 意味と単位（core）
- **円の単位**: core の `WeaponTuning` は今のまま半径（ワールド単位）の int で持つ。「直径のマス数 d」との変換は半径＝d×100（1 マス＝`kGridStep` 200、直径→半径で半分）。変換は tuning.h の小さい関数（`radiusFromCells(double)` / `cellsFromRadius(int)` など）にまとめ、ダイアログ表示だけがマス単位。0.5 マス刻み＝半径 50 刻み。
- **射程の既定**: `kLaserRange` / `kMissileRange` を **900**（直径 9 マス）に。`kMissileMaxTravel`、ミサイルの飛距離上限、AI の射程判定は定数・tune から導かれるので追従する。艦隊円（既定 100＝直径 1 マス）と視界円（300/400/300＝直径 3/4/3 マス）の実寸は変えない。
- **範囲（半径 int）**: 射程 300〜2500（直径 3〜25 マス）、艦隊円 50〜400（0.5〜4 マス）、視界 3 項目 100〜1000（1〜10 マス。最大≥最小は今のまま）。火力: レーザー（毎秒）1〜5000、ミサイル倍率 0.1〜20.0 倍。
- **レーザー**: `laserInterval` と `Fleet::cannonCooldown` を**削除**（残骸を残さない）。`laserDamage` の意味を「毎秒の火力（HP/秒）」にし、既定は今の実効値と同じ **375**（100×30/8）。毎 tick のダメージは `laserDamage × (50+攻撃)/(50+防御) ÷ kTicksPerSec`（配分の影響を残す）。端数は整数で繰り越す（艦隊ごとに `Fleet::beamCarry`: 毎 tick `acc += dpsAdjusted`、与える HP＝`acc / kTicksPerSec`、`acc %= kTicksPerSec`。決定的で SAVE に保存）。配分が初期値同士（34/33）なら 1 秒で約 HP375＋α になることをテストで固定。
- `fireCannon` は線をつなぐだけ（距離・可視・旗艦のみ・敵のみは今のまま。**ダメージは次の tick の `processBeams` から**）。線は目標の死亡・不可視・射程外で切れる今の仕様のまま。`cannonCooldown` に依存していた判定（`fireCannon` の拒否、`autoFireFor`/AI の「CT 中は撃たない」）は削除。
- **ミサイル火力＝レーザー毎秒火力の倍率**: `WeaponTuning::missileDamage`（HP）を `missileDamageRatio`（int、10 分の 1 単位。既定 20＝2.0 倍、範囲 1〜200＝0.1〜20.0 倍）に置き換える。1 発の基本 HP＝`laserDamage（毎秒）× ratio / 10`（既定 375×2.0＝750 で今と同じ）。配分の影響（`missileDamage()` の (50+攻撃)/(50+防御)）は今のまま掛ける。レーザー火力を変えるとミサイルも比例して変わる。`kMissileBaseDamage` は定数として残さず、既定値の導出（`kLaserBaseDamage` 毎秒 375 × 2.0）にする。保存は `tune.missileDamageRatio`（旧 `tune.missileDamage` 行は書かず、読み捨て）。
- SAVE: `cannonCooldown` の列を `beamCarry` に置き換え、**format 8**（format 7 は拒否。以前の流儀どおり）。
- 設定の保存: `tune.laserInterval` 行は書かず、読んでも無視。`tune.laserDamage` の意味が毎秒に変わる・射程の単位は半径のままなので、**古い保存値（射程 1800 など）は残る**。実機では「初期値に戻す」で新既定にする。

## 2. win（見た目・ダイアログ）
- 武装タブ（13 → 12 行。間隔を外す）: 「レーザー火力（HP/秒）」「レーザー射程（円の直径・マス）」「ミサイル火力（レーザー毎秒の何倍・0.5 刻み、例「2.0 倍」）」「ミサイル射程（直径・マス）」「艦隊円（直径・マス）」「艦隊視界円 最小/最大（直径・マス）」「分隊視界円（直径・マス）」ほか。マスの行は 0.5 刻みのスライダー、値は小数 1 桁で表示（例「9.0 マス」）。内部は半径 int との相互変換。依頼の番号付けは「間隔」を除いて詰める。
- render.cpp の射程円・艦隊円・視界円は半径の値を使い続けるので描画の式は不変（既定の射程円だけ半分の大きさになる）。
- 12 行になるので高さ 300 のままで足りる（足りなければ詰める）。

## 進め方（role-loop）
1. `docs/plans/29-revision18.md` にこのプランを保存。
2. tester: ①レーザーの毎秒火力（30 tick で 375 前後、配分で増減、端数の繰り越しが決定的、fireCannon 直後は未ダメージで次 tick から、目標が切れると止まる、`cannonCooldown`/`laserInterval` が消えたこと＝それに依存する旧テストの書き直し）②射程既定 900（`kLaserRange`/`kMissileRange`）と tune の範囲 ③セーブ format 8（往復、7 は拒否）④`tune.laserInterval` 行を書かない/読み捨てる ⑤変換関数（マス↔半径、0.5 刻み、丸め）⑥ミサイル 1 発の HP がレーザー毎秒火力×倍率×配分になること（レーザー火力を変えると比例、既定で 750）。旧仕様のテスト（間隔 8 tick・CT・射程 1800 前提・SAVE 7）を新仕様に直す。
3. implementer: core → win。テストは触らない。
4. 本体: core テスト 0 failures、差分確認 → commit・push → CI → dev 一致 → DESIGN.md/PLAN.md（段階 44）/メモリ更新 → 日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: 武装タブの射程が「マス（直径）」で出る／既定の射程円が今の半分／レーザーが毎秒の火力どおりに HP を減らす／間隔の行が無い／艦隊円・視界円の数値が直径のマスで、見た目の大きさと合う／再起動後も残る。

## 留意
- 既定の射程が半分になるので、視界（直径 3〜4 マス）に対し射程は 9 マス。視界内でしか撃てない仕様は変わらず、実質は視界が射程を制限する。
- 古い保存の `tune.*`（射程 1800 など）と SAVE format 7 のセーブは使えなくなる（セーブは再作成）。
