# 修正プラン 10（段階 33〜34: 分隊切り離し・発艦後の操作対象・MISSILE 表記・scan の視界共有・射程の入れ替え）

## Context
修正 9（段階 32）は完了・dev 公開済み。10 回目の依頼は 5 点: ①分隊設定ダイアログを消し、R を「分隊切り離し」（出しても操作対象は艦隊のまま）にする ②発艦（F）は出した分隊が操作対象になるが、移動地点を指定したら親の艦隊に戻す ③ボタン表記 TORPID → MISSILE ④チート scan で敵の視界を味方の視界として扱う（見える・狙える）⑤レーザーとミサイルの射程の入れ替え。
段階 33 = core（tester → implementer → テスト）、段階 34 = win（implementer。CI のビルドで確認）。各段階で push → CI → dev 確認。費用は $3〜5 の見込み。

## 段階 33: core（`src/core`、`tests/`）
- **射程の入れ替え**（`tuning.h`）: `kShellRange` 500 → 900（直径 9 マス）、`kMissileRange` 900 → 500（直径 5 マス）。火力・弾速・CT・弾数は据え置き。`kMissileMaxTravel`（560、誘導が弱まった弾のみ）は射程 500 より長いので据え置き。関係テスト（`tests/test_weapons.cpp` の「レーザー射程＜ミサイル射程」など）は新しい射程の関係に更新。コメントの直径も直す。
- **scan 用の視界共有**: `Battle` に実行時の旗 `setScanCheat(bool)` / `scanCheat()` を足す（`config_` やセーブには入れない。セーブ・ロード・再スタートで false に戻る。win が `app.scan` に合わせて毎回設定する）。`isVisible(viewerTeam, id)` は、旗が true で viewerTeam が人間側（team 0）のとき、敵（team 1）の生きている各艦隊・分隊の視界半径（`searchRadiusFor(f.speedLevel)`）内にいる敵も「見える」と返す（味方の視界に敵の視界を足す）。ミサイル・レーザーの発射条件・`lost` 判定・`nearestVisibleEnemy` など `isVisible` を使う所すべてに反映される。旗が false のときは今まで通り。
- **キー名の変更**（`settings.h/.cpp`）: `Action::SquadronSettings` を `Action::SquadronDetach`（名前だけ。番号 10 とキー R、保存形式 `key.10` は据え置き）に改名し、ラベルを「分隊切り離し」にする。`tests/test_settings.cpp` の参照名を追従。
- テスト更新の見込み: 射程 500/900 前提の `test_weapons.cpp`・`test_revision8.cpp`・`test_events.cpp` などの距離、AI テスト（`ai.cpp` は定数名参照のみで変更なし）、`test_settings.cpp`。新規は scan 旗のテスト（旗オン／オフの `isVisible`、敵視界内の敵を撃てる、セーブ・ロードで旗が残らない）。

## 段階 34: win（`src/win`のみ）
- **分隊設定の消去**: `showSquadronDialog`（`dialogs.cpp`）・`squadronSettings`・`app.squadronCount`（既存の保存先があれば整理）を削除。設定ダイアログの説明文も直す。
- **R = 分隊切り離し**（`Action::SquadronDetach`）: 選択中艦隊の親（`parentFleetId`）から、1 個の分隊を出す（`splitSquadron(parentId, 1)`。失敗は `splitFailureReason` の通知）。操作対象は変えない（艦隊のまま）。押すたびに 1 個ずつ。CHANGE ボタンは同じ動き（切り離し）にして、表記は「DETACH」にする。
- **F = 発艦（`squadronLaunch`）**: 今まで通り 1 個出して操作対象をその分隊にする。その分隊の id を `app.launchedSquadId` に覚える。
  - 戻す条件: 発艦直後の分隊を操作中に、マップの左クリック移動・ミニマップ・右クリック移動（`orderMove`）で移動地点を指定したら、命令を出したあと操作対象を親の艦隊へ戻す（`selectFleet(parent)`。このとき `launchedSquadId` を空に）。WAY 矢印・集合・数字キーでは戻さない。
  - 別の艦隊・分隊を手で選んだとき、対戦の開始・ロード・リスタートのときは `launchedSquadId` を空にする（戻らない）。
- **MISSILE 表記**: ボタンの文字「TORPID」→「MISSILE」（`render.cpp`）。変数名・レイアウトの `torpidButton` などは変えない（見た目だけ）。ラベル・説明文（設定ダイアログ、`core/settings.cpp` のキー名「TORPID 誘導」）も「ミサイル」に直す（core 側は段階 33 に含める）。
- **scan**: `app.scan` が変わるたびに `battle.setScanCheat(app.scan)` を呼ぶ（チートコマンドでの切り替え、ロード・リスタート・対戦開始のあとにも再設定）。描画は、視界の明るい領域（`render.cpp` の `sight` 領域）に敵の視界円の和集合も加える。敵の視界円の赤い輪郭は今まで通り。MAP 上で敵が見える・クリックで狙えるのは core の `isVisible` に任せる。
- 射程円（ミサイル 500・レーザー 900）は定数から描いているので、描画側の変更は不要（`drawFleet`）。

## 進め方（role-loop）
1. `docs/plans/21-revision10.md` にこのプランを書く。
2. tester に core のテストを依頼 → 落ちることを確認（受け入れ条件のあいまいな点・前提の報告を読む）。
3. implementer（core）→ テスト実行（0 failures）→ 差分確認（個人情報・テストが変わっていないか）→ commit・push → CI・dev 確認（段階 33）。
4. implementer（win、`src/win` のみ）→ 差分確認 → commit・push → CI・dev の `build-id.txt` 確認（段階 34）。
5. DESIGN.md・PLAN.md（段階 33〜34）・メモリ更新して push。最後に日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で 0 failures。win は CI（MSVC）のビルド成功。
- 実機: ①R で分隊が出るが操作対象は艦隊のまま、分隊設定の画面が出ない ②F で出た分隊が選ばれ、移動地点を指定したら親の艦隊に戻る（WAY・集合では戻らない）③ボタンが MISSILE ④scan 中、敵の視界円の内側が明るくなり、その中の敵をクリック・射撃できる（scan を切ると元に戻る）⑤射程円の大きさが レーザー 9 マス・ミサイル 5 マス。

## 留意
- レーザーは視界（300〜400）より遠くまで届くが、撃てるのは見えている敵だけ。scan 中は敵の視界の中の敵を遠くから撃てる。
- 分隊を出す数は固定で 1 個（数の指定は廃止）。多く出したいときは押す回数で調整する。
