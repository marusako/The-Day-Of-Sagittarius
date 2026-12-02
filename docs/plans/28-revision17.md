# 修正プラン 17（段階 43: フィルター設定をタイトル/戦闘で別々に＋全体調整、武装設定の項目整理、ミサイル間隔 0）

## Context
17 回目の依頼（開発用の設定）。
- フィルター: タイトルと戦闘画面で別々に設定できる。細かい調整（8 項目）に加え、全体的な調整もできる。
- 武装: 項目を ①レーザー火力 ②レーザー射程 ③レーザー間隔 ④ミサイル火力 ⑤ミサイル射程 ⑥ミサイル速度 ⑦ミサイル当たり判定 ⑧ミサイル総弾数 ⑨艦隊円半径 ⑩艦隊視界円最小半径 ⑪艦隊視界円最大半径 ⑫分隊視界円半径 ⑬最大ロック分隊数 に整理する。⓪ミサイルの攻撃間隔は 0。艦隊と分隊で視界円の範囲は違う。
AskUserQuestion の答え: ミサイル間隔は「既定を 0 にし、0 も選べるようにする」（「その他」の設定のスライダーで 0 まで下げられる。開発ページには入れない）／全体調整は「全体スライダー 0〜100%」。
費用の見込み $5〜8。

## 現状
- フィルター: `FilterSettings`（title/battle のチェック＋8 項目 0..100）が 1 組だけ。`filter.*` 行で保存。`applyTitleFilter` / `applyBattleFilter` は同じ強さ組を共有。
- 武装: `WeaponTuning`（12 項目。視界% と速度% を含む）。視界は `searchRadiusFor(speedLevel)` = 300 × (1 + (4−速度)/12)（速度 4 で 300、速度 0 で 約 400）。分隊は速度 4 か 0 のどちらかなので同じ式。
- ミサイル間隔: `Settings::missileInterval`（10 分の 1 秒単位、5..100、既定 20）。0 以下は戦闘側で「間隔なし」になる（`BattleConfig::missileIntervalTicks`）。

## 1. フィルター（core ＋ win）
- `FilterSettings` を「画面ごとの組」に変える: `struct FilterSet { bool enabled; int master; int blur, shift, block, grain, dirt, scan, vignette, highlight; }` を 2 つ（`Settings::titleFilter` と `Settings::battleFilter`）。`master`（全体）0〜100、既定 100。各項目 0〜100、既定 90。
- 実効の強さ = 項目 × master / 100。`applyTitleFilter` / `applyBattleFilter` はこの実効値を使う（master=100 で今と同じ見た目になること）。ハイライトは戦闘画面では効かない（戦闘の組では項目を持たない／無視する。UI ではタイトルの組だけに出す）。
- 保存: `filter.title.enabled`、`filter.title.master`、`filter.title.<項目>`、`filter.battle.…` の行。format は 5 のまま。古い `filter.*`（段階 40）の行は互換のため読み込み時に「タイトルと戦闘の両方の初期値」として一度だけ取り込む（無ければ既定）。丸め・欠落は既定。
- 設定ダイアログ: 「開発」タブを 2 つに分ける（「フィルター(タイトル)」「フィルター(戦闘)」）。各タブに ON/OFF チェック、「全体」スライダー、8 項目（戦闘側はハイライトなし）、初期値に戻すボタン。タブが増える（キー配置・音量・その他・クレジット・フィルター(タイトル)・フィルター(戦闘)・武装 = 7）ので、ダイアログの幅を広げる。
- キャッシュ・再描画の流儀（`filterEqual`、`titleVariant`、戦闘層キャッシュ）は組ごとに持つ形に直す。

