# 計画 74: 終戦ダイアログ（タイトル/再戦/リプレイ保存）・ONLINE の再戦・リプレイ保存（段階 152〜154）

## Context
終戦の表示が、対戦画面の上の文字だけ（「左クリック: タイトルへ / 右クリック: 再戦」）で、ONLINE では再戦もできない（ユーザー要望 2026-12-09）。終戦時にウィンドウ（モーダルなダイアログ）を出し、①タイトルへ ②再戦（ONLINE も）③リプレイ保存を選べるようにする。あわせて、チャット中に WASD で視点が動く不具合を直す。
- ユーザーの選択: リプレイは「保存だけ（OFFLINE・ONLINE 両方。再生画面は後の段階）」。保存先は「自動で exe と同じ場所の replays フォルダー」。
- 3 つの段階に分けて、それぞれ push する。

## 段階 152: チャット中のキー修正 ＋ 終戦ダイアログ ＋ OFFLINE の再戦

### 0. 不具合の修正（チャット中に WASD などで視点が動く）
- 原因（コードで確認）: `src/win/app.cpp:781` の `panByInput` が、視点移動のキーを `GetAsyncKeyState`（`keyDown`、757 行）で直接調べる。入力欄（子ウィンドウ）にフォーカスがあっても、最前面の窓はメイン窓のままなので、786 行の判定を通ってしまう。ほかのキー（数字・F・R など）は `WM_KEYDOWN` で届くので入力欄が受け取り、ゲームには届かない。
- 直し: `app.chatEdit != nullptr` の間は、`panByInput` のキー 4 方向（`keyDown`）を false にする。画面上の WAY ボタン（`app.wayHeld`）は、そのまま使える。

### 1. 終戦ダイアログ
- 出し方: `WM_TIMER`（`app.cpp:1234`）で `recordFinishedBattle` の直後、勝者が決まって、このダイアログをまだ出していなければ（`App::endDialogShown` を新設。`enterBattle`・`loadGame` で false）、`PostMessageW(hwnd, kMsgBattleEnded, 0, 0)`（`WM_APP + 4`）を送る。ハンドラで `openEndDialog` を呼ぶ。タイマーの処理の途中でモーダルに入らないため。
- 中身（`src/win/dialogs.cpp` に `showEndDialog(owner, EndDialogInfo&)`。`DialogBoxIndirectParamW` ＋ `TemplateBuilder`。`showRecordDialog` と同じ作り）:
  - 上: 結果（大きな「勝利」「敗北」「引き分け」）、対戦時間（`elapsedText`）、編成と OFFLINE/ONLINE。
  - 状況の行（ONLINE の再戦の待ち・相手の離脱などを出す）。
  - ボタン: 「再戦」「リプレイを保存」「タイトルへ」。
  - 結果: `EndChoice { Close, Title, Rematch }`。×・Esc は `Close`（ダイアログだけ閉じ、結果の画面と MAP を見られる状態に戻る）。
- 閉じたあと（`Close`）: 対戦画面は決着のまま残る。画面を左クリックするか右クリックすると、ダイアログがまた開く（以前の「左=タイトル／右=再戦」は廃止）。`render.cpp:706` のヒントは「クリックで結果のウィンドウを開く」に変える。
- `Title`: ONLINE なら先に `sendLeave`（段階 153）してから `showScreen(Title)`。OFFLINE は `showScreen(Title)`。
- `Rematch`（OFFLINE）: `startBattle`（`app.cpp:887`。設定を同じに、新しい `Battle`・`AiRunner`）。CPU の乱数の種は今まで通り 0（同じ設定なら同じ戦闘）。
- 「リプレイを保存」: 段階 154 まではグレー（押せない）にしておく。
- 既存の `kMenuRestart`（対戦中のリスタート）は変えない（ONLINE は禁止のまま）。

