# 07 修正 3（操作性・チートコマンド・終了確認・フルスクリーン継続・自動アップデート）

全体は PLAN.md、詳細な設計は承認済みの修正プラン 3 を参照。段階 14（操作系）と 15（自動アップデート）を順に進める。この文書は core の外から見える形（テスト対象）を書く。

## 段階 14: 操作性・チートコマンド・終了確認・フルスクリーン継続

### core の外から見える形
- `view.h`（namespace tdos）
  - `inline constexpr double kZoomMin = 0.1, kZoomMax = 1.0, kZoomStep = 0.1;`
  - `void zoomCamera(Camera& cam, int steps, Vec2 anchorScreen)`: `zoom` を `steps × kZoomStep` だけ増減し（steps が正で拡大、負で縮小）、結果を 0.1 の倍数に丸めて `[kZoomMin, kZoomMax]` に収める（浮動小数点の誤差で 0.30000000000000004 のような値にしない。`std::lround(z * 10) / 10.0`）。anchorScreen（画面座標）の下にあるワールド座標が、ズーム前後で動かないよう `center` を補正し、最後に `center` をマップ内にクランプ（`centerCamera` と同じ規則）。クランプで動かない範囲（マップ内側）では、ズーム後に `screenToWorld(cam, anchorScreen)` がズーム前の値と一致する（誤差 1e-6 以内）。steps が 0 なら何も変えない。すでに上限・下限なら zoom も center も変えない
  - `int pickEnemyFleet(const Battle& b, int viewerTeam, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0)`: viewerTeam と違う team の生きている艦隊のうち、`b.isVisible(viewerTeam, id)` が真で、screenPos に最も近く radiusPx 以内のものの id。なければ -1。見えない敵・味方は対象外
  - `bool orderTorpidAt(Battle& b, int fleetId, int targetId)`: `b.fireMissile(fleetId, targetId)` が成功すればそれで true。失敗（targetId が不正・死亡・不可視・射程外・弾切れなど）なら `orderTorpid(b, fleetId)`（最寄りの見える敵）の結果を返す。targetId が -1 でも同じ（フォールバックのみ）
- `sim.h`
  - `bool Battle::warpFleet(int fleetId, Vec2 pos)`: id が範囲外または死んでいる艦隊は false（何も変えない）。成功時は座標を `pos` に（x を 0..kMapWidth、y を 0..kMapHeight にクランプ）、移動先もその座標にして（その場で停止）true。他の艦隊・ミサイル・tickCount は変えない。ワープ後に `tick()` しても艦隊は動かない（移動先と一致するため）
  - `void Battle::setEnemyCheat(bool on)`: 敵のチート（`enemyCheat`）を実行中に切り替える。`snapshot().config.enemyCheat` に反映される。on にすると `isVisible(1, 味方の艦隊)` が真になる（従来の enemyCheat と同じ。初期ミサイルは変えない）
- 新規 `src/core/cheat.h/.cpp`（namespace tdos）
  - `class CheatKeyBuffer { public: bool push(char c); void clear(); }`: 文字を 1 つずつ受け、直近 4 文字が（大文字小文字を区別せず）"yuki" になった時点で true を返し、バッファを空にする。それ以外は false。途中で別の文字が来たら、そこまでの並びのうち末尾 4 文字で判定する（"xyyuki" でも "yuki" で true、"yukyi" は false）。`clear()` で履歴を捨てる
  - `enum class CheatCommand { Scan, Warp, Hack, Unknown };` と `CheatCommand parseCheatCommand(const std::string& text)`: 前後の空白（半角スペース・タブ・\r・\n）を除き、大文字小文字を区別せず "scan"/"warp"/"hack" なら対応する値。空や他の文字列（"scan x"、"scanx" など）は Unknown
- `settings.*`
  - 既定キー（Windows VK）を変更: SquadronSettings = R(0x52)、Torpid = E(0x45)、LockMain = C(0x43)。それ以外（W/S/A/D、'1'〜'5'、SquadronLaunch = F、SwitchMain = Q、NextFleet = Tab）は従来どおり。重複なし
  - `serializeSettings` の先頭行は `format=3`。`parseSettings` は `format=3` の行があるときだけキー割り当て（`key.N`）を読む。`format` が 3 以外（1・2・無し）は旧形式扱いでキー割り当てを無視して既定のキー（新配置）にする。音量・艦隊名・`display.fullscreen` は従来どおり、format に関係なく読む。`format=3` のときの検証（範囲外・重複なら既定のキー、など）は従来の `format=2` と同じ。format の行は位置を問わず有効

### Windows 側（テスト対象外。実機確認）
- 終了確認（×・Alt+F4・メニュー終了・EXIT。更新の再起動のときは出さない）
- フルスクリーン継続: 非アクティブ・最小化でも解像度を戻さない（最前面を外して最小化し、復帰で最前面に戻す）。標準ウィンドウへ切り替え・終了のときだけ戻す
- 画面切り替え（タイトル→出撃設定ほか）の描画を整える（`WM_SETREDRAW` と `RedrawWindow`）
- 一時停止（Esc、offline の対戦中のみ。「PAUSE」表示）、左ボタン長押しの移動先追従、ホイールのズーム（×1.0〜×0.1）、敵クリックで攻撃対象を選択（赤い印）、新キー（R 分隊設定・E ミサイル発射・C 視点固定）、yuki のコマンド入力ウィンドウ（scan / warp / hack）

## 段階 15: 自動アップデート

### core の外から見える形（新規 `src/core/update.h/.cpp`、namespace tdos）
- `bool shouldUpdate(const std::string& localBuildId, const std::string& remoteBuildId)`: remote の前後の空白（スペース・タブ・\r・\n）を除いたものが、ちょうど 40 桁の 16 進数（大文字小文字どちらも可）でなければ false。local の前後の空白を除いたものが、空または "dev"（開発ビルド）なら false。それ以外は、大文字小文字を区別せず local と remote が異なるとき true、同じなら false
- `std::string parseSha256File(const std::string& text)`: `sha256sum` 形式 `<64 桁の hex>  win.zip` の最初の語（前後の空白・BOM なしの前提）が 64 桁の 16 進数なら、小文字にして返す（ファイル名や改行コードは問わない。`\r\n` も可）。それ以外（空・桁数違い・16 進以外）は空文字

### Windows 側（実機確認）
- 起動時に dev の `build-id.txt` を取得して確認 → 承諾で `win.zip` と `win.zip.sha256` を取得、SHA256 を照合、展開、exe の入れ替えと再起動。設定の「更新を確認」ボタンから手動でも
- CI は `-DTDOS_BUILD_ID=<コミット SHA>` を渡し、`build-id.txt` を `win.zip` と一緒に公開する
