# 修正プラン 12（段階 36〜37: マップ 3 段階・タイトル再現・START/LOAD）

## Context
12 回目の依頼: ①マップを広げ、1v1・3v3・5v5 に合わせて 3 段階にする ②添付画像（原作のタイトル画面とファンメイド版）をもとにタイトルのデザインを再現 ③原作にある START と LOAD を再現 ④START で出撃前の設定ウィンドウ（OFFLINE / ONLINE のタブ）⑤LOAD は上帯「保存」→「ロード」と同じ。
AskUserQuestion の答え: マップ（幅×高さ）= 1v1 5000×10000 / 3v3 8000×14000 / 5v5 12000×18000。
費用の見込み $5〜8（$20 未満）。

## 段階 36: マップサイズ（core 中心 + win の追従）
- `BattleConfig.playersPerTeam` からマップ寸法を導く（SAVE の形式は変えない）。`tuning.h` に `mapWidthFor(players)` / `mapHeightFor(players)`（1→5000×10000、3→8000×14000、5→12000×18000。それ以外は 1v1 と同じ）と、基地 y（高さの 10%/90%）を返す関数を足す。既存の `kMapWidth` などのグローバルは廃止（残骸を残さない）。
- `Battle` に `mapW()` / `mapH()` / `enemyBaseY()` / `allyBaseY()` を持たせる。`sim.cpp`（clampToMap・初期配置・弾の場外判定）、`ai.cpp`（基地 y・幅）を Battle の値で動かす。
- `view.cpp`: カメラのクランプ、`clampToMap`、ミニマップ変換が Battle（またはマップ寸法）を受け取る形にする。tester は新しい形（引数に `Vec2 mapSize` 相当）を先に決めてテストを書く。
- win: カメラ初期位置・WAY の端（app.cpp）、グリッドと枠（render.cpp）を Battle の寸法に。
- テスト更新: 既存テストの 4000×8000 前提を、1v1 の新寸法 5000×10000 に合わせる。新規は 3 段階の寸法・基地 y・初期配置の中央寄せ・クランプ・ミニマップ往復・セーブ往復で寸法が保たれること。CPU 戦（決着テスト）は待ち tick を伸ばす必要があるかも。

## 段階 37: タイトル再現・START/LOAD（win のみ）
- タイトル描画（`screens.cpp` の `drawTitle`）: 黒〜濃紺のグラデーションと、固定シードの星（決まった位置・明るさ）の背景。2 行ロゴ「THE DAY OF / SAGITTARIUS」を青白い発光（ぼかし風に色を重ね描き）の明朝系フォントで。原作の著作権表記や「III」はそのまま写さず、下部に「ファンメイド・非公式」の注記を入れる。
- ボタン: 原作と同じく中央に 1 つの灰青の角丸パネル（オーナードローの描画）に START / LOAD / EXIT の文字。マウスを乗せると明るくなる。ID は kIdStart / kIdLoad / kIdExit（OFFLINE/ONLINE ボタンは廃止）。
- LOAD: 既存の `loadGame`（上帯 保存→ロード と同じ処理）を呼ぶ。確認文はタイトル用に「セーブデータを読み込んで対戦を始めますか？」へ。データが無いときは既存のメッセージ。
- START: 出撃前ダイアログ（`showSetupDialog`）にタブ（SysTabControl32）を足す。OFFLINE ページ = 今の設定内容（人数・チート・AI・配分・出撃ボタン）、ONLINE ページ = 「準備中です」の表示のみ（ページの解釈は後で調整）。タブ切り替えで部品の表示/非表示を切り替え、WM_NOTIFY (TCN_SELCHANGE) で処理。
- 実装は小さめなので、tester は不要（描画・UI は CI のビルドで確認）。core に手を入れないため本体＋implementer 1 回。

## 進め方（role-loop）
1. `docs/plans/23-revision12.md` にこのプランを保存。
2. 段階 36: tester（既存 adf2b4c2f69666cd8 を再開）→ 落ちる確認 → implementer（core + win 追従）→ テスト 0 failures → 差分確認 → commit・push → CI・dev 確認。
3. 段階 37: implementer（win）→ commit・push → CI・dev 確認。
4. DESIGN.md・PLAN.md（段階 36・37）・メモリ更新して push。日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: ①人数ごとのマップの広さ・移動時間・ミニマップ・グリッド ②タイトルの見た目（原作画像との比較）③START のタブ切り替え ④LOAD の動作。

## 留意
- マップが広がると決着が遅くなる（CPU 戦）。実機で速度や寸法を調整（数値は仮）。
- 公式の画像・文言の複製は避け、雰囲気を再現する。
