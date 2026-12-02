# 修正プラン 20（段階 46: レーザー式の見直し＋対戦中に武装設定が反映されないバグ）

## Context
20 回目の依頼。段階 45 のレーザー式（割合%・防御 50/(50+防御)）を、次の仕様に置き換える。
- 攻撃値 100 のとき 100 HP/秒（倍率 ×1 のとき）。火力調整は倍率 ×1〜100。
- 防御値 100 で軽減率 50%、0 で 0%（軽減率＝防御÷2 %）。
- バグ: 武装設定（特に円）を「適用」しても反映されない。
原因（確認済み）: 戦闘の `Battle` は開始時に `config_.tune` へ武装設定をコピーして持つ（app.cpp:681 `startBattle`）。メニューの設定ダイアログ（app.cpp:788）は `app.settings.tune` だけ書き換えるので、対戦中に開いて適用しても、描画（render.cpp:297-301 は `app.battle.tune()`）もシミュレーションも古いコピーのまま。ロック数だけ `activeTune(app)` を直接読むので反映されて見える。
AskUserQuestion の答え: 倍率の既定は ×10。見込み費用 $3〜5。

## 1. レーザー式（core）
- `laserPerSecond(attack, defense, multiplier)` ＝ `attack × multiplier × (200 − defense) / 200`（long long、切り捨て、HP/秒）。攻撃 100・防御 0・×1 → 100。防御 100 → 半分。防御は 0〜100 を前提（200 − 防御 が負にならないよう max(0, …)）。攻撃 0 → 0。
- `WeaponTuning::laserPercent` を `laserMultiplier`（int、整数倍、範囲 1〜100、既定 `kDefaultLaserMultiplier` = 10）に置き換える。既定（34/33）で毎秒 34×10×167/200 = 283 HP、ミサイル 1 発 = 283 × 倍率(2.0) = 566。
- ミサイル HP は今まで通り `max(1, laserPerSecond × missileDamageRatio / 10)`。毎 tick の与え方（`beamCarry`）は変えない。
- 保存: `tune.laserMultiplier` を新設（settings.cpp の `kTuneItems`）。旧 `tune.laserPercent` / `tune.laserDamage` 行は読んでも無視。SAVE は変更なし（tune は入らない）。
- 既存テストの `laserPercent`・`beamDps`/`beamLoss`/`missileHp`（tests/sim_test_util.h）と既定値（204/408 など）前提を新式に直す。

## 2. バグ修正（core ＋ win）
- core: `Battle::setTune(const WeaponTuning&)` を追加（`config_.tune` を差し替える）。範囲クランプは設定読み込み側にあるのでそのまま入れる。差し替えても生きているミサイル・ビームは壊れない（どれも毎 tick に `config_.tune` を読むだけ）。弾数（`missilesPerFullFleet`）は開始時に決まるので遡って変えない（既知の制限として DESIGN.md に書く）。
- win: `kMenuSettings` でダイアログを閉じた直後、`app.screen == Screen::Battle` なら `app.config.tune = activeTune(app); app.battle.setTune(activeTune(app));` を呼ぶ（OK でも、適用→キャンセルでも、保存済みの値に合わせる）。
- 念のため、同じ原因で効かなかった他の項目（視界円・射程円・ミサイル速度/当たり判定・ロック数）が全部効くことをテストで確かめる。

## 3. 設定ダイアログ（win）
- 武装タブの「レーザー火力（攻撃値の何割・%）」を「レーザー火力の倍率（×）」に。スライダー 1〜100、1 刻み（ページ 10）。値表示は「×10」。`TuneUnit` に整数倍用の単位（例 `Times`）を足す。初期値ボタンは既定 ×10 へ。

## 進め方（role-loop）
1. `docs/plans/31-revision20.md` にこのプランを保存。
2. tester: ①`laserPerSecond` の式（(100,0,1)→100、(100,100,1)→50、(34,33,10)→283、攻撃 0→0、倍率に比例、防御で単調減少）②`laserMultiplier` の既定・範囲・保存/読込、旧 `tune.laserPercent` の読み捨て ③レーザー 30 tick の減り方 ④ミサイル 1 発の HP ⑤`Battle::setTune`: 戦闘途中で `fleetCircleRadius`/`laserRange`/`missileRange`/視界円を変えると、次の tick からその値で判定される（分隊が円の内外になる、射程外になる等）。
3. implementer: core → win。テストは触らない。
4. 本体: core テスト 0 failures、差分確認（個人情報なし）→ commit・push → CI → dev 一致 → DESIGN.md/PLAN.md（段階 46）/メモリ更新 → 日本語で報告。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI。
- AI 同士 5v5 の決着テスト（tests/test_ai.cpp）が既定 ×10（毎秒 283）で通ること。通らなければ既定の候補（×5 など）を測って報告し、本体が選ぶ。
- 実機: 対戦中に武装設定の円（艦隊円・射程・視界）を変えて適用 → すぐ円の大きさと判定が変わる／レーザー倍率 ×1〜100／防御を上げると与ダメージが最大半分に。

## 留意
- 保存済みの `laserPercent` は無視され、倍率は既定 ×10 から始まる。
- 既定の強さは今（約 204）より少し強い（約 283）。
