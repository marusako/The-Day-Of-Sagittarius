# 修正プラン 28（段階 54: ズーム・上帯・COMMAND の幅・説明・視点移動・CPU の初動）

## Context
段階 53 の実機の感想（6 点）。ユーザーの回答:
- 枠の基準は、見出しとボタンの両方。
- ズームは 0.25 刻みの 5 段。
- 初動は、敵の旗艦を初めて見つけるまで。

## 1. ズーム ×0.5〜×1.5（core、テストあり）
- MAP の描画幅は `computeLayout(800, 600)` で 518px（右列 272、枠 10。右列の幅は今回変えない）。core に `kMapViewWidth = 518` を置く（`src/core/view.h`。win の `lay.map` の幅と同じだと、コメントに書く）。
- `src/core/tuning.h` の値を次にする。
  - `kZoomMin = kMapViewWidth / mapWidthFor(1)`（= 0.1036。表示 ×0.5。1v1 の横が全部入る）
  - `kZoomStep = kZoomMin / 2`（表示 0.25 ぶん）
  - `kZoomMax = 3 * kZoomMin`（表示 ×1.5）
  - `kDefaultZoom = 2 * kZoomMin`（表示 ×1.0）
- `zoomLabel`: 表示の倍率を 0.25 刻みで出す。`×0.5` `×0.75` `×1.0` `×1.25` `×1.5`（小数第 2 位が 0 なら 1 桁で出す）。
- `zoomCamera` の刻み計算はいまのまま（`round(zoom / kZoomStep)` の段で、2〜6 段）。
- ズームの古いテスト（`tests/test_view.cpp`、`tests/test_revision24.cpp` の ×0.5〜×5 前提の部分）は、新しい値に直す。

## 2. CPU の初動は前進だけ（core、テストあり）
- 原理 ⑧ として足す: 艦隊も分隊も、基本は前進して索敵し、後退しない（初動）。
- 「初動」は、そのチームが敵の旗艦を一度も見つけていない間。`TeamMemory` に「見つけたことがある」を持ち、`observe` で立てる。一度立ったら戻らない。
- 初動の間は、CPU が出す行き先（旗艦・攻撃用・陣形用・⑥の怪しい地点・巡回の中継点・自陣への巡回を含む）の y を、その艦隊のいまの y より後ろにしない。前は team 0 が −y、team 1 が +y。x はそのまま。
- `ordered`（人間が指示中）の艦隊には、いまと同じく命令を出さない。
- テストで確かめる性質:
  - 初動の間、何回判断しても、team 0・1 の CPU のどの艦隊の行き先も、判断したときの位置より後ろにない（Lv1〜4、1v1・3v3）。
  - 敵の旗艦を見つけたあとは、旗艦の後ろに敵の旗艦を置くと、旗艦の行き先が後ろ（敵の旗艦の方）になる（初動が終わっていること）。
  - 既存の `rev26_` のテストがそのまま通る（必要なら、初動の前提に合わせて tester が直す）。

## 3. フルスクリーンの上帯を白に（`src/win/topbar.cpp`）
- 背景は白 `RGB(255,255,255)`、文字は黒 `RGB(0,0,0)`、選んでいる項目は薄い青 `RGB(204,228,247)`（Windows のメニューに近い色）。

## 4. COMMAND を狭め、ミニマップにぴったり合わせる（`src/win/layout.*`、`app.cpp`）
- 文字の幅は、実際のフォント（`panelFont`）で測る。フォントを作った直後に、App が次を測って、レイアウトに渡す。
  - 見出しに要る幅 = 左の絵の 22px + 見出しの最長の文字（ATTACK・SCOUT・MOVE）の幅 + 右端の 2px
  - ボタンに要る幅 = 左右の空き（11px ずつ）+ ボタンの最長の文字（LASER・MISSILE・DEPLOY・DETACH）の幅 + 右下の切り欠き分
  - COMMAND の中身の幅は、この 2 つの大きい方にする。
