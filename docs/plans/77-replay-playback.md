# 計画 77: リプレイの再生（段階 155）

## 目的
段階 154 で保存したリプレイ（`replays\*.tdosr`）を、ゲーム内で見られるようにする（ユーザー要望 2026-12-09）。
- ユーザーの選択: 視界は「切り替えられる」（自分／相手／全体）。開始は「プレイ」メニューの「リプレイ...」（一覧から選ぶ）。操作は「一時停止・速度・移動（シーク）」。

## 仕組み
再生は、記録から対戦をもう一度動かして見せる。
- 各 tick の前に、その tick の命令（`ReplayOp::tick == Battle::tickCount()`）を、記録の順に `applyCommand` で適用する。
- OFFLINE のリプレイ（`data.online == false`）は、CPU（`AiRunner(data.setup)`）も、実際の対戦と同じ順（命令の適用 → `ai.update(battle, controlled)` → `battle.tick()`）で動かす。`controlled` は `ReplayControl`（変化したときだけ記録）で、`tick` が来たら入れ替える（最初は空）。ONLINE のリプレイは CPU を動かさない。
- 決着（`winner != -1`）か、`data.ticks` に達したら終わり。
- `ReplayCheck`（10 秒ごと）の tick に達した直後に `battleChecksum` を照らし、合わなければ `mismatchTick()` に最初の tick を覚える（再生は続ける）。
- ルールの版が違う（`data.simVersion != kSimVersion`）リプレイは再生しない（`canPlay` が false）。

## core `src/core/replay_player.h` / `replay_player.cpp`（新規）
```cpp
class ReplayPlayer {
public:
    // data と target は、再生が終わるまで生きていること。target は再生に使う Battle（reset のたびに Battle(data.config) へ作り直す）。
    ReplayPlayer(const ReplayData& data, Battle& target);
    // simVersion が kSimVersion と同じなら true。違えば false と、理由（日本語）を why に入れる（why は null 可）。
    bool canPlay(std::string* why) const;
    // 最初の状態へ戻す（target を Battle(config) に作り直し、OFFLINE なら AiRunner も作り直す。tick() は 0、mismatchTick() は -1）。
    void reset();
    // 1 tick 進める。進めたら true。すでに終わり（atEnd）なら何もせず false。
    bool step();
    // tick へ進める。今より前なら reset してから進め直す。totalTicks() を超える値は totalTicks() にする（決着が先なら、そこで止まる）。
    void seekTo(int tick);
    int tick() const;                 // 今の Battle::tickCount()
    int totalTicks() const;           // data.ticks
    bool atEnd() const;               // winner() != -1 か、tick() >= totalTicks()
    int mismatchTick() const;         // 最初にチェックサムが合わなかった tick。無ければ -1
};
```
- `canPlay` が false のときの `step`・`seekTo` は何もしない（false を返す・動かない）。

### 受け入れ条件（テスト `tests/test_replay_player.cpp`）
1. `canPlay`: `simVersion == kSimVersion` で true。違うと false で、`why` が空でない。
2. **OFFLINE の再現**: テストの中で、アプリと同じ順の対戦ループ（人間の命令を決めた tick に出す → `ReplayRecorder::setControl` → `AiRunner::update`（CPU あり・敵は Lv の違う設定でも可）→ `Battle::tick()`。命令は適用の直前に `addOp`。10 秒ごと（`tick >= next` で `addCheck(tick, battleChecksum)`）に記録し、決着か 3000 tick で `finish`）を回して `ReplayData` を作る。その `ReplayPlayer` を最後まで `step` すると、`battleChecksum` が実際の対戦の最後と一致し、`mismatchTick() == -1`、`tick()` が記録の `ticks` と等しい。人間の命令は、移動・速度・レーザー・TORPID・分隊の発艦など数種類を含める。
3. **ONLINE の再現**: `LockstepSession` 2 つで 300 ターン、両チームから命令を出し、`history()` を `ops` にした `ReplayData`（`online=true`、`control` は空）を作る。`ReplayPlayer` を最後まで進めた `battleChecksum` が、セッション側の `Battle` の最後と一致する。
4. `seekTo`: 進んだあとに `seekTo(今より前)` すると、その tick の `battleChecksum` が、最初から `step` で進めたときの同じ tick の値と一致する（戻れる）。`seekTo(totalTicks()より大きい値)` は `totalTicks()`（または決着）で止まり、落ちない。`seekTo(0)` は最初の状態。
5. 不一致の検出: `checks` の 1 件の `sum` を書き換えると、その tick を過ぎた時点で `mismatchTick()` がその tick になる。それより前の tick では -1 のまま。再生は止まらず最後まで進む。
6. `step` は、終わり（`atEnd`）で false を返し、それ以上 `tick()` が進まない。`reset` 後は最初から同じ結果になる（2 周しても同じ最終チェックサム）。
7. 既存のテスト全部が通る。