### 2. 検証
- Windows のみ（CI のビルド）。実機（ユーザー）: ① チャット中に WASD・矢印を押しても視点が動かない。閉じたあとは動く ② 決着でダイアログが出る。「再戦」で同じ設定の新しい対戦が始まる。「タイトルへ」でタイトル。×で閉じたあとクリックでまた開く ③ モーダルの間もゲームの時間と ONLINE の通信が続くか（推測。実機で確認）。

## 段階 153: ONLINE の再戦

### core（テストできる部分）`src/core/lockstep.h` / `lockstep.cpp`
```cpp
// LockstepSession に足す（決着後でも使える）
void sendRematch();               // 「再戦したい」を送る（種別 kMsgRematch = 4）。自分の状態 `iWantRematch()` も true にする
void sendLeave();                 // 「タイトルへ戻る」を送る（種別 kMsgLeave = 5）
bool iWantRematch() const;
bool peerWantsRematch() const;    // 相手から kMsgRematch を受け取った
bool peerLeft() const;            // 相手から kMsgLeave を受け取った
```
- 受信: `handle()` が 4・5 を受け取ったら、対応するフラグを立てて `true`（`failed` にしない）。**`receiveAll()` は、4 か 5 を処理したら、そこで取り出しを打ち切る**（相手がそのあとに送る新しい対戦の操作を、古いセッションが読み込まないため。通信は順序が保たれる前提）。
- 本文のない 1 バイトのメッセージ。既存の未知の種別（200・0）は従来どおり `failed`。種別 6 以降も未知。
- 決着後も `receiveAll()` は動き続ける（今も `update()` が 239 行で受信してから停止する）。ロックステップの進行・チェックサムには影響しない。

### Windows 側
- `app.cpp`: 「再戦」を選んだら `session->sendRematch()`。状況行に「相手の返事を待っています…」。ダイアログの 200ms タイマーで `peerWantsRematch()`・`peerLeft()`・`link->alive()`・`idleMs()` を見る。
  - 両方が揃ったら `EndChoice::Rematch` で閉じ、`startOnlineRematch`:  握手の `config()` を使い、`app.battle = Battle(config)`、新しい `LockstepSession(app.battle, myTeam, *link)`、`onlineTickDebt`・`onlineKnownFleets` を初期化して `enterBattle`。`app.ai` は null のまま。編成は前の対戦と同じ（握手のやり直しはしない）。
  - 相手が `Leave` を送った、または接続が切れた: 状況行に「相手がタイトルへ戻りました（接続が切れました）」と出し、「再戦」をグレーにする。
  - ONLINE の決着後は、`stepOnline` の切断検出（`app.cpp:948`）が働かないので、ダイアログ側で `alive()` と無応答（10 秒）を見る。
- 受信を止めない: 終戦ダイアログの間も、メインの `WM_TIMER` が `stepOnline` を呼び続ける前提（モーダルでも `WM_TIMER` は届くと推測。実機確認）。
- チャットは、終戦ダイアログの間は入力できない（モーダル）。ダイアログを閉じたあとは、決着後でも ONLINE のチャットは出せない（現状どおり）。

### テスト（core）
1. A の `sendRematch()` → B の `peerWantsRematch()` が true。A の `iWantRematch()` は true。B の `iWantRematch()` は、B が送るまで false。
2. 決着（`winner != -1`）の後でも、`sendRematch`・`sendLeave` が相手に届く。
3. `sendLeave()` → 相手の `peerLeft()` が true、`peerWantsRematch()` は false のまま。
4. **打ち切り**: 相手が `sendRematch` に続けて、新しい対戦の操作メッセージ（種別 1）を送ったとき、古いセッションの `receiveAll` は種別 4 の処理で止まり、後ろのメッセージを読まない。新しい `LockstepSession` を同じ link に作ると、そのメッセージを読める（300 ターン進めて、同期・チェックサムが合い続ける）。
5. 両者が再戦を選び、新しい `Battle`・新しい `LockstepSession` を同じ `MemoryLink` で作って、300 ターン同期できる。
6. 既存の未知の種別（200・0・6）は `failed`。既存のテスト全部が通る。

## 段階 154: リプレイ保存

