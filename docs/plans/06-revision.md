# 06 修正（名称・メニュー・操作・比率・セーブ）

全体の方針は PLAN.md を参照。段階 7〜11 を順に進める。この文書は段階ごとに、core の外から見える形（テスト対象）を足していく。

## 段階 7: 名称・タイトル・メニュー・出撃前設定・バージョン

### core の外から見える形
- `aiName(int)`（src/core/setup.h）: どんな引数でも `"CPU"` を返す（旧 "旧型 AI"）
- `setupTitle(const SetupConfig&)`: チートが ON のとき末尾に `" チート"` を付ける（例 `"5v5 チート"`、`"1v1 チート"`）。OFF のときは `"3v3"` のまま
- 新規ヘッダ `src/core/version.h`（名前空間 tdos）:
  - `inline constexpr const char* kVersionString`: `"MAJOR.MINOR.PATCH"` 形式（数字 3 つを `.` でつなぐ）。初期値 `"0.2.0"`
  - `inline constexpr const char* kReleasesUrl`: `"https://"` で始まる文字列
  - `inline constexpr const char* kGameTitle`: `"The Day of Sagittarius"`

### Windows 側（テスト対象外。実機確認）
- タイトル: OFFLINE / ONLINE / EXIT
- メニュー: メニュー[タイトル, 終了] 設定[キー配置, 音量, その他, クレジット] ウィンドウ[ディスプレイ設定（段階 9 で中身）] 保存[セーブ, ロード（段階 10 で中身）] ヘルプ[バージョン情報]
- 出撃前設定: 編成 / チート ON・OFF / 味方CPU・敵CPU / ステータス（攻撃・防御・速度の順）と合計
- 戦闘外の右クリック＝画面を一つ戻る

## 段階 8: 操作系（キー・視点・速度効果）

### core の外から見える形
- `Action`（src/core/settings.h）を次の 15 個に再定義。この順が `keys[]` の添字:
  `PanUp, PanDown, PanLeft, PanRight, Speed0, Speed1, Speed2, Speed3, Speed4, SquadronLaunch, SquadronSettings, SwitchMain, LockMain, Torpid, NextFleet`。`kActionCount = 15`。旧 `CenterFleet`・`SplitDialog` は廃止
- 既定キー（Windows VK）: W(0x57) S(0x53) A(0x41) D(0x44)、速度 0〜4 = '1'〜'5'(0x31〜0x35)、SquadronLaunch = F(0x46)、SquadronSettings = E(0x45)、SwitchMain = Q(0x51)、LockMain = R(0x52)、Torpid = T(0x54)、NextFleet = Tab(0x09)
- `actionLabel`: 視点 上/視点 下/視点 左/視点 右/速度 0〜速度 4（従来どおり）、SquadronLaunch=`分隊発進`、SquadronSettings=`分隊設定`、SwitchMain=`主艦隊/分艦隊 切替`、LockMain=`視点を主艦隊に固定`、Torpid=`TORPID 誘導`、NextFleet=`次の艦隊`
- `serializeSettings` は先頭行に `format=2` を出す。`parseSettings` は `format=2` の行が無い（旧形式）設定ではキー割り当て（`key.N`）を無視して既定のキーにする。音量・艦隊名は従来どおり読む。`format=2` があるときは従来どおり（範囲外・重複なら既定のキー、など。キーの添字は 0〜14 が有効）
- `src/core/tuning.h`: `constexpr double kSearchSlowBonusPerLevel = 0.1;`
- `double searchRadiusFor(int speedLevel)`（sim.h）: レベルを 0..4 に丸め、`kSearchRadius * (1.0 + kSearchSlowBonusPerLevel * (4 - level))`。速度 4 で 300、0 で 420
- `Battle::isVisible`: 敵が見えるかは、見る側の各艦隊が自分の `speedLevel` の `searchRadiusFor` 以内にいるかで決める（以内=距離 ≤ 半径）。自分の team・チートの敵の全見えは従来どおり。`setSpeed` を変えれば視界が変わる
- view.h に追加:
  - `Vec2 panDirection(bool up, bool down, bool left, bool right)`: 画面の向き（上は y が負、左は x が負）。上下・左右が同時に押されたら、その軸は 0。斜めは長さ 1 に正規化。何も押されなければ (0,0)
  - `int toggleMainSquadron(const Battle&, int team, int player, int currentId, int lastSquadronId)`: currentId がその player の旗艦（index 1）で生きているとき → lastSquadronId がその player の生きている旗艦以外ならそれ、でなければ index が最小の生きている旗艦以外、無ければ currentId。それ以外のとき → その player の旗艦が生きていれば旗艦の id、死んでいれば currentId
  - `void followFlagship(Camera&, const Battle&, int team, int player)`: 旗艦が生きていれば `centerCamera` でその位置へ。死んでいれば何もしない
  - `std::string splitFailureReason(const Battle&, int fleetId, int shipsEach, int count)`: `Battle::splitSquadron` が成功する条件なら空文字、失敗するなら空でない説明（日本語）。同じ状態で両者は常に一致する（成功すれば空、失敗なら非空）。副作用なし

- 決め事: `format=2` の行は位置を問わず有効（キー行より後ろでもよい）。`format` が 2 以外（1・3 など）は旧形式扱い。toggleMainSquadron の last が他 player・他 team の艦隊なら使わず最小 index にフォールバック。searchRadiusFor は範囲外を 0..4 に丸める

### Windows 側（実機確認）
左クリック=選択/移動（右クリックの戦闘中の移動は廃止）、毎 tick のキー状態による等速の視点移動、F/E/Q/R、索敵円の半径、設定ダイアログのマウス操作の灰色行

## 段階 9 以降
段階の着手時にここへ追記する。
