# 計画 71: 戦績（プレイ → 戦績）

## 目的
対戦が終わるたびに、勝敗と基本情報を記録し、上帯の「プレイ」→「戦績」から一覧と通算の勝率を見られるようにする。

## 決めたこと（ユーザー指定）
- 内容は「勝敗＋基本情報」: 日時・編成（1v1 / 3v3 / 5v5）・OFFLINE / ONLINE・CPU レベル（OFFLINE のみ）・結果（勝ち / 負け / 引き分け）・対戦時間（秒）。撃破数と配分は記録しない。
- 見せ方: 「プレイ」メニューに「戦績...」。押すとモーダルの窓が開き、上に ①出撃数と OFFLINE・ONLINE の割合 ②OFFLINE の勝数・負数・勝率 ③ONLINE の勝数・負数・勝率（引き分けがあるときだけ「引き分け N」を足す）、下に新しい順の一覧を出す（ユーザー指定、2026-12-08）。

## core（テストできる部分）: `src/core/record.h` / `record.cpp`
```cpp
namespace tdos {
enum class RecordResult { Win = 0, Lose = 1, Draw = 2 };

struct MatchRecord {
    std::string when;        // "YYYY-MM-DD HH:MM"（呼び出し側が渡す。core は時計を読まない）
    int players = 1;         // 1 / 3 / 5
    bool online = false;
    int cpuLevel = 0;        // OFFLINE のみ。0 始まり（0 = Lv1）。ONLINE は 0 のまま（無視される）
    RecordResult result = RecordResult::Draw;
    int seconds = 0;         // 対戦時間（秒、0 以上）
};

constexpr int kMaxRecords = 500;

// 勝敗の値（Battle::winner()）と自分の team から結果を決める。winner が kDrawWinner なら Draw、winner == humanTeam なら Win、それ以外は Lose。
RecordResult recordResultFor(int winner, int humanTeam);

// 末尾（新しい側）に足す。kMaxRecords を超えたら、先頭（古い側）から捨てる。
void addRecord(std::vector<MatchRecord>& all, const MatchRecord& r);

// 保存の文字列。先頭行 "TDOS-RECORD 1"、以降 1 件 1 行、タブ区切り:
//   when \t players \t online(0/1) \t cpuLevel \t result(0/1/2) \t seconds
// 同じ入力からは同じ文字列。when にタブ・改行が入っていたら空白に置き換える。
std::string serializeRecords(const std::vector<MatchRecord>& all);

// 読み込み。先頭行が違う・空の文字列なら空の配列。壊れた行（項目の数が違う、数が読めない、
// players が 1/3/5 以外、result が 0/1/2 以外、seconds が負）は読み飛ばし、読めた行だけ返す。
// kMaxRecords を超えるときは新しい側の kMaxRecords 件だけ残す。UTF-8 の BOM と CRLF は許す。
std::vector<MatchRecord> parseRecords(const std::string& text);

struct RecordTotals {
    int wins = 0, losses = 0, draws = 0;
    int total() const { return wins + losses + draws; }
    // 勝率（%）。引き分けも分母に入れる。total が 0 なら 0。小数点以下は切り捨て。
    int winPercent() const;
};

enum class RecordFilter { All, Offline, Online };
RecordTotals totalsOf(const std::vector<MatchRecord>& all, RecordFilter f);

// 一覧の 1 行（UTF-8）。形: "2026-12-08 19:30  3v3  OFFLINE Lv2  勝利  12:05"
//   ONLINE のときは "ONLINE"（Lv は付けない）。結果は 勝利 / 敗北 / 引き分け。時間は 分:秒（秒は 2 桁、分は 2 桁以上に増える）。
std::string formatRecordLine(const MatchRecord& r);
}
```
- CPU レベルの表示は `cpuLevel + 1`（0 = Lv1）。

## Windows 側（CI のビルドのみ。この PC では確かめられない）
- `src/win/record_io.cpp/.h`: 実行ファイルと同じフォルダの `tdos_record.txt` を読み書きする（`settings_io.cpp` と同じ作り。BOM なしの UTF-8）。`loadRecords()` / `saveRecords()`。
- `App` に `std::vector<MatchRecord> records`（起動時に読む）と `bool resultRecorded` を持たせる。
- 記録するところ: 対戦中のタイマー処理の末尾で、`battle.winner() != -1 && !resultRecorded` になった時点で 1 回だけ記録して `resultRecorded = true`、すぐ保存する。
  - `enterBattle`（対戦開始・再戦）で `resultRecorded = false`。
  - ロードで読み込んだ対戦がすでに決着していれば `resultRecorded = true`（二重に記録しない）。
  - 結果は `recordResultFor(winner, app.humanTeam)`。編成は `config.playersPerTeam`、`online` は `app.online != nullptr`、CPU レベルは `app.setup.enemyAi`、時間は `battle.elapsedSeconds()`、日時は `GetLocalTime`。
  - 対戦の途中でタイトルに戻る・ウィンドウを閉じる・ONLINE の切断は記録しない（決着していないため）。