### core `src/core/replay.h` / `replay.cpp`（新規）
```cpp
constexpr int kSimVersion = 1;  // 戦闘のルール（sim・command・ai の挙動）を変えたら上げる。リプレイの再生可否の判断に使う（今は保存だけ）
struct ReplayOp { int tick = 0; int team = 0; Command cmd; };      // tick = その命令を適用する直前の Battle::tickCount()
struct ReplayControl { int tick = 0; std::vector<int> players; };  // 人間が操作中のプレイヤー（OFFLINE の CPU の判断に必要）。変化したときだけ
struct ReplayCheck { int tick = 0; unsigned long long sum = 0; };  // battleChecksum（10 秒 = 300 tick ごと）
struct ReplayData {
    int simVersion = kSimVersion; std::string appVersion;  // kVersionString
    bool online = false; int humanTeam = 0;
    BattleConfig config; SetupConfig setup;                  // setup は OFFLINE の CPU（AiRunner）用
    std::vector<ReplayOp> ops; std::vector<ReplayControl> control; std::vector<ReplayCheck> checks;
    int winner = -1; int ticks = 0;
};
std::string serializeReplay(const ReplayData&);   // 先頭 "TDOS-REPLAY 1"、1 行 1 項目の文字列。同じ入力から同じ文字列
bool parseReplay(const std::string& text, ReplayData& out, std::string* error);  // 壊れていたら false（out は変えない）

class ReplayRecorder {
public:
    void begin(const BattleConfig&, const SetupConfig&, bool online, int humanTeam, const std::string& appVersion);
    void addOp(int tick, int team, const Command&);
    void setControl(int tick, const std::vector<int>& players);  // 前回と同じなら記録しない
    void addCheck(int tick, unsigned long long sum);
    void markTainted();                                           // チート（warp・scan）・開発版の調整値の変更があった
    bool tainted() const;
    void finish(int winner, int ticks);
    const ReplayData& data() const;
};
```
- Command の直列化は、既存の `command.h` の encode を 16 進にして使う。`BattleConfig` は、ONLINE の握手（`netproto.cpp`）と同じ項目をすべて入れる（`playersPerTeam`・`allocation[2]`・`tune` の 10 項目・`mapWidth`/`mapHeight`・`startSpeed`）。`battleChecksum` が `lockstep.cpp` 内に閉じていれば、宣言を `lockstep.h` に出す（実装は変えない）。
- `LockstepSession` に履歴を足す: 両チームの命令を `applyCommand` に渡す直前（`lockstep.cpp:259-265`）で、`(turn の開始 tick, team, Command)` を `std::vector<ReplayOp> history_` に貯め、`const std::vector<ReplayOp>& history() const` で返す。同期済みなので、A と B の履歴は同じ。進行・チェックサムには影響しない。

### Windows 側
- OFFLINE: `app.cpp:279` の `issue()`（人間の操作の入り口）で、`applyCommand` の直前に `recorder.addOp(battle.tickCount(), humanTeam, cmd)`。タイマーで `ai->update` に渡す `humanControlledPlayers` が変わったら `setControl`。チート（warp・scan）・開発版の調整値の変更では `markTainted()`。10 秒ごとに `addCheck`。決着で `finish`。
- ONLINE: 決着時に、`session->history()` を `ReplayData::ops` にコピーする（CPU は動かないので `control` は空）。
- 保存: `src/win/replay_io.h/.cpp`（新規）。exe と同じ場所の `replays` フォルダーを作り（`CreateDirectoryW`、既にあれば何もしない）、`YYYY-MM-DD_HHMM_<1v1|3v3|5v5>_<OFFLINE|ONLINE>.tdosr`（同名があれば `_2`、`_3`…）へ、一時ファイル → `MoveFileExW` で書く（`record_io.cpp` と同じ形）。UTF-8・BOM なし。
- 終戦ダイアログの「リプレイを保存」: 押すと保存して、状況行に「保存しました: replays\（ファイル名）」、失敗なら理由。保存後はグレー。`tainted` のときは最初からグレーにして、「チートを使った対戦は保存できません」と出す。
- 再生は作らない。説明（Drive 用 txt など）には「リプレイは replays フォルダーに保存される（再生は今後）」とだけ書く。

