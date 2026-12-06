# 修正プラン 39（段階 86〜90）

## Context
α版を実機で遊んだユーザーからの要望。操作を前の形に戻し、範囲選択とステルスをなくして、艦隊円を「入れない壁」から「本体どうしが重ならない」判定に変える。ミサイルの CT を伸ばし、艦隊円を少し大きくする。ステルスの代わりの逃げる手段は今回は作らない（実機で遊んでから決める。ユーザー指定）。

## 段階 86: ホイールを元に戻す
- `src/win/app.cpp` の `WM_MOUSEWHEEL`: ホイールだけで拡大・縮小（`zoomCamera`）、**Shift**+ホイール（`MK_SHIFT`）で速度変更。
- 説明文を更新する: `src/win/settings_dialog.cpp` の操作説明（61・66・67 行付近）とマウスの注記（295 行付近）。

## 段階 87: 範囲選択の削除
- `app.cpp` の Ctrl+左ドラッグ（`boxing`・`boxEnd`・`selectSquadsInBox`）、`app.h` の項目、`render.cpp` の枠の描画（632 行付近）、`core/view.*` の `squadsInRect` と `tests/test_revision24.cpp` のそのテストを削除する。Ctrl+左クリックは普通のクリックと同じ扱いになる（長門のチートの Ctrl 一括命令はそのまま残す）。
- 説明文から四角選択の記述を消す。

## 段階 88: ミサイルの CT を 15 秒（上限 20 秒）に
- `src/core/settings.cpp`: `kDefaultMissileInterval` を 100 → 150、`kMaxMissileInterval` を 100 → 200（10 分の 1 秒単位）。
- `src/win/tabbed_dialog.cpp` の `intervalFromPos`・`refreshIntervalSlider` と、スライダーの範囲（設定と開発画面）を 0〜40 の位置（0.5 秒刻みで 0〜20 秒）に広げる。

## 段階 89: 艦隊円は重ならない判定に。直径 1.5 マス
- `gameDefaultTuning()`（`src/core/tuning.h`）に `fleetCircleRadius = 150` を足す（`WeaponTuning{}` の 100 はテストの基準値なので変えない）。
- `src/core/sim.cpp`: 「他人の艦隊円（`isForeignCircle`）に入れない」をやめ、**本体どうしが重ならない**判定にする。
  - 旗艦どうし: 距離 2×`kFleetRadius`（40）より近づけない。押し合いの規則（速いほうが戻される・同じ速さなら両方が移動前に戻る）は `separateFleets` の今の形のまま、半径だけ差し替える。
  - 分隊と他人の旗艦: `kFleetRadius`＋`kSquadRadius` より近づけない（分隊を押し出す）。分隊どうしは今の `separateSquads` のまま。
  - 自分の分隊と自分の旗艦は今までどおり対象外（集合・合体は艦隊円で判定する）。
  - 同じ半径の差し替えを `isFreeSpot`・`squadGoal`・`isNearForeignCircle`・`steerSquad`・発艦位置の確認（`launchSquads` 内の `clear` 判定）にも行う。分隊の出現範囲と合体の判定は艦隊円のまま。
- 関係するテスト（`test_revision8・15・16・20・22・23`、`test_events`、`test_cannon`、`test_fleet_ops`）のうち「円に入れない」前提のものは、新しい規則に合わせて書き直す。

## 段階 90: ステルスの廃止
- `src/core/sim.*`: `Fleet::stealth`、`setSpeed` のステルス判定、`breakStealth`（命中で速度 1）、ステルス旗艦をミサイルで狙う処理（`orderTorpidAt` の自動追加・`kMissileFlagshipDamage`）、`isVisible` の分岐、`BattleEvent::hiddenMissileHit` を削除する。ミサイルは分隊だけを狙う形に戻る。
- `src/core/sound.cpp`: `Hit` は常に無音（艦隊への命中音は鳴る場面がなくなる。分隊撃破の音は残る）。
- `src/core/save.cpp`: TDOS-SAVE 11（stealth の列なし）。10 は読み込み、stealth の列は読み捨てる。
- `src/win/render.cpp`: STEALTH ON/OFF の表示と緑の円をなくす（左上の情報は 6 行）。`app.cpp`・`view.cpp` の stealth の参照も消す。
- テスト: `test_revision33`・`test_revision35`・`test_sound_samples` のステルス関連を削除、または「ステルスにならない」確認に書き換える。

## 設定の引き継ぎ
- 終了時に全項目を保存するため、前の版の `tune.fleetCircleRadius` と `combat.missileInterval` が新しい既定値を上書きしてしまう。設定の `format=5` を 6 に上げ、5 以下の設定ではこの 2 行を読まない（テストで確認する）。

## 文書
- `PLAN.md`（段階 86〜90）、`DESIGN.md`（操作・艦隊円・ステルス廃止・セーブ 11）、`docs/plans/50-revision39.md`、`docs/cpu-principles.md`（CPU がステルスや艦隊円の壁を前提にしていないか確認し、変わる点があれば更新する）、記憶 `project-status.md`。

## テスト（先に書く）
- 旗艦どうしは 40 より近づかない／艦隊円の中まで入れる。速いほうが戻される・同じ速さなら両方止まる。
- 敵の分隊は他人の艦隊円の中に入れるが、旗艦の本体とは重ならない。
- 設定の既定: 艦隊円の半径 150、ミサイルの CT 150（上限 200）。format 5 の古い行で上書きされない。
- 速度を 0 にしてもステルスにならない。ミサイルは旗艦を狙わない。TDOS-SAVE 10 を読み込める。

## 検証
- `g++` で全テストを走らせ、終了コードで判定する。CPU 同士の試走（`sim.cpp`）で決着の具合を見る（艦隊円の壁がなくなると変わる見込み）。
- commit・push → CI → α版の更新を確認する。画面と操作は実機で確認してもらう。
