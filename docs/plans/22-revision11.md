# 修正プラン 11（段階 35: レーザーの間隔短縮と慣性・ミサイル射程 600・MAP 左上のフォント修正）

## Context
修正 10（段階 33〜34）は完了・dev 公開済み。11 回目の依頼は 3 点: ①レーザーの発射間隔を短くし、慣性をつける ②ミサイルの射程を直径 6 マス、レーザーを直径 9 マスにする ③MAP 左上の情報のフォントがたまに太くなる原因の確認と修正。
AskUserQuestion の答え: 慣性＝「撃った艦隊の速度を引き継ぐ」、間隔＝「8 tick（約 0.27 秒、30 tick/秒）」。
段階 35 は core（tester → implementer → テスト）と、win の小さな直し（本体が直接）を 1 回の push にまとめる。費用は $2〜3 の見込み。

## core（`src/core`、`tests/`）
- **射程**（`tuning.h`）: `kMissileRange` 500 → 600（直径 6 マス。1 マス＝200、半径＝直径÷2×200 の関係は今まで通り）。`kShellRange` は 900（直径 9 マス）のまま。誘導が弱まったミサイルの飛距離上限 `kMissileMaxTravel` は 560 → 610（射程 600 より少し長い。720 だと速度 4 が逃げ切れないため。仮・実機で調整）。コメントの直径も直す。
- **発射間隔**: `kCannonIntervalTicks` 15 → 8。レーザー＜ミサイルの CT の関係（`kDefaultMissileIntervalTicks` より短い）は維持。
- **レーザーの慣性**: `Shell` に `Vec2 vel`（撃った艦隊の速度。1 秒あたり）を足す。
  - 発射時（`fireCannon`）: 撃った艦隊が移動中（`hasDest` で目的地へ向かっている）なら、目的地への単位ベクトル × `fleetSpeed(speedLevel, speed 配分)`、止まっていれば (0,0)。集合中の艦隊も同じ式（`dest` へ向かう）。
  - 飛行（`moveShells`）: 1 tick の移動は `(dir × kShellSpeed + vel) / kTicksPerSec`。`travelled`（射程の消費）は弾自身の速さ `kShellSpeed / kTicksPerSec` ぶんだけ増やす（慣性は射程を変えない）。当たり判定（半径 `kShellHitRadius`）は今まで通り弾の位置で行う。
  - `dir` は発射時の目標への向き（慣性ぶんの先読みはしない）。
- **SAVE 6**: shell の行に `vel.x`・`vel.y` を足す（`save.cpp`。SAVE 5 以前は読まない。拒否メッセージは既存の「旧形式のセーブデータです」）。スナップショットの検証（有限値）も追加。
- テスト更新の見込み: ミサイル射程 500 前提（`test_weapons`・`test_fleet_ops`・`test_revision8`・`test_sim` など）、レーザー間隔 15 前提（`test_cannon`・`test_weapons`・`test_events`・`test_ai_cannon`）、`kMissileMaxTravel` 前提、`test_save`（SAVE 5 → 6）。新規は慣性: 停止中は従来通り、移動中は弾が進行方向にずれる・`travelled` は変わらない・射程は 900 のまま・セーブ往復で `vel` が残る。

## win（`src/win`、本体が直接直す小さな変更）
- **MAP 左上のフォントが太くなる原因**: `render.cpp` の `drawMap` は、左上の 6 行（`text(dc, 8, 6, …)` など）を描く前にフォントを選んでいない。直前の `drawFleet` が最後に `SelectObject(dc, labelFont)` / `normalFont`（艦隊ラベル用の `app.smallFont`（12px）または隻数用の `app.font`（15px）。どちらも太字ではなく、大きさが違う）を選んだままで、最後に描いた艦隊が主艦隊なら 15px、分隊なら 12px、ラベルを描いた艦隊がなければ 15px になり、左上の文字の大きさ（見た目の太さ）が変わる。「たまに」になるのはこのため。
  - 直し: 左上の情報（と右上のチート表示・通知など）を描く前に `SelectObject(dc, app.font)` を明示する。`drawMap` の `SaveDC`/`RestoreDC` の中で行う。
- 描画の射程円は定数から描いているので変更なし。設定ダイアログの説明文に射程・間隔の数値は書かれていないので変更なし（念のため grep で確認）。

## 進め方（role-loop）
1. `docs/plans/22-revision11.md` にこのプランを書く。
2. tester に core のテストを依頼 → 落ちることを確認 → 報告の「あいまいな点・前提」を読む。
3. implementer（core）→ テスト 0 failures → 差分確認（個人情報・テスト未変更）。
4. 本体が win のフォント修正 → commit・push → CI・dev の `build-id.txt` 確認。
5. DESIGN.md・PLAN.md（段階 35）・メモリ更新して push。最後に日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で 0 failures。win は CI（MSVC）のビルド成功。
- 実機: ①ミサイル円が直径 6 マス、レーザー円が 9 マス ②レーザーが約 0.27 秒ごとに撃てる ③動きながら撃つと弾が進行方向に流れる（停止中はまっすぐ）④MAP 左上の 6 行の文字の太さが常に同じ。

## 留意
- 慣性は弾に加わるだけで、`dir`（撃つ向き）の先読みはしない。動く的には従来より当たりにくく／当たりやすくなる向きがある（実機で見る）。
- 間隔 8 tick でレーザーの火力が約 2 倍になる。釣り合いは実機で調整（`tuning.h`）。
