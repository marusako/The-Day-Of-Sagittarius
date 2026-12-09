# 計画 72: 効果音の種類ごとの音量

## 目的
設定の「音量」ページで、効果音（SE）を種類ごとに大きさを変えられるようにする（ユーザー要望、2026-12-09）。α・β のどちらでも使える（開発タブとは別。開発タブの「振幅」は音の作りの調整で、こちらは遊ぶ人の音量）。

## 決めたこと
- 種類は 4 つ（`SoundId` の 1〜4 の順 = `kSoundKinds`）: TORPID 発射（ミサイル）・レーザー・分隊の撃破・艦隊の撃破。
- 各 0〜10（既存のマスター・BGM・SE と同じ刻み）。**初期値は 10**（今までと同じ大きさ。何もしなければ変わらない）。
- 実際の大きさ（%）= マスター × SE × 種類 ÷ 10（0〜100、整数、切り捨て）。種類が 10 なら、今の「マスター × SE」と同じ値になる。

## core（テストできる部分）
`src/core/settings.h` / `settings.cpp`:
```cpp
struct Settings { ... int seKindVolume[kSoundKinds]; ... };  // 0..10。順はミサイル・レーザー・分隊撃破・艦隊撃破
// 既定: すべて 10（defaultSettings）。

// master・se・kind を 0..10 に丸めて master * se * kind / 10（整数の切り捨て。0..100）。
int effectiveSeKindPercent(int master, int se, int kind);
```
- 保存（`serializeSettings`）: `volume.se=` の次に 4 行 `volume.se.missile=N`・`volume.se.laser=N`・`volume.se.destroyed=N`・`volume.se.flagship=N`（名前は `kSoundNames` と同じ）。`format=16` のまま（追加のキーで、無ければ既定の 10）。
- 読み込み（`parseSettings`）: 4 つのキーを 0..10 に丸めて読む。数でない値は無視（既定のまま）。キーが無ければ 10。
- 既存の `effectiveVolumePercent` と、既存のキーは変えない。

## Windows 側（CI のビルドのみ）
- `src/win/se.cpp` / `se.h`: `playBattleSounds` は、音量を種類ごとの配列（`int (&volumes)[kSoundKinds]`、各 0..100）で受ける。`setBeamSound` は今のとおり 1 つの値（レーザーの種類の値を渡す）。種類ごとの 0 は、その種類だけ鳴らさない。「戦闘中は起こしておく」（`keepAwake`）は、どれかの種類が 0 より大きいときに行う。
- `src/win/app.cpp`（対戦の tick）: マスター×SE×種類の 4 つを `effectiveSeKindPercent` で求めて渡す。レーザーは `volumes[1]`。
- `src/win/dev_dialog.cpp` の音の試聴: `effectiveSeKindPercent(master, se, 種類の値)` を使う。
- `src/win/settings_dialog.cpp` の「音量」ページ:
  - マスター・BGM・SE の 3 本は、いまの形のまま。間隔を詰める（1 本 34 px）。
  - その下に見出し「SE の種類ごと」と、4 本のスライダー（TORPID・レーザー・分隊の撃破・艦隊の撃破。0〜10。1 本 30 px。数値は「N / 10」）。
  - 一番下の「実際の大きさ」の文は、BGM・SE に加えて 4 種類の値も出す（例: `SE 80 %（TORPID 80 / レーザー 40 / 分隊 80 / 艦隊 80）`）。
  - スライダーを動かしたとき、その種類の音を 1 回、試聴として鳴らす（`previewSound`）。
  - 「初期設定に戻す」はキー配置だけ戻すので、変えない。

## 外から見える形・受け入れ条件（tester 向け）
1. `defaultSettings()` の `seKindVolume` は 4 つとも 10。
2. `effectiveSeKindPercent(master, se, kind)`: (10,10,10)=100、(10,8,10)=80（今の `effectiveVolumePercent(10,8)` と同じ）、(10,8,5)=40、(10,8,0)=0、(5,5,5)=12（5×5×5÷10=12.5 の切り捨て）、(0,8,10)=0。範囲外は 0..10 に丸めてから計算: (15,10,10)=100、(-3,10,10)=0、(10,10,99)=100。
3. `serializeSettings` に、`volume.se.missile=`・`volume.se.laser=`・`volume.se.destroyed=`・`volume.se.flagship=` の行が、`volume.se=` より後ろに出る。値は `seKindVolume` のとおり。
4. 往復: 4 つの値を変えて `serializeSettings` → `parseSettings` すると、同じ値に戻る。
5. 範囲外は丸める: `volume.se.laser=15` → 10、`volume.se.missile=-3` → 0。数でない値（`volume.se.laser=loud`）は無視されて既定（10）のまま。
6. キーが無い古い設定（`format=16` で `volume.se.*` が 1 つも無い文字列）を読むと、4 つとも 10。
7. 4 つのキーのうち一部だけがあっても、無いものは 10 のまま、あるものだけが反映される。
8. 既存のテスト（1291 本）は変わらず通る。

## 触るファイル
- core（implementer）: `src/core/settings.h`、`src/core/settings.cpp`
- テスト（tester）: `tests/test_se_kind_volume.cpp`（新規）
- Windows（本体）: `src/win/se.cpp`、`src/win/se.h`、`src/win/app.cpp`、`src/win/dev_dialog.cpp`、`src/win/settings_dialog.cpp`
- 触らない: 既存のテスト、`src/core/sound.*`、効果音の合成、保存の `format` の番号。

## テストのコマンド
`bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（終了コード 0。結果は同じ場所の `t/out.txt`。長いので、バックグラウンドで走らせて待つ）。Windows 側は commit・push → CI のビルド成功。

## 実機確認（ユーザー）
- 設定の「音量」ページに「SE の種類ごと」の 4 本が出て、動かすと音が鳴る。
- 種類を 0 にすると、その音だけ鳴らなくなる。ほかの種類は鳴る。
- 何も動かさなければ、今までと同じ大きさ。設定を保存して、開き直しても値が残る。