- メニュー: `kMenuRecord`（新しい ID）を「プレイ」メニューの「リスタート」の下に「戦績...」として追加。
- 窓: `src/win/dialogs.cpp` に `showRecordDialog(owner, records)`。`DialogBoxIndirectParamW` で、通算 3 行（全体・OFFLINE・ONLINE）の読み取り専用の文字と、新しい順の一覧の読み取り専用の複数行 EDIT（縦スクロール）と「閉じる」。記録が 0 件なら「まだ記録がありません」。

## 外から見える形・受け入れ条件（tester 向け）
1. `recordResultFor(winner, humanTeam)`: (0,0)=Win、(1,0)=Lose、(kDrawWinner,0)=Draw、(1,1)=Win、(0,1)=Lose、(kDrawWinner,1)=Draw。
2. `addRecord`: 末尾に足す。`kMaxRecords` 件のとき 1 件足すと件数は `kMaxRecords` のまま、先頭の 1 件が消えて、足した件が末尾にある。
3. `serializeRecords` → `parseRecords` で、全項目が元に戻る（往復）。空の配列は、先頭行だけの文字列になり、読み戻すと空。`when` のタブ・改行は空白になる。
4. `parseRecords`: 先頭行が違う・空文字は空の配列。壊れた行だけが読み飛ばされ、前後の正しい行は残る。BOM 付き・CRLF でも読める。501 件以上は新しい側の 500 件。
5. `totalsOf`: All は全部、Offline は `online == false` だけ、Online は `online == true` だけを数える。`winPercent`: 3 勝 1 敗 1 引き分けは 60、0 件は 0、1 勝 2 敗は 33。
6. `formatRecordLine`: 例の形どおり（OFFLINE は `OFFLINE Lv{cpuLevel+1}`、ONLINE は `ONLINE`。結果の語は 勝利 / 敗北 / 引き分け。時間 125 秒 = `02:05`、3725 秒 = `62:05`）。

## 決めごと（tester の報告への答え）
- `serializeRecords`: 行区切りは `\n`。先頭行・各件の行とも、末尾に `\n` を付ける。例: `TDOS-RECORD 1\n2026-12-08 19:30\t3\t1\t0\t1\t725\n`。
- `when` のタブ・`\n`・`\r` は、それぞれ半角スペース 1 つに置き換える。
- `parseRecords`: 行は `\n` で分け、末尾の `\r` は取る。空行は読み飛ばす。項目は**ちょうど 6 個**（7 個以上も壊れた行）。`when` が空でも有効。`online` は 0 か 1 だけ（それ以外は壊れた行）。`cpuLevel` は 0 以上の整数（上限は見ない）。`players` は 1・3・5 だけ、`result` は 0・1・2 だけ、`seconds` は 0 以上。
- `addRecord` は検証しない（そのまま足す）。
- `RecordTotals` は `wins`・`losses`・`draws` を直接読める struct。`totalsOf(all, RecordFilter::All)` のように呼ぶ。`core/record.h` は `<string>`・`<vector>` を自分で include する。
- `formatRecordLine` の区切りは半角スペース 2 つ。0 秒は `00:00`。

## 触るファイル
- 新規: `src/core/record.h`、`src/core/record.cpp`、`tests/test_record.cpp`（tester）、`src/win/record_io.h`、`src/win/record_io.cpp`
- 変更: `src/win/app.h`（`kMenuRecord`、`records`、`resultRecorded`）、`src/win/app.cpp`（メニュー・記録・窓の呼び出し・enterBattle / ロード）、`src/win/dialogs.cpp`（戦績の窓）、`CMakeLists.txt`（Windows 側のソースを列挙している場合のみ）
- 触らない: 既存のテスト、`src/core/sim.*`、セーブの形式、ONLINE の通信。

## テストのコマンド
`bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（終了コード 0 なら全部成功。結果は同じ場所の `t/out.txt`）。Windows 側は commit・push → CI のビルド成功。

## 実機確認（ユーザー）
- 1 戦おわったあと、プレイ →「戦績...」に 1 件出て、勝敗・編成・時間が合っているか。
- 途中でタイトルに戻った対戦は載らないこと。ONLINE でも載ること。
