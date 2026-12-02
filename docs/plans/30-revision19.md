# 修正プラン 19（段階 45: ★は「1-1」だけ、レーザー火力は攻撃の配分値に対する割合）

## Context
19 回目の依頼。
- マップ上の識別名に「★」を付けるのは「1-1」だけにする（今は番号が 1 から始まる艦隊と分隊すべて＝render.cpp:343 の `f.player == 1`）。
- レーザー火力の調整は「ステータス値に対して何割のダメージが出るか」にする。
AskUserQuestion の答え: ステータス値＝出撃準備で配分する**攻撃の数値**（既定 34）／相手の**防御で減らす**。
費用の見込み $3〜5。

## 1. ★（win のみ、数行）
- `src/win/render.cpp:343` を `f.player == 1 && f.index == 1`（ラベルが「1-1」の艦隊だけ）に。分隊（1-2 以降）や他 player には付けない。core 変更なし。DESIGN.md の「段階 40」の記述（番号が 1 から始まる艦隊と分隊）は新仕様で上書きする旨を段階 45 に書く。

## 2. レーザー火力＝攻撃の配分値に対する割合（core ＋ win）
- 新しい式（整数）: `laserPerSecond(attack, defense, percent) = attack × percent × 50 / (100 × (50 + defense))`（HP/秒。切り捨て）。attack は配分の攻撃値（0〜100）、defense は**相手**の防御値。percent は「攻撃値の何割か」（100＝攻撃値と同じ HP/秒）。攻撃 0 ならレーザーは 0 ダメージ。
- `WeaponTuning::laserDamage`（毎秒の火力）を `laserPercent`（int、%）に置き換える。範囲 10〜10000、既定 **1800**（攻撃 34・防御 33 で 34×1800×50/(100×83)＝約 368 HP/秒。段階 44 の 375 とほぼ同じ強さを保つ）。`kLaserBaseDamage` は廃止し既定値は `kDefaultLaserPercent`(1800)。
- 毎 tick の与え方は段階 44 のまま（`beamCarry += laserPerSecond`、与える HP＝`beamCarry / kTicksPerSec`、残りを繰り越す）。`hitByLaser` の base を新しい `laserPerSecond` に置き換えるだけ。
- ミサイル: 1 発の HP＝`laserPerSecond(attack, defense, laserPercent) × missileDamageRatio / 10`（今の「レーザー毎秒の何倍」を維持。配分の係数は laserPerSecond に含まれるので、`missileDamage()` の (50+攻撃)/(50+防御) の二重掛けはやめる）。最低 1。既定の味方同士（34/33）で約 368×2.0≒737。
- 保存: `tune.laserPercent` を新設。旧 `tune.laserDamage` 行は書かず、読んでも無視。SAVE への影響なし（tune は SAVE に入らない。`beamCarry` はそのまま）。
- 設定ダイアログ（win）: 武装タブの「レーザー火力（HP/秒）」を「レーザー火力（攻撃値の何割・%）」に。スライダー 10〜5000%（ページ 50）… 範囲の上限は core に合わせて 10000 まで（スライダーは 50 刻み）。値表示は「1800 %」。初期値ボタンは既定へ。

## 進め方（role-loop）
1. `docs/plans/30-revision19.md` にこのプランを保存。
2. tester: ①`laserPerSecond` の式（(34,33,1800)→約 368、攻撃 0→0、防御で減る、percent に比例、境界）②`WeaponTuning::laserPercent` の既定・範囲・保存/読込、旧 `tune.laserDamage` の読み捨て ③レーザー 30 tick で配分どおりに減る（攻撃・防御を変えて）④ミサイル 1 発の HP＝laserPerSecond×倍率（既定で約 737、レーザー割合を変えると比例、二重掛けなし）。段階 44 の `beamDps`/`beamLoss`/`missileHp`（tests/sim_test_util.h）や laserDamage(毎秒)・既定 375/750 前提のテストを新式に直す。
3. implementer: core → win（★、割合の行）。テストは触らない。
4. 本体: core テスト 0 failures、差分確認 → commit・push → CI → dev 一致 → DESIGN.md/PLAN.md（段階 45）/メモリ更新 → 日本語で報告。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: マップの「★」が 1-1 だけに付く（分隊 1-2 などには付かない）／武装タブのレーザー火力が「%」で出て、割合を変えるとレーザーの減り方が比例して変わる／攻撃の配分を変えても反映される／ミサイルもレーザー割合に連動する。

## 留意
- 保存済みの武装設定（`tune.laserDamage`）は無視され、`laserPercent` は既定 1800% から始まる。
- 配分の攻撃が 0 だとレーザーのダメージは 0（意図どおり）。ミサイルは最低 1。