- `computeLayout(vpW, vpH, commandInnerW)` のように、中身の幅を引数で受ける。既定は測る前の仮の値。
- COMMAND の幅 = 中身の幅 + 左右の余白 12。LOCATION の幅 = 右列 272 − COMMAND の幅。ミニマップの幅 = LOCATION の幅 − 16、高さ = 幅 × 2。
- COMMAND と LOCATION の高さ = ミニマップの高さ + 30（見出しと余白）。CONDITION の高さ = 600 − STATUS の 104 − その高さ。
- COMMAND の部品が入る高さ（約 280）を下回るときや、CONDITION が 60 を下回るときは、ミニマップを小さくして合わせる。
- `computeLayout` を呼んでいるところ（`app.cpp` の数か所と `syncCamera`）は、すべて測った値を渡す。

## 5. ゲームの説明（`src/win/settings_dialog.cpp` の `kGameDescription`）
- 本体が Web で原作の「射手座の日」を調べ、根拠を確かめてから書く。原作の文は写さず、自分の言葉でまとめる。
- 次の 2 部に分ける。
  - ①世界観: 作中で、コンピュータ研究部と SOS団が宇宙の艦隊戦ゲームで対戦する話であることなど。
  - ②システムと用語: 艦隊（旗艦）・分隊・索敵（視界）・レーザー・ミサイル・ロックオン・速度・勝ち負けと、いまの操作の説明。

## 6. 視点移動のカクつき（`src/win/app.cpp`）
- 起動時に `timeBeginPeriod(1)`、終了時に `timeEndPeriod(1)` を呼び、タイマーを細かく正確にする（winmm。管理者権限は要らない）。
- `panByInput` で視点を動かしたら、`InvalidateRect` に続けて `UpdateWindow` を呼び、すぐに描く。
- 視点の中心を、画面のピクセルにそろえる（`center × zoom` を整数に丸める）。マス目と艦隊の 1px のぶれを防ぐ。core の `panCamera` は変えず、win で丸める。
- CMake のリンク先に winmm を足す（すでにあれば足さない）。

## 進め方（role-loop）
1. このプランを `docs/plans/39-revision28.md` に保存する。
2. tester（core）: 1 と 2 のテストを `tests/test_revision28.cpp` に書く。古いズームのテストを新しい値に直す。落ちることを確かめる。
3. implementer: core（`tuning.h`、`view.*`、`ai.*`）→ win（3・4・6）。説明の文（5）は本体が調べて書く。
4. 本体の仕事
   - テストが 0 failures か確かめ、差分（個人情報・テストの書き換え）を見る。
   - commit・push → CI → dev の一致を確かめる。
   - `docs/cpu-principles.md`（⑧と変更履歴）、DESIGN、PLAN、メモを更新し、報告する。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で 0 failures。
- スクラッチパッドで CPU どうしを数試合回し、初動で下がらないことと、決着がつくことを見る。
- 実機:
  - ×0.5 で 1v1 の横が全部入る。
  - 上帯が白い。
  - COMMAND の文字が枠にぴったり入り、ミニマップが LOCATION をぴったり埋める。
  - 説明の内容。
  - 視点移動がなめらか。

## 留意
- 費用の見込みは $6〜10。

## 外から見える形（テスト用の補足）
- `kMapViewWidth`（518）と `kZoomMin/Step/Max`・`kDefaultZoom` は、`core/view.h` をインクルードすれば使える（定義の場所は `tuning.h` でもよい）。
- `AiRunner` の公開の形（`core/ai.h`）は変えない。初動かどうかは、行き先の変化でだけ確かめる。
- テストのコマンド: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp -o <一時ファイル> && <一時ファイル>`

## テスト作成後の決めごと
- 初動の間の「後ろにしない」は、判断の直後に `ordered` でない CPU の艦隊が持つ行き先すべてが対象（前の判断から残った行き先も直す）。
- 3v3 などは、敵の旗艦をどれか 1 隻見つければ、そのチームの初動が終わる。