### テスト（core）
1. `serializeReplay` → `parseReplay` で全項目が元に戻る（`ops`・`control`・`checks`・`config` の全項目・`setup`・勝者・tick）。空の `ops` でも往復できる。
2. 壊れた入力（先頭行が違う・空・項目の数や型が不正・`tick` が負）は `false` で、`out` は変わらない。BOM・CRLF は許す。
3. `ReplayRecorder`: `setControl` は前回と同じ値なら増えない。`markTainted` 後は `tainted()` が true。`finish` で winner・ticks が入る。
4. `LockstepSession::history()`: 2 者で 300 ターン、双方からコマンドを出して、A と B の `history()` が同じ（`(tick, team, Command)` の列が一致。team 0 → 1 の順）。履歴を足してもチェックサム・同期が崩れない。
5. 既存のテスト全部が通る。

### 未確認・リスク
- OFFLINE のリプレイが、CPU を走らせ直して同じ結果になるか（決定性）は、再生機能ができるまで確かめられない。保存形式に `checks` を入れて、後で確認できるようにする。
- `kSimVersion` を、戦闘のルールを変える段階で上げる運用になる（`docs/release.md` か DESIGN.md に書く）。
- 浮動小数点を使うので、別の PC・別のビルドで再生が一致するかは未確認。

## 役割分担（role-loop）と進め方
- 段階ごとに `docs/plans/74-end-dialog.md`（152）、`75-online-rematch.md`（153）、`76-replay-save.md`（154）として、この計画の該当部分を書き出す。core の部分は tester → implementer、Windows は本体。各段階で commit・push・CI。
- 段階 152 は core の変更なし。153 と 154 は core のテストあり。
- 触らない: 戦闘のルール（`sim.*`）、ロックステップのチェックサムと既存の種別 1・2・3 の動き、セーブの形式。
- 説明の更新: ゲームの説明（`settings_dialog.cpp`）・Drive 用 txt・`PLAN.md`（段階 152〜154）。

## 決めごと（tester の報告への答え）
### 段階 153
- `receiveAll()` の打ち切りは、1 回の呼び出しの中の話。アプリは、再戦の合意が揃ったら古いセッションをすぐ捨てる。
- 種別 4・5 は本文なしの 1 バイト。それより長いものは、従来どおり（本文を読み捨てて受け付けるか、未知として `failed` にするかは、既存の流儀に合わせて implementer が決める。テストは 1 バイトだけを確かめる）。
- `sendLeave()` は `iWantRematch()` を変えない。`sendRematch`・`sendLeave` は `turn`・`waiting` に関係なく、いつでも送れる。決着後の `update()` の戻り値は 0 のまま。
### 段階 154
- `ReplayData` の `setup`（`SetupConfig`）と `config`（`BattleConfig` と、その中の `WeaponTuning`）は、**全項目**を保存する（`setup.h`・`sim.h`・`tuning.h` を読んで、全フィールド）。実数は損失なしで往復する（`%.17g` か 16 進浮動小数。同じ入力から同じ文字列）。`unsigned long long` の `sum` は 64 ビット全域。
- `ReplayRecorder::setControl` の「前回」は、`begin` 直後は空の配列。最初の呼び出しが空なら記録しない。
- `history()` は、実際に出された命令だけを入れる（空のターンは入れない）。`tick` は `kTurnTicks` の倍数で非減少、同じ tick の中は team 0 → 1 の順。
- 文字列の形: 先頭行 `TDOS-REPLAY 1`、あとは件数を宣言する行（`ops N` など）に続けて N 行、という形にして、行の欠落・切れ・余分な行を検出できるようにする。`parseReplay` は失敗時に `error`（非 null のとき）へ空でない理由を入れ、`out` を変えない。
- `lockstep.h` は `core/replay.h` を include して、`ReplayOp` を使えるようにする。
