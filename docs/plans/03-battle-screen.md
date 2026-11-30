# 段階 3: 対戦画面（仮素材）

全体は `00-overall.md`。見た目は図形と文字だけの仮素材。旧版の配置は動画（メモリ old-version-reference）を基準にする。

## 方針
- 画面の「頭脳」は OS 非依存の `src/core/view.h/.cpp` に置き、Linux でテストする。Win32 描画・入力は `src/win/` に薄く書く（Linux では確認できないので CI のビルド成功で確認）
- 文字列は core では UTF-8 の `std::string`。Win32 側で `MultiByteToWideChar(CP_UTF8,…)` により UNICODE へ変換する

## core の外から見える形（`src/core/view.h`、名前空間 `tdos`、`sim.h` を include）
- `struct Camera { Vec2 center; double zoom; int viewW; int viewH; };`  `constexpr double kDefaultZoom = 0.5;`（tuning.h に追加してよい）
- `Vec2 worldToScreen(const Camera&, Vec2 w)` : `(w - center) * zoom + (viewW/2, viewH/2)`
- `Vec2 screenToWorld(const Camera&, Vec2 s)` : 上の逆変換（往復で元に戻る）
- `void centerCamera(Camera&, Vec2 target)` : center を target にし、マップ内（0..kMapWidth, 0..kMapHeight）にクランプ
- `void panCamera(Camera&, double dxPixels, double dyPixels)` : 画面上で (dx,dy) ピクセル分ずらす（center += d / zoom）。結果はマップ内にクランプ
- `int pickFleet(const Battle&, int team, const Camera&, Vec2 screenPos, double radiusPx = 16.0)` : team の生きている艦隊のうち、screenPos に最も近く radiusPx 以内（以下）のものの id。なければ -1
- `Vec2 worldToMinimap(Vec2 w, int mmW, int mmH)` / `Vec2 minimapToWorld(Vec2 m, int mmW, int mmH)` : マップ全体を (0..mmW, 0..mmH) に線形対応（上が y=0、往復で元に戻る。ミニマップ外の値は範囲にクランプ）
- `bool orderTorpid(Battle&, int fleetId)` : `nearestVisibleEnemy` で目標を探し `fireMissile` する。撃てたら true、目標なし・弾切れなどは false
- `int nextFleetId(const Battle&, int team, int currentId)` : team の生きている艦隊を id 順で巡回し、current の次を返す（末尾の次は先頭。current が不正・死亡なら最初の 1 つ。いなければ -1）
- 文字列（UTF-8）:
  - `std::string elapsedText(int seconds)` : "mm:ss"（例 5 → "00:05"、65 → "01:05"、3600 → "60:00"）
  - `std::string fleetName(const Fleet&)` : team0 は index==1 で "味方第{player}艦隊"、index>=2 で "味方第{player}艦隊・分隊{index-1}"。team1 は先頭が "敵"
  - `std::string statusLine(const Fleet&)` : `"{label} {fleetName} / 残り {ships} 隻 / 速度 {speedLevel} / ミサイル 誘導 / 残弾 {missiles}"`（label は `fleetLabel(player,index)`、例 "1-1 味方第1艦隊 / 残り 15000 隻 / 速度 4 / ミサイル 誘導 / 残弾 30"）
  - `std::string conditionRow(const Fleet&)` : `"{label} {ships} 隻"`（旗艦でも "(旗艦)" は付けない。例 "1-2 700 隻"）

## Win32 側（`src/win/`、テスト不可。CMake の `tdos` にソースを足す）
- 起動すると `Battle`（1v1・既定配分）をすぐ開始する（出撃準備画面は段階 4）。タイマー約 33ms で `tick()`、ダブルバッファの GDI 描画
- レイアウト: 左が黒いマップ領域、右に幅 約 320px の列を上から STATUS / CONDITION OF YOUR SIDE / COMMAND / LOCATION の 4 枠（枠線のみ、見出しは中央寄せ白文字、背景は濃紺）
- マップ: 艦隊は丸（味方は青系、選択中は黄色の太線）、索敵円（点線の同心円 2〜3 本）、番号ラベル「1-1」(旗艦は「1-1 (旗艦)」)、下に隻数、移動先は点線＋小円。見えている敵だけ赤で描く。ミサイルは小さな点。左上に白文字 4 行（statusLine / 「分隊 700 隻 × N」/「艦隊 n / 20」/「経過 mm:ss」）
- 右列: STATUS（選択艦隊の名前・SHIPS LEFT 隻/15000・SPEED/DEF/OFF の配分・「大将戦 経過」）、CONDITION（conditionRow を並べ、選択行を黄枠）、COMMAND（SPEED 0〜4 ボタン、現在値を強調、「TORPID 誘導」ボタン）、LOCATION（縦長ミニマップに艦隊の点と画面範囲）
- 操作: 左クリックで自艦隊を選択（`pickFleet`）、右クリックで `setDestination(screenToWorld)`、数字キー 0〜4 で速度、T か TORPID ボタンで `orderTorpid`、Tab で `nextFleetId`、WASD / 矢印で `panCamera`（選択艦隊が動いたら追従したい場合は C キーで `centerCamera`）、ミニマップのクリックで視点移動、右列の CONDITION の行クリックで選択、ボタンクリック
- 分隊: メニュー 操作(O)→「分隊の設定…」で、「隻数」「数」の 2 入力欄＋OK/キャンセルのダイアログ（`DialogBoxIndirectParam` のメモリ上テンプレートか自作ポップアップ）を出し、`splitSquadron(選択id, 隻数, 数)`。失敗したら MessageBox で理由を出す
- 勝敗が決まったら画面中央に「勝利」または「敗北」を出す
- 旧版の `ゲーム(G)` は「終了」を入れる

## 受け入れ条件
- `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で全テスト通過（Linux）
- CI（windows-latest、MSVC）で `tdos.exe` がビルドでき、ctest が通る
- core に Win32 を入れない。新しい外部ライブラリを入れない（GDI / user32 / comctl32 のみ）

## 決めたこと（tester 報告への回答）
- ミニマップのクランプは `minimapToWorld` の入力のみ必須（`worldToMinimap` はクランプしなくてよい）
- 別 team の id を current に渡した `nextFleetId` は「不正扱い」で最初の 1 つ。死んだ艦隊への `orderTorpid` は false
- `elapsedText` は 60 分以上でも分を 2 桁以上でそのまま出す（"60:00"、"125:03" など）
- 敵の `fleetName` は "敵第{player}艦隊" / "敵第{player}艦隊・分隊{index-1}"
- `Camera` と `Fleet` は集成体（メンバー直接代入可）。`kDefaultZoom` は `tuning.h` に置く
