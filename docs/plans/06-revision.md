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

## 段階 8 以降
段階の着手時にここへ追記する。
