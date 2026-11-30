# 段階 4: タイトル・出撃準備・設定

全体は `00-overall.md`。旧版動画（メモリ old-version-reference）の画面構成に寄せる。見た目は Windows 標準コントロール（ボタン・ラジオ・コンボボックス・トラックバー・タブ）のまま。

## core の外から見える形
### `src/core/settings.h`（名前空間 `tdos`）
- `enum class Action { PanUp, PanDown, PanLeft, PanRight, Speed0, Speed1, Speed2, Speed3, Speed4, Torpid, NextFleet, CenterFleet, SplitDialog };`  `constexpr int kActionCount = 13;`（この宣言順で 0..12）
- `const char* actionLabel(Action)` : 設定画面に出す日本語名（UTF-8）。順に "視点 上" "視点 下" "視点 左" "視点 右" "速度 0" "速度 1" "速度 2" "速度 3" "速度 4" "TORPID 誘導" "次の艦隊" "艦隊に視点を合わせる" "分隊の設定"
- `struct Settings { int keys[kActionCount]; int masterVolume; int bgmVolume; int seVolume; std::string fleetName; };`
- `Settings defaultSettings()` : keys は Windows の仮想キーコード。PanUp='W'(0x57) PanDown='S'(0x53) PanLeft='A'(0x41) PanRight='D'(0x44)、Speed0..4='0'..'4'(0x30..0x34)、Torpid='T'(0x54)、NextFleet=Tab(0x09)、CenterFleet='C'(0x43)、SplitDialog='V'(0x56)。masterVolume=10, bgmVolume=7, seVolume=8（0..10）、fleetName="第1艦隊"
- `bool rebindKey(Settings&, Action, int vk)` : vk<=0 または vk>255 は false で何も変えない。別の Action がすでに vk を使っていたら、その Action にこの Action の元のキーを渡して入れ替える（キーは常に重複しない）。成功で true
- `Action actionForKey(const Settings&, int vk, bool* found)` : vk に対応する Action。found が非 null なら有無を書く。無い場合の戻り値は Action::PanUp
- `int effectiveVolumePercent(int master, int part)` : 両方を 0..10 に丸めて `master * part`（0..100）
- `std::string clampFleetName(const std::string& utf8)` : 先頭の空白（半角・全角スペース）と末尾の空白は削る（全角スペースは U+3000）、そのあと 16 文字（Unicode のコードポイント単位）を超える分を切る。UTF-8 の途中で切らない。空になったら "第1艦隊"
- `std::string serializeSettings(const Settings&)` : 1 行 1 項目の `key=value` テキスト（改行は '\n'）。項目: `key.<数字0..12>=<vk>`、`volume.master` `volume.bgm` `volume.se`、`fleetName`
- `Settings parseSettings(const std::string& text)` : 上の逆。未知の行・欠けた項目・不正な値（数値でない、範囲外のキー、重複するキー）は既定値のまま。音量は 0..10 に丸める。fleetName は clampFleetName を通す。'\r\n' も許す。キーが重複する場合は、そのファイル由来のキー設定全体を捨てて既定に戻す
- 往復: `parseSettings(serializeSettings(s))` が（clamp 済みの）s と同じになる

### `src/core/setup.h`
- `constexpr int kAiCount = 1;`  `const char* aiName(int index)` : 0 → "旧型 AI"。範囲外は "旧型 AI"
- `struct SetupConfig { int playersChoice = 2; bool nagatoMode = false; int allyAi = 0; int enemyAi = 0; StatusAllocation allocation = {84, 10, 6}; };`  （playersChoice は 0:1v1 / 1:3v3 / 2:5v5。既定は旧版動画に合わせて 5v5）
- `int playersFromChoice(int choice)` : 0→1、1→3、2→5、それ以外→1
- `BattleConfig toBattleConfig(const SetupConfig&)` : playersPerTeam=playersFromChoice、allocation[0]=設定の配分（`isValidAllocation` が偽なら {34,33,33}）、allocation[1]={34,33,33}
- `std::string setupTitle(const SetupConfig&)` : 例 "5v5" 長門モードなら "5v5 長門モード"（"1v1" "3v3" "5v5"）

