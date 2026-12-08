# 計画 73: 戦闘画面 MAP 左下のログ欄（開戦・終戦・轟沈・発見・チャット）

## Context
対戦中の出来事が画面に残らないので、MAP の左下にログ欄を出す（ユーザー要望 2026-12-09）。
- ① 開戦・終戦の知らせ ② 艦隊（旗艦）の轟沈 ③ 敵艦隊の発見（見え隠れで通知が膨らまないよう、「最後に見えてからの経過」で間引く）④ チャット（OFFLINE・ONLINE 両方。Enter で入力、もう一度 Enter で送信、空で Enter か Esc で取り消し。入力中も時間は進む）。
- ⑤「ほかの案」はユーザーが選ばなかった（質問をスキップ）ので、**今回は入れない**。あとで選ばれたら足す（残り時間・旗艦が攻撃を受けている・レーザーの目標を見失った・分隊の撃破のまとめ）。
- 見せ方（ユーザー選択）: 各行は 20 秒（チャットは 30 秒）で薄くなって消える。同時に見えるのは最大 6 行。発見の間隔は 30 秒。

## 調査で分かったこと（コードの事実）
- 開戦・終戦の専用イベントは無い。最初の更新と、`Battle::winner()` が -1 から変わった時点で検出する（`sim.h:165`）。
- 轟沈は `BattleEventType::Destroyed`（`sim.h:54`）。`squad` が false なら旗艦（艦隊）。分隊は `squad == true`。
- 発見は、敵旗艦ごとに `Battle::isVisible(humanTeam, id)`（`sim.cpp:639`）を毎回比べて検出する（専用イベントは無い）。
- 艦隊の呼び名は `fleetName`（`view.cpp:523`）と同じ流儀（主艦隊 / 第N艦隊）。ただしそちらは team 0 を「味方」に固定しているので、ログは「自分の team = 味方」で相対的に作る（ONLINE の参加者は team 1）。
- Enter は戦闘中どこでも未使用（コマンド窓の既定ボタンを除く）。
- ONLINE の通信は `LockstepSession` が link の受信を全部取り出す（`lockstep.cpp:184`）。**未知の種別を足さずに送ると相手が通信エラーで対戦を終える**。チャットは `lockstep.cpp` に専用の種別を足して扱う。チェックサムの範囲（`battleChecksum`）には入らないので同期判定に影響しない。
- 既存テスト `lockstep_unknown_message_kind_fails` が使う種別は 200 と 0。新しい種別は **3**（`kMsgOps=1`・`kMsgSum=2` の次）で衝突しない。
- 注意（本件とは別。実機未確認）: `app.h:103` は「コマンド窓などの間は進行が止まる」と書くが、`WM_TIMER` は `paused` だけを見ている（`app.cpp:1156`）。モーダルな窓の中でもタイマーが届く可能性がある。本件では子ウィンドウの入力欄を使い、時間が進む前提で作る。

## 設計

