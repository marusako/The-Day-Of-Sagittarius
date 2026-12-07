# 修正プラン 55（段階 116）

## Context
実機確認のあとの要望。① 艦隊を操縦中だと、画面に艦隊が映っていなくても分かるようにする（MAP 左上のズームサイズの右に「＊」を付ける。ユーザーの回答で、最初の「艦隊数の下に文字」から変更）。② レーザーは Q を今までどおりにして、Shift+Q で ON を固定できるようにする。固定は、敵の旗艦が見えなくなっても OFF にならず、敵が見えたら自動でつなぎ直す。ON 状態で Shift+Q を押しても固定になり、解除は固定でも ON でも Q。

## 変更

### 1. 艦隊を操縦中の「＊」（`src/win/render.cpp`、`drawMap` の左上の情報）
- 選択中が艦隊（旗艦。`isFlagship(sel.index)`）のときだけ、1 行目のズームサイズ（`zoomLabel`）の右に「＊」を白で出す。幅は `GetTextExtentPoint32W` で測って、ズームの文字の右に 4px 空ける。分隊を選んでいるときは出さない（分隊の操作中は画面の分隊の印で分かるため）。
- 味方 CPU の艦隊を操作中も、旗艦を選んでいれば出る。

### 2. レーザーの Shift+Q 固定（`src/win/app.h`・`app.cpp`・`render.cpp`）
- 状態: `laserOn[id]` を 3 値にする（0 = OFF、1 = ON、2 = 固定 ON）。`weaponOn` は 0 以外で ON のまま（`autoFireHuman` などは今までどおり ON として撃つ）。新しく `laserLocked(on, id)`（値が 2）を足す。
- `cannon(app, bool lock)`:
  - 通常（Q、LASER ボタンのクリック）: 対象が全員 ON か固定なら OFF（`stopCannon`）、そうでなければ ON（値 1）。今までと同じ。
  - Shift+（Shift+Q、Shift+クリック）: 対象を固定 ON（値 2）にする。ON 状態でも固定にする（OFF にはしない）。すでに固定でも固定のまま。
- 自動 OFF を固定では効かせない:
  - `autoFireHuman` の「敵の旗艦が見えていて、見えなくなったら OFF」（`laserSeen`）は、値 2 のときは OFF にしない。
  - 戦闘ループの `BeamLost` イベントでの OFF（`app.cpp` の tick 処理）も、値 2 のときは OFF にしない。レーザーは `processBeams` が目標を失うと止まり、`autoFireHuman` が毎 tick つなぎ直すので、敵が見えたら自動で撃ち直す。
- キー: `Action::Cannon` の処理で `GetKeyState(VK_SHIFT)` を見て `cannon(app, shift)` を呼ぶ。LASER ボタンのクリックも同じ（Shift+クリックで固定）。設定の割り当てのキー自体は変えない（Q のまま）。設定画面の説明文を直す。
- 表示: LASER ボタンは ON・固定のどちらも点灯。固定のとき MAP 左上の状態行（視点固定・SCAN・warp と同じ並び）に黄色で「レーザー固定」を出す（操作中の艦隊が固定のとき）。
- 戦闘開始・ロードで全 OFF にする今の初期化はそのまま（値 0）。

## テスト
- 状態の判定は `win` 側（`app.h` の inline）なので、この PC でコンパイルして試せる純粋な関数に切り出す: `core/view.h` に `int toggledLaserState(int current, bool lock)` と `bool laserAutoOffAllowed(int state)` を置き、テストする（`tests/test_revision55.cpp`）。
  - Q: 0 → 1、1 → 0、2 → 0。Shift+Q: 0 → 2、1 → 2、2 → 2。
  - 自動 OFF: 1 は許す、2 は許さない。
- 複数の艦隊（対象が複数）では、`cannon` の「全員 ON なら OFF」の判定を、全員が非 0 のとき OFF に（今までどおり）。固定の混在でも Q で全員 OFF。
- 「＊」の表示・Shift+Q の実際のキー・ボタンは Windows 専用で、この PC では確かめられない。

## 文書
PLAN.md（段階 116）、DESIGN.md、`docs/plans/66-revision55.md`、ヘルプ（`settings_dialog.cpp` のレーザーの説明）、記憶（MEMORY.md の段階数）。

## 検証
g++ で全テスト → commit・push → CI 成功と alpha の更新を確認。画面・キー（＊、Shift+Q、固定中の自動つなぎ直し、Q での解除）は実機確認待ちと伝える。

## リスク
- 「＊」は旗艦を選んでいる間だけ。分隊の操作中は出ない（これで足りなければ相談）。
- Shift+Q はキーボードの配列によっては、Shift を押しながらの文字が別の VK になる場合がある（Q は英字なので VK は変わらない）。