## Win32 側（`src/win/`。Linux ではテスト不可）
- 画面の状態: タイトル → 出撃準備 → 対戦。対戦中のメニュー ゲーム(G) に「タイトルへ戻る」を足す。メニュー 操作(O) に「設定…」(タイトルでも対戦中でも開ける)
- タイトル: 灰色の画面に大きく「The Day Of Sagittarius」、下に縦並びのボタン OFFLINE / ONLINE / SETTING / EXIT。ONLINE は押すと「準備中です」のメッセージ。OFFLINE → 出撃準備、SETTING → 設定ダイアログ、EXIT → 終了
- 出撃準備: 動画のとおり、グループ枠「出撃準備」の中に 人数(ラジオ 1v1/3v3/5v5)、長門(チェック「長門モード」＋説明文「敵のズルと隠しコマンド」)、味方 AI・敵 AI(コンボボックス、`aiName`)、グループ枠「ステータス」に 速度/防御/攻撃のトラックバー(0〜100)と数値表示、「合計 100」、下に大きな「出撃」ボタン。スライダーを動かしたら `normalizeAllocation` で残りを自動調整して表示を更新。「出撃」で `toBattleConfig` から `Battle` を作り対戦画面へ（段階 3 の起動処理を流用）
- 設定ダイアログ（タブ式: キー配置 / 音量 / その他 / クレジット、下に OK / キャンセル / 適用）:
  - キー配置: 操作の一覧（`actionLabel` と現在のキー名）、「変更」ボタンを押して次に押したキーを `rebindKey` で割り当て、「初期設定に戻す」
  - 音量: マスター / BGM / SE のトラックバー（目盛り 0〜10、右に「n / 10」）、下に「実際の大きさ: BGM x % SE y %（マスター × 各音量）」を `effectiveVolumePercent` で更新（音そのものは未実装でよい）
  - その他: 艦隊名の入力（16 文字まで、`clampFleetName`）、ゲームの説明（短い固定文）
  - クレジット: 作品名と、原作『涼宮ハルヒの暴走』にちなむ非公式ファンメイドの旨（固定文。個人名は書かない）
- 設定の保存: 実行ファイルと同じフォルダの `tdos_settings.txt`（`serializeSettings`）。起動時に読み（無ければ既定）、OK / 適用で書く
- 対戦中のキー操作は、段階 3 で固定していたキー判定を `Settings` の割り当て（`actionForKey`）に置き換える
- 艦隊名は STATUS 枠など表示のどこかで味方 player 1 の艦隊名に使ってよい（必須ではない）
- Win32 の common controls（トラックバー・タブ）を使うので `InitCommonControlsEx` を呼び、CMake で `comctl32` をリンクする

## 受け入れ条件
- Linux: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で全テスト通過
- CI（windows-latest）で `tdos.exe` がビルドでき ctest が通る
- core に Win32 を入れない。新規外部ライブラリなし

## 決めたこと（tester 報告への回答）
- parseSettings: 既定値から始め、有効な項目だけ上書きする。不正な項目（非数値・範囲外・部分的な数値）はその項目だけ既定のまま。最後に keys に重複があれば（ファイル内の重複でも、既定の割り当てとの衝突でも）キー設定全体を既定に戻す
- 音量は 0..10 への切り詰め（四捨五入ではない）
- clampFleetName は 16 文字で切ったあとも末尾の空白を削る。空白は半角スペースと U+3000 のみ
- 空行・`=` だけの行・`=` が無い行・`#` で始まる行は無視。末尾に改行が無くても最後の行を読む。fleetName に '\n' '\r' が入らない（clamp 時に取り除いてよい）
- `setup.h` は `core/rules.h` と `core/sim.h` を include する
