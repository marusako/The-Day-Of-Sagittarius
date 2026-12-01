# 修正プラン 13（段階 38: レーザーを線方式に・ミサイルボタンの無効表示 / 画面案の提示）

## Context
13 回目の依頼: ①今の画面の雰囲気は良いが、デザインと漢字の見た目を平成初期の古い感じにしたい。複数の画面案を出してほしい ②ミサイルのクールタイム中は COMMAND 画面の MISSILE ボタンを、押せないと一目で分かるようにしたい ③レーザーの弾速を上げるか、原作の仕組みに寄せるか決めたい。原作のレーザーは弾を撃たず、射程内に敵が入ると自艦と敵を線で結び、敵の HP を減らし続ける。
AskUserQuestion の答え: レーザーは「線方式（原作寄り）で、火力は今のレーザーに合わせる」。
費用の見込み $4〜6（$20 未満）。①は実装でなく案の提示だけ（選んでもらってから別段階で実装）。

## 段階 38 core（tester → implementer）: レーザーを線方式に
- 仕組み: 艦隊が `beamTarget`（狙っている敵の id、なければ -1）を持つ。毎 tick、`beamTarget` が有効（自艦と敵が生きている・敵が見えている・距離 ≤ `kLaserRange` 900）なら、`kCannonIntervalTicks`（8 tick）ごとに 1 回、`laserDamage(攻撃, 防御)`（今の `shellDamage` と同じ式・同じ値）で敵の隻数を減らす。条件を外れたら `beamTarget` を -1 にする。火力は弾方式のときと同じ（8 tick に 1 回、当たり外れなし）。
- API（外から見える形）:
  - `bool Battle::fireCannon(int fleetId, int targetId)` は今の呼び名のまま。成功条件も今まで通り（旗艦のみ・敵・見えている・射程内・`cannonCooldown == 0`）。成功したら `beamTarget = targetId` にして、その場で 1 回ダメージを与え、`cannonCooldown = kCannonIntervalTicks`、`CannonFired` イベントを出す。
  - 線がつながっている間は、`tick()` が cooldown 0 になるたびに自動でダメージ（毎回 `Hit`/`Destroyed` を記録）。`autoFireFor` / CPU の `tryFireCannon` は今まで通り呼べる（呼ばれなくても線は続く）。
  - `void Battle::stopCannon(int fleetId)`: 線を切る（`beamTarget = -1`）。
  - `Fleet::beamTarget`（int、既定 -1）を公開。
- 廃止: `Shell`・`shells()`・`moveShells`・`kShellSpeed`・`kShellHitRadius`・弾の慣性（`vel`、SAVE 6 の shell 行）。`kShellRange`→`kLaserRange`（900）、`kShellBaseDamage`→`kLaserBaseDamage`（100）、`shellDamage`→`laserDamage` に改名（残骸を残さない）。ミサイル関連は変えない。
- SAVE 7: shell 行をやめ、艦隊の行に `beamTarget` を足す。SAVE 6 以前は拒否（既存の「旧形式のセーブデータです」）。スナップショットの検証（`beamTarget` が -1 か有効な id）も追加。
- テスト: 既存の弾前提のテスト（`test_cannon`・`test_weapons`・`test_shell_inertia`・`test_events`・`test_ai_cannon`・`test_save` ほか）を線方式に書き換え。新規は、射程内で線がつながる・8 tick ごとに同じ量のダメージ・射程外/不可視/死亡で切れる・`stopCannon`・移動しても当たり外れがない・セーブ往復で `beamTarget` が残る・CPU が線で敵を倒せる（決着テストの時間が大きく変わらないこと）。`test_shell_inertia` は廃止。

## 段階 38 win（implementer、本体が差分確認）
- 描画（`render.cpp` `drawMap`）: 弾の黄色い線分をやめ、`beamTarget` がある艦隊から敵艦隊へ線を引く（味方は黄、敵は赤、太さ 2）。見えない敵への線は描かない（味方の視界に入っていないとき）。
- `app.cpp`: レーザー OFF に切り替えたら `stopCannon` を呼ぶ（`cannon()`）。`autoFireHuman` はそのまま。
- ミサイルボタン: `drawAngledButton` に「無効」状態（`enabled=false`）を足す。操作対象（分隊操作中は親艦隊）の `missileCooldown > 0` の間は、文字を暗い灰色にし、ボタン面も沈ませて凸の立体感を消す。押しても反応せず（`pressedButton` にもしない）、効果音も鳴らさない。cooldown が 0 に戻れば通常表示。
- 設定ダイアログや説明文に「弾」の言及があれば直す。

## 画面案の提示（実装しない。Artifact に HTML で複数案）
- 平成初期（1989〜95 年ごろ）の PC ゲーム画面の雰囲気で、タイトル・出撃前ダイアログ・戦闘画面の右列の一部を 1 ページに並べた案を 4 つ作り、見比べてもらう。
  - 案 A「PC-98 風」: 黒地、シアン・マゼンタ・黄の 16 色、太い 2 重枠、ドット風ゴシック体。見出しは「出撃準備」「艦隊」「戦況」「索敵」「射程」など漢字の簡潔な語。
  - 案 B「Windows 3.1 風」: 灰色の立体（ベベル）ウィンドウ、青いタイトルバー、「ファイル」「ヘルプ」風メニュー、MS ゴシック。
  - 案 C「OVA・パッケージ風」: 濃紺に金縁、明朝の縦長ロゴと筆致の漢字、赤の差し色（ロゴ「射手座の日」風）。
  - 案 D「軍用端末風」: 緑の単色蛍光表示、走査線、四角いカナ・漢字混じり表記。
- 実際の Windows（GDI）で再現できる範囲（MS ゴシック・MS 明朝・単色塗り・枠線）で作る。選んでもらえたら、次の段階（39）で実装する。

## 進め方（role-loop）
1. `docs/plans/24-revision13.md` にこのプランを保存。
2. tester（既存 adf2b4c2f69666cd8 を再開）→ 落ちる確認 → implementer（core + win）→ テスト 0 failures → 差分確認（個人情報・テスト未変更）→ commit・push → CI・dev 確認。
3. Artifact の画面案を作って URL を渡す。
4. DESIGN.md・PLAN.md（段階 38）・メモリ更新して push。日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: ①レーザー ON で射程内に入ると線が敵へつながり、HP が減り続ける。離れる・OFF で切れる ②動く敵にも外れない ③MISSILE ボタンが cooldown 中は暗く押せず、戻ると押せる ④セーブ→ロードで線が続く。

## 留意
- 弾が無くなるので、動く敵への「外れ」がなくなりレーザーが当てやすくなる。釣り合いは実機で調整（`kCannonIntervalTicks`・`kLaserBaseDamage`）。
- 慣性は線方式では意味がなくなるため廃止（前回の依頼を置き換える）。