## 2. 武装（core ＋ win）
- `WeaponTuning` を、依頼の 13 項目に合わせて整理: `laserDamage`、`laserRange`、`laserInterval`、`missileDamage`、`missileRange`、`missileSpeed`、`missileHitRadius`、`missilesPerFullFleet`（= ⑧ミサイル総弾数。今の「満艦隊の所持数」と同じ意味）、`fleetCircleRadius`、`fleetSearchMin`（既定 300）、`fleetSearchMax`（既定 400）、`squadSearchRadius`（既定 300）、`lockSquadMax`。`searchPercent` と `speedPercent` は削除する（依頼の一覧に無いため）。
- 視界: 艦隊は速度レベル 0〜4 に応じて `fleetSearchMax`（速度 0）から `fleetSearchMin`（速度 4）へ直線的に変わる（今の式と同じ。既定 300/400 で挙動は今と完全に同じ）。分隊は速度レベルに関係なく `squadSearchRadius` 固定。`searchRadiusFor(int speedLevel)`（free 関数）は、既定の tune での値を返す互換のまま残し、Battle 内と描画は tune を使う版（`Battle::searchRadiusOf(const Fleet&)` など）に置き換える（`isVisible`、描画の視界円 render.cpp の 3 か所、CPU）。
- 範囲（丸め）: 火力 1〜5000、射程 600〜5000、間隔 1〜200、ミサイル速度 50〜1000、当たり判定 1〜50、総弾数 0〜100、艦隊円 50〜400、艦隊視界最小 100〜1000、最大 100〜1000（最小≤最大になるよう、読み込み時に最大を最小以上へ補正）、分隊視界 100〜1000、ロック数 0〜5。
- ミサイル攻撃間隔（⓪）: `Settings::missileInterval` の範囲を 0〜100（10 分の 1 秒単位）にし、既定を 0 にする。「その他」のスライダーも 0 から選べるようにする（位置 0〜20、ラベルは 0 のとき「なし」）。既存の保存ファイルに 20 などが入っている場合はそのまま使う。
- 武装タブは 13 項目 → ⑩⑪⑫を足した 13 行（視界%・速度%の 2 行を外して 3 行足す）。縦の高さは今のダイアログ（高さ 280）で足りるか確認し、足りなければ行間を詰める。ラベルは依頼の言い方に合わせる（例: 「艦隊視界円 最小半径」）。

## 進め方（role-loop）
1. `docs/plans/28-revision17.md` にこのプランを保存。
2. tester: ①`FilterSet`（既定・丸め・保存/読み込みの往復・欠落/非数値・古い `filter.*` の取り込み・master の掛け算の純関数があればそのテスト）②`WeaponTuning` の 13 項目（既定=今の挙動、艦隊視界の最小/最大の補間、分隊の固定視界、範囲の丸め、最大≥最小）③`missileInterval` 0 を許す・既定 0・「間隔なし」での連射。旧仕様のテスト（視界%・速度%・`filter` 1 組・missileInterval の下限 5・既定 20）は新仕様に直す。
3. implementer: core → win（フィルターの 2 組化、ダイアログのタブ追加、武装タブ、視界の置き換え、間隔スライダー）。テストは触らない。
4. 本体: core テスト 0 failures、差分確認 → commit・push → CI → dev 一致 → DESIGN.md/PLAN.md（段階 43）/メモリ更新 → 日本語で報告（実機確認項目つき）。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: フィルター 2 タブがそれぞれタイトル/戦闘に別々に効く／全体スライダーで全項目が一括で強弱する（0 で無効、100 で今まで通り）／ミサイル間隔を 0 にすると連射できる／艦隊と分隊の視界円の大きさがタブの値どおりに変わる／ダイアログのタブが全部見えて項目が重ならない／再起動後も値が残る。

## 留意
- 視界の式を tune 化するので、`searchRadiusFor` を使っている箇所（core と render.cpp）を取りこぼさない。既定値で見た目・挙動が変わらないことをテストで固める。
- 古い保存ファイルの `combat.missileInterval=20` はそのまま 2 秒間隔になる（新しい既定 0 は、保存が無い・初期設定に戻したときだけ）。実機で 0 にしたければ「その他」で下げる。
- フィルター設定の書式変更は開発専用で、互換は「古い行を両方の初期値として読む」だけ。