### core（テストできる部分）
新規 `src/core/battle_log.h` / `battle_log.cpp`:
```cpp
namespace tdos {
enum class LogKind { System, Sink, Discover, Chat };
struct LogLine { int tick = 0; LogKind kind = LogKind::System; std::string text; };  // text は UTF-8（表示用の完成した文）

constexpr int kDiscoverGapTicks = 30 * kTicksPerSec;  // 最後に見えてから、これ以上たって見つけたときだけ「発見」を出す
constexpr int kLogLifeTicks = 20 * kTicksPerSec;      // System・Sink・Discover の表示時間
constexpr int kChatLifeTicks = 30 * kTicksPerSec;     // Chat の表示時間
constexpr int kLogFadeTicks = 5 * kTicksPerSec;       // 消える前の、薄くなる時間（残りがこれ以下なら薄い）
constexpr int kLogMaxVisible = 6;                     // 同時に見える行の最大
constexpr int kLogHistory = 100;                      // 残す履歴の最大（古いほうから捨てる）
constexpr int kMaxChatChars = 60;                     // チャット 1 件の最大（コードポイント）

// 「発見」の間引き（純粋な関数的部品。Battle に依存しない）。id ごとに、見えている・最後に見えた tick を覚える。
class DiscoverTracker {
public:
    // now（tick）に id が visible かを知らせる。「発見」を出すべきなら true。
    // 見えていない→見えた の変化の瞬間だけ判定する。一度も見えていなければ true。最後に見えた tick から now までが kDiscoverGapTicks 以上なら true。それ未満なら false。見え続けている間は false（最後に見えた tick は更新し続ける）。
    bool update(int now, int id, bool visible);
    // 最初の更新で、すでに見えている id を「見えていた」として覚えるだけで true を返さない（ロード直後用）。
    void prime(int now, int id, bool visible);
};

// 戦闘から、ログの行を作る。Battle::tick() の後に毎回（その間の events を渡して）呼ぶ。
class BattleLogWatcher {
public:
    BattleLogWatcher(int humanTeam, bool announceStart);  // announceStart=false はロード直後（開戦の行を出さず、いま見えている敵は「見えていた」とみなす）
    std::vector<LogLine> update(const Battle& b, const std::vector<BattleEvent>& events);
};

// 表示する行の管理。
class LogBoard {
public:
    void add(const LogLine& line);                       // 履歴は kLogHistory まで
    std::vector<LogLine> visible(int nowTick) const;     // 寿命内（System/Sink/Discover は kLogLifeTicks、Chat は kChatLifeTicks）の行のうち、新しい kLogMaxVisible 件。古い順
    std::vector<LogLine> recent(int count) const;        // 寿命に関係なく、新しい count 件。古い順（入力欄を開いているときに過去ログをまとめて見せる用）
    // 行の濃さ（0〜255）。寿命の残りが kLogFadeTicks 以上なら 255、そこから 0 に向かって直線的に下がる。寿命を過ぎたら 0。
    static int alphaOf(const LogLine& line, int nowTick);
};

// チャットの文字列を整える。制御文字（0x00〜0x1F、0x7F。改行・タブを含む）を取り除き、前後の半角・全角スペースを削り、
// 不正な UTF-8 は捨て、kMaxChatChars 文字（コードポイント）で切る。結果が空なら空文字。
std::string sanitizeChat(const std::string& utf8);
// チャットの行（text は "<名前>: <本文>"。名前は clampFleetName と同じ丸め）。本文が空なら空の LogLine（kind は Chat、text は空）。
LogLine makeChatLine(int tick, const std::string& senderName, const std::string& body);
}
```
- 文言（text）: 開戦 `"開戦"` / 終戦 `"終戦: 勝利"`・`"終戦: 敗北"`・`"終戦: 引き分け"`（`winner == kDrawWinner` は引き分け、`winner == humanTeam` は勝利、それ以外は敗北）/ 轟沈 `"味方主艦隊が轟沈"`・`"敵第2艦隊が轟沈"`（旗艦の `Destroyed` のみ。`player == 1` は「主艦隊」、それ以外は「第N艦隊」。自分の team が「味方」）/ 発見 `"敵第2艦隊を発見"`（敵の旗艦のみ。分隊は対象外）。
- `kind` は、開戦・終戦が `System`、轟沈が `Sink`、発見が `Discover`。
- `sinkOrphanSquads` が出す分隊の `Destroyed`（`squad == true`）は、ログに出さない。

`src/core/lockstep.h` / `lockstep.cpp`:
```cpp
// LockstepSession に足す
void sendChat(const std::string& utf8);          // sanitizeChat して、空でなければ種別 kMsgChat=3 で送る（相手待ちの間でも送れる）
std::vector<std::string> takeChat();             // 受け取ったチャットを（sanitizeChat 済みで）古い順に返して空にする。キューは最大 50 件（超えたら古いほうを捨てる）
```
- 形式: `[3][UTF-8 の本文]`。受け取った本文は `sanitizeChat` し、空なら捨てる。`handle()` が未知の種別として扱わないようにする（`failed` にしない）。ロックステップの進行・チェックサム・desync 判定には影響させない。サイズは `kMaxChatChars` 文字（最大 240 バイト）に収まる。それより長い本文は受け取り側で切る。

