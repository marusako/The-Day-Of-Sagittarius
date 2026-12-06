# 修正プラン 49（段階 107）

## Context
ユーザーの要望（実機の確認のあと）:
1. 分隊の直径サイズを半分にしたい（確認済み: MAP の描画だけ。当たり判定は変えない）。
2. STATUS 画面内の文字サイズと配置を、添付画像（原作の STATUS 枠）を参照して再配置する。
3. 今の拡大 ×1.75 を新しい ×1 にして、段階（公差）も調整する（確認済み: ×0.25〜×1.5、0.25 刻み）。
4. 右クリックでの視点移動（MAP の右ドラッグ）を廃止する。

## 変更
### 1. 分隊の描画サイズ（`src/win/render.cpp`）
- `kSquadIconWorldRadius` を 12 → 6（描画半径＝直径の半分）。拡大 ×1.75 で大きく見える分を抑える。`kMinIconRadius`（2px）はそのまま。当たり判定（`kSquadRadius`）・クリックで選ぶ範囲（`pickFleet` の 16px）は変えない。

### 2. 拡大の段階（`src/core/tuning.h`）
- 新しい ×1 の `kDefaultZoom` = 今の ×1 の 1.75 倍 = `3.5 × kMapViewWidth / mapWidthFor(1)`（≈ 0.5036 px/ワールド）。1 マス（200）≈ 100px。
- `kZoomStep` = `kDefaultZoom / 4`（0.25 刻み）、`kZoomMin` = `kZoomStep`（×0.25。1v1 のマップ幅が全部入る）、`kZoomMax` = `6 × kZoomStep`（×1.5）。`zoomLabel`（`core/view.cpp`）は 0.25 刻みなので、そのまま「×0.25」〜「×1.5」と出る。
- 起動時・対戦開始時の倍率は `kDefaultZoom`（`app.cpp`）。

### 3. STATUS の文字サイズと配置（`src/win/render.cpp` の `drawStatus`、`src/win/app.cpp` のフォント）
添付画像を計測（枠の本体の幅 = 1.0、高さ = 1.0）して、MAP の右列（幅 272）の本体（幅 264）に写す。
| 項目 | 画像での位置 | 実装 |
|---|---|---|
| 帯の軍隊名・艦隊名 | 軍隊名は左端 0.05、艦隊名は 0.52 | `put` の左端を 0.05・0.52 に |
| 「STATUS」（黄色） | 本体の上端から高さの 0.11、大きい太字 | `statusFont` を 16 → 18（太字） |
| 1 行目 SHIPS LEFT | ラベル 0.05、現在値は右端 0.56、「/」は 0.66、最大値は右端 0.90 | 値の右端を 0.56、「/」の中央を 0.66、最大値の右端を 0.90 に |
| 2 行目 | SPEED ラベル 0.05・値はラベルの右 0.22 から。DEFENSIVE POWER ラベル 0.49・値は右端 0.97 | ラベルと値を別々に置く（今は 1 つの文字列） |
| 3 行目 | OFFENSIVE POWER ラベル 0.05・値は 0.49（DEFENSIVE のラベルと同じ x） | 同上 |
| 行の位置（本体の上端から） | STATUS 0.11、行は 0.39・0.60・0.85 | 行の高さ 18、STATUS の中心を本体の上端 + 9、行の上端を +32・+50・+71 前後 |
- 文字（ラベル・値）の大きさは、ラベル幅（OFFENSIVE POWER が本体幅の約 0.39 = 103px）から、いまの `panelFont`（13px 太字）より小さい 12px 太字の `statusTextFont` を足して使う（13 では 127px 前後になり、値の列とぶつかる）。画面の写真と細部は合わないので、実機で見て直す。
- `statusH`（108）は変えない。

### 4. MAP の右ドラッグでの視点移動を廃止（`src/win/app.cpp` ほか）
- `WM_RBUTTONDOWN` の MAP 上の分岐（つかみ開始）、`WM_MOUSEMOVE` の `panning` 処理、`WM_RBUTTONUP` の解除、`App::panPress`・`panning`・`grabWorld`、`movedFromPress` の不要な部分を削除。CONDITION の右クリック（グループへの追加・解除）は残す。
- 視点移動は WASD・矢印・WAY・C（固定）・ミニマップのクリックで続けられる。
- `settings_dialog.cpp` の説明（「右ドラッグ=視点移動」「右ドラッグで動かします」）と DESIGN.md を直す。

## テスト（先に書く）
- `tests/test_revision49.cpp`: `kDefaultZoom` ≈ 今の ×1 の 1.75 倍、`kZoomStep` = `kDefaultZoom / 4`、最小 ×0.25・最大 ×1.5、`zoomLabel` が「×1.0」「×0.25」「×1.5」を返す、`zoomCamera` が最小・最大で止まる、`kDefaultZoom` から 1 ノッチで ×1.25 になる。
- 既存の拡大のテスト（`test_revision28.cpp`・`test_view.cpp` の `zoom_constants` など）は新しい仕様に直す。描画・イベント・STATUS の配置は win なので、この PC では確かめられない。

## 文書
PLAN.md（段階 107）、DESIGN.md（STATUS の配置、拡大、右ドラッグ廃止）、`docs/plans/60-revision49.md`、記憶。

## 検証
g++ で全テスト（終了コードで判定）→ commit・push → CI 成功（win のコンパイルを CI で確認）と alpha の build-id を確認。画面・操作は実機確認待ちと伝える。

## リスク
- STATUS の文字の大きさ・位置は、写真の計測値からの推定。実機で見て 1〜2 回の調整が要るかもしれない。
- 拡大 ×1 が大きくなるので、艦隊・分隊の見え方と視界円の大きさが変わる（意図した変更）。
