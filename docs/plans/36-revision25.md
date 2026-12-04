# 修正プラン 25（段階 51: 右列の画面・名前・クレジット）

## Context
24 回目の依頼を 3 段階に分けたうちの 2 つ目。段階 50（不具合と操作）は実装・push 済みで CI 待ち。
段階 51 では、右列の STATUS / CONDITION OF YOUR SIDE / COMMAND を原作に寄せ、軍隊名・艦隊名の設定とクレジットを足す。
COMMAND は原作の写真（メモ original-battle-screen.md）＋ユーザーの補足 ①〜④ を基準にする。配色は今のまま。

## 変更
### 1. COMMAND 画面の作り直し（win の render.cpp / layout.cpp）
- ① 大見出し ATTACK / SCOUT / MOVE: 写真どおり。幅いっぱいの赤い縁取りの枠、左に赤い矢じり形の旗アイコン、斜めの区切り線「／」、右寄せの黄色い太字（今の `drawSectionHeader` を差し替え）。
- ② LASER・MISSILE・DEPLOY・DETACH の札: 大見出しより狭く中央寄り、**右下の角を 45° に切り落とした先端**の形（今の `drawAngledButton` は右上を切っている → 右下に）。点灯・押下・無効の表し方は今のまま。
- ③ SPEED の 0〜4: **先端が下を向いたホームベース形（五角形）** を隙間なく横に 5 つ（今の `drawRoundKey` の丸を差し替え）。現在の速度の点灯は今の黄色のまま。
- ④ WAY の矢印: 4 つとも**ホームベース形で、先端を十字の中心に向ける**。十字全体は**縦につぶした比率（高さ < 幅）**。中央は空き（写真の ×）。押している間の点灯は今のまま。SPEED・WAY の小見出しは赤い右向き三角＋白い太字。
- 当たり判定の矩形（`Layout` の各 RECT）は形に合わせて置き直し、クリック範囲は各図形の外接矩形。

### 2. STATUS（操作中の艦隊）
- 見出し帯の右に「軍隊名 艦隊名」（今の固定「SOS団宇宙軍」を設定の軍隊名に）。
- 中身は原作どおり SHIPS LEFT（残り/15000）・SPEED・DEFENSIVE POWER・OFFENSIVE POWER。分隊の操作中は親の艦隊の値。

### 3. CONDITION OF YOUR SIDE
- 操作していない自軍の艦隊（旗艦のみ）の名前と隻数。フォントは**ちょうど 4 行が枠に収まる大きさ**に（枠の高さから計算）。
- 1v1（自軍に他の艦隊がない）ときは、ロックオン中の敵（`lockIds`、旗艦を先）の名前と隻数を最大 4 行。
- **分隊は出さない**（原作どおり）。分隊のまとめ選択は右ドラッグの四角選択で行う。CONDITION の右クリックでのグループ追加は艦隊だけになる。

### 4. 軍隊名・艦隊名の設定（core settings + 設定ダイアログ「その他」）
- `Settings::armyName` を追加。**既定は空欄**（空欄なら STATUS は艦隊名だけ）。保存キー `armyName=`。
- 艦隊名・軍隊名とも上限 **10 文字**（今の `kMaxNameChars`=16 を 10 に）。core に `clampArmyName`（空欄を許す）を足してテスト。

### 5. クレジットを増やす（settings_dialog.cpp のクレジット頁）
- 原作表記（作品名・作者・出版社・アニメ。**事実は Web で確かめてから書く**）、非公式ファンメイドの断り、制作者「marusako」、使用ツール（C++17、Win32 API、CMake、MSVC、GitHub Actions、Claude Code など）。

## 進め方（role-loop）
1. `docs/plans/36-revision25.md` に保存。
2. tester（core）: `armyName` の既定・保存・読み込み、名前の 10 文字の上限、CONDITION に並べる id の決め方（core に移して `conditionIds(b, selected, lockIds)` として試す）。
3. implementer: core → win（1〜5）。
4. 本体: テスト 0 failures、差分（個人情報）確認 → commit・push → CI → dev 一致 → DESIGN/PLAN/メモ更新 → 報告。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で 0 failures。
- 実機: COMMAND の形（①〜④）、STATUS の見出し、CONDITION の 4 行と 1v1 のロック表示、名前の設定と 10 文字制限、クレジット。

## 留意
- 制作者名は GitHub 名「marusako」だけ（本名は書かない）。
- 段階 51 の着手は、段階 50 の CI が通り、文書の更新と報告を済ませてから。

## 外から見える形（core、テストの対象）
- `core/settings.h`
  - `Settings::armyName`（`std::string`、UTF-8）。`defaultSettings` 相当の既定値は空文字。`serializeSettings` は `armyName=値` の行を出し、読み込みは `clampArmyName` を通す。行がない古い設定は空文字。
  - `std::string clampArmyName(const std::string& utf8)`: 改行を除き、前後の空白を除き、先頭 10 文字（UTF-8 の文字数）に切り、切ったあとも前後の空白を除く。空なら空文字のまま。
  - `clampFleetName`: 上限を 16 → 10 文字。空なら今どおり「第1艦隊」。
- `core/view.h`
  - `std::vector<int> conditionIds(const Battle& b, int selectedId, const std::vector<int>& lockIds)`
    - `selectedId` が不正なら空。分隊を指すときも、その親の艦隊を「操作中」とみなす。
    - まず「操作中と同じ team で、生きている旗艦（index 1）のうち、操作中の親の旗艦を除いたもの」を id 順に返す（player は問わない。分隊は含めない）。最大 4。
    - それが 1 つもないときは、`lockIds` のうち「生きていて、相手の team で、位置が操作中の team の視界内（`Battle::isPointVisible`）」のものを返す。旗艦を先、そのあと分隊。それぞれ `lockIds` の順。重複は 1 回。最大 4。
  - 今の win の `conditionFleetIds`（`app.cpp`）はこれに置き換えて削除する。

## 画面側の補足
- CONDITION は 1 列で最大 4 行になるので、`layout.cpp` の 2 列・「…ほか N」の仕組み（`conditionShownCount` など）は削除する。行は左クリック・右クリックとも今の動き（右でグループに追加／解除）。ロックした敵を出しているときは、行のクリックは何もしない。
- 各行は艦隊名と隻数。1v1 の敵の行も同じ形（名前は `displayFleetName`）。
