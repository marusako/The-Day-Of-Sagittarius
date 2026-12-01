# 修正プラン 9（段階 32: 出撃前画面のウィンドウ化と表示・ミサイル操作の調整）

## Context
修正 8（段階 30〜31）は完了・dev 公開済み。実機のスクリーンショットを見ながらの 9 回目の依頼で、5 点の直し。すべて `src/win` の変更（core は触らない）。win は CI のビルドだけが確認手段なので、段階 32 の 1 段階で implementer に任せ、push → CI → dev 確認 → 文書・メモリ更新の流れで進める。費用は $2〜3 の見込み。

## 変更内容（`src/win`）
1. **合計超過は赤字だけ**（`screens.cpp` の `refreshAllocation`）
   - 合計が 100 を超えたとき、`totalLabel`（「合計 N」）の文字色だけを赤にする（`WM_CTLCOLORSTATIC` で `totalLabel` を判定。`app.cpp:783` の既存分岐に足す）。
   - `warnLabel` の「超過 +N」「不足 N」の文字は出さない（ラベルごと撤去）。不足（100 未満）は今まで通り黒のまま、出撃ボタンが押せないだけ。
2. **出撃前画面をウィンドウ（ダイアログ）で出す**
   - タイトルで「出撃」を押すと、画面を切り替えず、タイトル画面の上にモーダルのウィンドウ（設定ダイアログ `settings_dialog.cpp` と同じ作り・`dialog_template.h` を使う）として出撃準備を開く。中身は今と同じ（出撃条件・ステータス配分スライダー・合計・リセット・AI 選択・長門モード・出撃ボタン）。
   - 「出撃」でダイアログを閉じて対戦開始（`startBattle`）、閉じる／Esc／右クリックでタイトルに戻る（`Screen::Setup` は廃止。`showScreen` の Setup 分岐・`drawSetupFrames`・`handleSetupScroll` を整理）。`SetupConfig` の保持は今まで通り。
   - 部品の配置は今の `createSetupControls` の座標を流用し、ダイアログ内の座標に直す。
3. **視界円は境界線・十字線を出さない**（`render.cpp` の `drawFleet`）
   - 選択中艦隊の視界円の輪郭（`circle`）と中心を通る縦横の十字線を削除する。視界の明るい領域（`kBgLit` の塗り）はそのまま残す。
   - 射程円（ミサイル 900・レーザー 500）と艦隊円は今まで通り輪郭あり。
   - チート scan の敵視界円は、見えなくなるため輪郭（赤の細線）を残す（要望は自分の視界円の話と解釈）。
4. **分隊操作中も艦隊の射程などを表示**（`drawFleet`）
   - 選択が分隊のとき、親艦隊（`parentFleetId`）の位置にミサイル円・レーザー円・艦隊円を描く（親が選択中のときと同じ見た目）。分隊自身の視界の明るい塗りは今まで通り。親が複数選択に入っていても二重描画しない。
5. **ミサイルは単発**（`app.cpp`）
   - TORPID ボタン／キー（`Action::Torpid`）は ON/OFF の切り替えをやめ、押すたびに対象（選択艦隊の親。`fleetTargetsOf`）が現在の標的（`app.targetId`、なければ最寄りの視界内の敵）に 1 発ずつ撃つ（`autoFireFor(app.battle, {}, ids, app.targetId)` を 1 回呼ぶ。発射間隔 `missileInterval` に引っかかる間は撃てない）。
   - `missileOn` と毎 tick の自動ミサイル（`autoFireHuman` のミサイル側）を撤去。TORPID ボタンは押した間だけくぼむ表示（`pressedButton`）で、ON のオレンジ点灯はなし。MAP 左上の「MISSILE n ON/OFF」は弾数だけの表示にする。
   - レーザーは今まで通り ON/OFF の切り替え（要望はミサイルだけ）。

## 進め方
- `docs/plans/20-revision9.md` に上記を外から見える形で書く → implementer（`src/win` のみ。core・tests は触らない）→ 本体が差分確認（個人情報・テスト未変更）→ commit・push → `gh run watch`（headSha 一致）→ dev の `build-id.txt` 確認 → DESIGN.md・PLAN.md（段階 32 の行）・メモリ更新して push。
- core のテストは変えない（634 本のまま）。確認のため一度実行する。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で 0 failures のまま。
- win: CI（MSVC）のビルド成功。
- 実機確認項目: ①ステータス配分で合計 100 超過のとき「合計」だけ赤字で他の表示が出ない ②「出撃」でウィンドウが開き、出撃・閉じる・Esc で正しく動く（部品のはみ出しなし）③視界の輪郭線・十字が消え、明るい領域だけ残る ④分隊を選んでも親艦隊の射程円・艦隊円が出る ⑤TORPID を押すと 1 発ずつ撃つ（連打で間隔制限あり）。

## 留意
- 出撃準備のウィンドウ化は、Win32 のダイアログ（モーダル）で作る。実機でレイアウトを確認する必要がある。