### Windows 側（CI のビルドのみ）
- `src/win/app.h`: `App` に `std::unique_ptr<BattleLogWatcher> logWatcher`、`LogBoard log`、`HWND chatEdit = nullptr` を足す。
- `src/win/app.cpp`:
  - 対戦開始（`enterBattle`）で `log` を空にし、`logWatcher` を `(humanTeam, true)` で作る。ロード（`loadGame`）では `(humanTeam, false)`。
  - `WM_TIMER` の `takeEvents()` の直後に、`logWatcher->update(battle, events)` の結果を `log.add`。ONLINE では `stepOnline` の後に `session->takeChat()` の各件を、相手の艦隊名つきのチャット行として `log.add`。
  - Enter（`VK_RETURN`）: 戦闘画面で、入力欄が無く、コマンド窓・分隊窓が開いていないとき、MAP の左下（`lay.map` の左下、ログのすぐ下）に EDIT の子ウィンドウ（`chatEdit`）を作ってフォーカスを移す。`EM_LIMITTEXT` は 120。
  - 入力欄は `SetWindowSubclass` で、Enter と Esc を拾う。Enter: 本文を `sanitizeChat` し、空なら取り消し、空でなければ自分の艦隊名つきで `log.add(makeChatLine(...))`、ONLINE なら `session->sendChat`。Esc、フォーカスを失ったとき（`WM_KILLFOCUS`）、画面が変わったときは取り消し。いずれも入力欄を壊し、`SetFocus` でメイン窓へ戻す。Enter の `WM_CHAR`（ビープ）は握りつぶす。
  - 入力欄にフォーカスがある間は、WASD など ゲームのキーは届かない（誤操作を防ぐ）。マウス操作とタイマーは、そのまま動く。時間は止めない。
- `src/win/render.cpp`: `drawMap` の末尾（勝敗の文字の前、`render.cpp:660` の手前）に `drawBattleLog` を足す。左下（x=8）、入力欄があれば 28px 上げ、1 行 18px（`app.font`）で `LogBoard::visible()`（入力欄を開いているときは `recent(12)`）を古い順に積む。文字は黒の影つき。色は System=黄（`kYellow`）、Sink=赤系、Discover=白、Chat=緑。`alphaOf` に応じて背景へ寄せた色にする（`alpha` 付きの描画関数は使わず、色の混ぜ合わせで済ます）。
- 説明の更新: `src/win/settings_dialog.cpp` の固定キーの説明（`mouseNote`）と「ゲームの説明」に「Enter = チャット」を足す。Drive 用の txt（`tools/make_manual.py`）にも、ログとチャットの説明を足す。`DESIGN.md`・`PLAN.md`（段階 151 として）に追記する。
- 触らない: 戦闘のルール（`sim.*`）、既存のキー割り当て、ロックステップのチェックサム。

## 役割分担（role-loop）
1. プランを `docs/plans/73-battle-log.md` に書く（この計画をそのまま。「外から見える形」は上の宣言）。
2. tester: `tests/test_battle_log.cpp`（新規）に core のテスト。
3. implementer: core だけ（`battle_log.*`・`lockstep.*`）。テストは触らない。
4. 本体: Windows 側（上記）を書き、差分を読む。commit・push・CI。