## Windows 側（CI のビルドのみ）
- `src/win/replay_io.h/.cpp`: `std::vector<std::wstring> listReplayFiles()`（`replays\*.tdosr`、新しい順 = ファイル名の降順、最大 100 件）、`bool readReplayFile(const std::wstring& name, std::string& text)`。
- メニュー: 「プレイ」→「リプレイ...」（`kMenuReplay`）。タイトル画面でも対戦中でも開ける（対戦中に選んだら、確認してから対戦を中断）。
- 一覧のダイアログ（`dialogs.cpp` に `showReplayListDialog`）: リストボックスに「日時 編成 OFFLINE/ONLINE 結果 時間」（`parseReplay` した内容から作る。読めない・版が違うものは「（再生できません: 理由）」と出して選べない）。「再生」「閉じる」。
- 再生モード（`App::replayPlayer`、`ReplayData replayData`。`Screen::Battle` のまま使う）:
  - 開始: `app.battle` を `target` にして `ReplayPlayer` を作り、`app.online`・`app.ai` は null、`humanTeam` は記録の値、カメラは対戦開始と同じ（`enterBattle` に近い）。`logWatcher` は使う（開戦・轟沈・発見のログも出る）が、チャットは出ない。
  - タイマー（`WM_TIMER`）: 再生中は、速度（×1・×2・×4・×8）に応じて 1 回に `step()` を 1・2・4・8 回呼ぶ（一時停止中は呼ばない）。`takeEvents` は今の対戦と同じ処理（効果音・撃破の表示）を通す。終わったら一時停止の状態にする。
  - 操作を受け付けない: 命令を出す操作（クリック・キー）はすべて無効。受け付けるのは、再生の操作と、視点移動（WASD・矢印・ホイール・ミニマップのクリック）だけ。戦績・リプレイ保存・終戦ウィンドウは出さない（`recordFinishedBattle` と `endDialogShown` を飛ばす）。
  - 再生の操作: Space=一時停止/再生、1〜4=速度（×1・×2・×4・×8）、←→ではなく **J・L=10 秒戻る/進む**（矢印は視点移動と重なるため）、V=視界の切り替え（自分 → 相手 → 全体）、Esc=リプレイを終えてタイトルへ。下の進行バー（MAP の下端）をクリックすると、その位置へ移動（`seekTo`）。
  - 視界: 自分（記録の `humanTeam`。`app.humanTeam`・カメラの向きを合わせる）／相手（`humanTeam` を逆に）／全体（`humanTeam = 0`、`Battle::setScanCheat(true)`。両軍が見える）。切り替えたら選択と視点を作り直す。
  - 表示: MAP の下端に進行バー（現在 / 全体の時間、速度、一時停止中の表示、視界の名前）と、操作の案内の 1 行。MAP 上の左下のログは、そのまま出る。`replayPlayer->mismatchTick() >= 0` のときは「再現できていません（これ以降の再生は、実際の対戦と違う可能性があります）」を赤で出す。
  - 一時停止（Esc 一時停止）や戦闘のメニュー（リスタート・セーブ・ロード）は、再生中は使えない。
- 説明の更新: ゲームの説明（`settings_dialog.cpp`）・Drive 用 txt・`PLAN.md`（段階 155）・`DESIGN.md` に、リプレイの再生を追記する。

## 触るファイル
- core（implementer）: `src/core/replay_player.h`、`src/core/replay_player.cpp`（新規）。他の core は、宣言の追加や include だけ（挙動を変えない）。
- テスト（tester）: `tests/test_replay_player.cpp`（新規）。
- Windows（本体）: `src/win/replay_io.*`、`src/win/dialogs.cpp`、`src/win/app.h`、`src/win/app.cpp`、`src/win/render.cpp`、`src/win/settings_dialog.cpp`、`CMakeLists.txt`、`tools/make_manual.py`。
- 触らない: 戦闘のルール（`sim.*`）、`ai.*`、ロックステップ、リプレイの保存形式（`replay.*`）。

## 検証
- core: `g++ -std=c++17 -Isrc -Itests tests/test_replay_player.cpp tests/test_main.cpp src/core/*.cpp -o <scratchpad>/rp2`（個別）。全体は `bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（約 10 分。バックグラウンドで走らせる）。
- Windows: commit・push → CI（MSVC のビルド）。
- 実機（ユーザー）: ① 対戦して、終戦ウィンドウで「リプレイを保存」→ 「プレイ」→「リプレイ...」で一覧に出て、再生できる ② OFFLINE・ONLINE の両方で、実際の対戦と同じ展開になる（「再現できていません」が出ない） ③ 一時停止・速度・J/L・進行バーのクリック・V での視界切り替えが動く ④ Esc でタイトルへ戻る。

## 未確認・リスク
- OFFLINE のリプレイが、CPU を走らせ直して同じ結果になるか（決定性）は、この段階のテスト 2 で初めて確かめる。落ちたら、記録に足りない情報（人間の操作の漏れ・UI 由来の入力）があることを意味する。
- 同じ PC・同じ版の exe を前提にした確認しかできない（別の PC・別のビルドで一致するかは未確認。浮動小数点を使うため）。

## tester との取り決め（追記）
- `seekTo` に負の値は 0 として扱う（落ちない）。
- `seekTo` で戻ったあとの `mismatchTick()` は、reset と同じ扱い（その tick までに通った `ReplayCheck` だけで判断。戻れば -1 に戻る）。
- `ReplayCheck` は、`step` 後の `tickCount() == check.tick` になったときに照らす。
- 再生の順は、tick 前: 記録の `control`（その tick のもの）を入れ替え → その tick の `ops` を記録の順に `op.team` で適用 → OFFLINE なら `ai.update(battle, controlled)` → `battle.tick()`。
- `step()` で `takeEvents` を呼ぶかは実装の自由（イベントの処理は Windows 側が `Battle` から取る）。ただし、呼ぶなら再生側のログ・音のために Windows 側の取り出しを妨げないこと → **`step()` は `takeEvents` を呼ばない**（Windows 側が呼ぶ）。