## 受け入れ条件（テスト）
1. `DiscoverTracker`: 一度も見えていない id が見えた → true。見え続ける間は false。見えなくなって 29 秒後（870 tick）に見えた → false、30 秒後（900 tick）に見えた → true。最後に見えた時刻は、見え続けている間更新される（見え続けたあと 1 秒だけ見えなくなって戻っても false）。id ごとに独立。`prime` は true を返さず、その後の更新で「見えていた」扱い。
2. `sanitizeChat`: 制御文字（改行・タブ・NUL）が消える。前後の半角・全角スペースが削れる。60 文字（日本語・絵文字を含む。コードポイント数）で切れ、サロゲートを途中で割らない。不正な UTF-8 のバイトは捨てる。空白だけは空。
3. `makeChatLine`: kind=Chat、`"名前: 本文"`、本文が空（sanitize 後）なら text が空。名前が 10 文字を超えれば丸める。
4. `LogBoard`: 寿命内だけが `visible` に入る（System 20 秒、Chat 30 秒。ちょうどの境界は消える側）。6 件を超えたら新しい 6 件（古い順）。`recent(n)` は寿命を無視して新しい n 件。履歴は 100 件で古いほうから消える。`alphaOf`: 残り 5 秒以上で 255、寿命ちょうどで 0、残り 2.5 秒で約 128（±1）、範囲外は 0。
5. `BattleLogWatcher`: `announceStart=true` の最初の update で `"開戦"` が 1 回だけ出る（2 回目以降は出ない）。`false` では出ない。`winner` が -1 から変わった update で `"終戦: 勝利/敗北/引き分け"` が 1 回だけ（`humanTeam` 0 と 1 の両方）。旗艦の `Destroyed` で `"味方主艦隊が轟沈"`（自分の team）・`"敵第2艦隊が轟沈"`（相手の team）。分隊の `Destroyed` は出ない。敵旗艦が初めて見えたとき `"敵…を発見"` が 1 行（実際の `Battle` を使い、視界に入る位置に艦隊を置いて確かめる）。
6. `LockstepSession` のチャット: A の `sendChat("こんにちは")` → B の `takeChat()` に 1 件。`takeChat()` は空にする。空・空白だけ・制御文字だけは送られない。61 文字以上は切られる。1 ターンずつ交互に 300 ターン進めながらチャットを混ぜても、`desynced()`・`failed()` にならず、両者のチェックサムが合い続ける。受け取り側の不正な本文（制御文字入り・長すぎ）は sanitize されて届く。キューは 50 件で、超えると古いものから捨てられる。既存の未知の種別（200・0）は従来どおり `failed`。
7. 既存のテスト全部（1298 本）が通る。

## 検証
- core: `bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（終了コード 0。約 10 分。バックグラウンドで走らせる）。個別は `g++ -std=c++17 -Isrc -Itests tests/test_battle_log.cpp tests/test_main.cpp src/core/*.cpp`。
- Windows: commit・push → CI（MSVC のビルド）。
- 実機（ユーザー）: ① 対戦開始で「開戦」、決着で「終戦: …」が出る ② 艦隊が沈むと「…が轟沈」③ 敵に近づいて見つけると「…を発見」。見え隠れ（30 秒以内）では出ない ④ Enter で入力欄が出て、日本語を入力でき、Enter で左下のログに出る。空で Enter・Esc で消える。入力中も時間が進む ⑤ ONLINE で相手に届き、相手の名前つきで出る。対戦が途切れない ⑥ 行は 20 秒（チャット 30 秒）で薄くなって消え、同時に 6 行まで。

## 未確認・リスク
- 日本語入力（IME）の変換中の文字が、EDIT の子ウィンドウで正しく出るか（標準の EDIT なので通常は問題ないが、実機で確認）。
- 左下にログを描くと、開発版の「draw ms」の表示（左下の隅）と重なる可能性がある（開発版のみ）。
- ONLINE の観戦・再接続は無いので、チャットの取りこぼし（接続が切れた間）は考えない。

## 決めごと（tester の報告への答え）
- `alphaOf`: 経過 = `max(0, nowTick - line.tick)`。経過が寿命以上なら 0。`nowTick < line.tick`（時計が戻った）でも 255 として扱う。
- `makeChatLine`: 名前は `clampFleetName` と同じ丸め（空なら既定名 `第1艦隊`）。`tick` は渡した値のまま。
- `announceStart=true` の最初の `update` で敵旗艦がすでに見えていれば、「発見」を出す（一度も見えていないので）。
- 不正な UTF-8 は、その不正なバイトだけを捨て、後ろの正しい文字は残す。
- 本文が空（0 バイト・sanitize 後に空）の種別 3 は、`failed` にせず捨てる。種別 4 は未知（従来どおり `failed`）。
- `BattleLogWatcher::update` は、渡された `BattleEvent` と `Battle` から作る。轟沈の行は、`event.team`・`event.fleetId` の `Fleet::player` と `event.squad` だけで作り、`fleets()` に実在することを要求しない（範囲外の `fleetId` はログに出さず、落ちない）。`winner` の変化は、前回の `update` で見た値との比較で検出する。
- `takeChat` は、相手の `update()` が受信を取り出したあとに出せる。自分が送ったチャットは自分の `takeChat` には出ない。
