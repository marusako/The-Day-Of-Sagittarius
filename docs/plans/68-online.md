# 計画 68（段階 137〜141）: ONLINE 対戦（1v1・IP を入力して直接つなぐ）

## 合意済みの方針（ユーザーの回答）
- つなぎ方: **IP とポートを入力して直接つなぐ**（TCP）。サーバーは用意しない。家庭のルーターの外からは直接つながらないので、友達どうしは Tailscale や ZeroTier などの仮想 LAN（同じネットワークにいるように見せる無料アプリ）か、主催者のポート開放でつなぐ。中継サーバー方式は、遊ぶ友達が増えてから別の計画で検討する。
- 範囲: **1v1（人間どうし）だけ**。CPU は入れない。うまくいったら 3v3 以降を別計画にする。

## 方式: ロックステップ
- `Battle` は 30 tick/秒の固定刻みで、乱数も `hashUnit`（同じ入力なら同じ値）だけ。**両方のパソコンで同じ `Battle` を動かし、送り合うのはプレイヤーの操作（コマンド）だけ**にする。座標や弾を毎回送らないので、通信量は小さい。
- 3 tick（0.1 秒）を 1 ターンとし、操作は 2 ターン先（0.2 秒後）に実行する（入力の遅れ。体感は小さく、揺れを吸収する）。両者のその回のコマンドが届くまで進まない（届かなければ待つ）。
- ずれ（desync）の検出: 1 秒ごとに `snapshot()` から作ったチェックサム（要約の数値）を交換し、食い違ったら「同期がずれました」と表示して対戦を終える。
- 同じ exe でないと計算結果が変わりうる（浮動小数点の違い）ため、**接続時にビルド ID（`build-id.txt` と同じ値）が一致しなければ接続を断る**。

## 段階

### 段階 137: コマンド層（core）
- 今は `app.cpp` が `Battle` や `view.cpp` の関数を直接呼ぶ。操作を `Command`（移動・速度・発艦・ミサイル・レーザー開始/停止・集合/キャンセル・TORPID）という値にして、`applyCommand(Battle&, team, Command)` で実行する形に寄せる。オフラインでも同じ経路を通す（挙動は変えない）。
- コマンドの直列化（バイト列への変換と復元）を core に置き、**往復で同じになること・壊れた入力を拒否すること**をテストする。
- 開発専用の操作（warp・scan・速度調整の即反映）は ONLINE では使えないコマンドとして除く。

### 段階 138: ロックステップの核（core、通信なし）
- 「ターン」の管理（自分のコマンドを 2 ターン先に予約、相手のコマンドを受け取って両方そろったらターンを進める）、チェックサム比較を、通信の部品（`Transport` という抽象。送る・受け取るだけ）に依存する形で作る。
- テストは**メモリ上の Transport 2 つを結んで**行う: 2 つの `Battle` に同じ・別々の操作を流して 1000 tick 後に一致すること、片方が遅れても待つこと、わざと状態をいじるとずれを検出することを確かめる（Linux のこの PC で全部確認できる）。

### 段階 139: Winsock の通信と ONLINE タブ（Windows 専用）
- `src/win/net.cpp`: ノンブロッキングの TCP（`TCP_NODELAY`）。主催者は待ち受け、参加者は IP:ポートへつなぐ。メッセージは長さ付きで区切る。
- 出撃準備の ONLINE タブ: 「主催する（ポート番号）」「参加する（IP:ポート）」、接続状況の表示。つながったら、主催者の設定（編成・調整値・マップ）を参加者へ送って、両者が出撃の準備をしたら開始。
- **IP アドレスはリポジトリ・ログ・設定ファイルに保存しない**（入力した値はメモリ上だけ）。

### 段階 140: 参加者の視点・切断・終了
- 今の描画と視界は「team 0 が自分」の前提。参加者（team 1）側は、自分の team を `viewerTeam` として渡して描画と視界を切り替える（マップの向きは反転せず、本拠の位置はそのまま。まず最小の変更で）。
- ONLINE 中は一時停止・セーブ・ロードなし（Esc はメニューだけ開き、対戦は止まらない）。相手の通信が 10 秒途絶えたら切断として扱い、メッセージを出してタイトルへ戻る。決着は通常どおり。

### 段階 141: 実機（友達と）の確認
- 2 台の Windows で、Tailscale 等を通した接続・遅延の体感・ずれの有無を確認する。ここだけは実機が必要。結果を見て入力の遅れの長さ（2 ターン）を調整する。

## 版と公開
- 機能追加なので、リリースするなら版は 0.5.0。実機で確かめるまでは alpha（開発版）だけに出し、β版は「友達が遊べる状態」になってから、ユーザーの指示で出す。

## 危険な点（先に分かっていること）
- **決定性**: 今の `Battle` が本当に 2 台で同じ結果になるかは、段階 138 のテストでは「同じ exe・同じ環境」でしか確かめられない。Windows 同士の実機（段階 141）で最終確認する。未初期化の値や、順序が不定のコンテナ（`unordered_*` など）の走査がないかも段階 138 で洗う。
- **Windows ファイアウォール**: 主催者が初めて待ち受けるとき、許可の確認が出る。許可には管理者の権限が必要なことがある（ユーザーの方針は管理者権限を避ける）。参加するだけの側は出ない。実機で確認する。
- **見え方の違い**: 参加者の画面（段階 140）は、描画コードのあちこちに team 0 前提が残っている可能性がある。段階 140 で洗い出す。
- **CPU への影響**: なし（ONLINE 1v1 は CPU を使わず、`ai.cpp` は触らない）。コマンド層（段階 137）は人間の操作の経路だけを寄せる。ml セッションへの報告は不要だが、`Battle` の公開関数を変える場合は伝える。

## テスト方針
- core（コマンドの直列化・ターン管理・チェックサム・メモリ上の 2 者対戦）は、この PC のテストで確認する。
- Winsock・ONLINE タブ・参加者の視点は Windows 専用で、この PC では確認できない。CI のビルド成功と、実機の確認項目で補う。

---

## 段階 137 の詳細（tester・implementer に渡す形）

### 外から見える形（新規 `src/core/command.h` / `command.cpp`、名前空間 `tdos`）
```cpp
enum class CommandType : unsigned char { Move = 1, Speed, Torpid, Laser, StopCannon, Gather, CancelGather, Split };
struct Command {
    CommandType type = CommandType::Move;
    std::vector<int> ids;      // 対象の艦隊 id（Split は ids[0] が親）
    Vec2 dest{0.0, 0.0};       // Move の移動先
    int value = 0;             // Speed の段階 / Split の分隊数
    std::vector<int> locked;   // Torpid / Laser のロック済み id
};
constexpr size_t kMaxCommandIds = 40;      // ids・locked それぞれの上限

// team の操作として実行する。ids のうち「team の生きている艦隊」以外（不正 id・死亡・相手の艦隊）は捨てる。
// 捨てたあとの ids が空なら何もせず false。実行は既存の関数に任せる（挙動は同じ）:
//   Move → orderMoveFor / Speed → setSpeedFor / Torpid → autoFireFor(b, {}, ids, locked)
//   Laser → autoFireFor(b, ids, {}, locked) / StopCannon → 各 id へ stopCannon / Gather → orderGatherFor
//   CancelGather → 各 id へ cancelGather / Split → splitSquadron(ids[0], value)（ids は 1 つだけ使う）
// 戻り値: 受け付けて実行した（Split は splitSquadron の結果、ほかは対象が 1 つ以上残った）なら true。
bool applyCommand(Battle& b, int team, const Command& c);

// 直列化（リトルエンディアン）: u8 type / u16 idsの数 + i32 × n / f64 dest.x, dest.y（IEEE のビット列）/ i32 value / u16 lockedの数 + i32 × n。
std::vector<unsigned char> encodeCommand(const Command& c);
// bytes の pos から 1 つ復元して pos を進める。不正（未知の type、数が kMaxCommandIds 超、足りない、
// dest が有限でない）なら false で out と pos は変えない。
bool decodeCommand(const std::vector<unsigned char>& bytes, size_t& pos, Command& out);
```

### 受け入れ条件
1. encode → decode で全フィールドが一致する（type ごと。負の id・大きな value・小数の dest を含む）。連続した 2 つを順に decode できる。
2. decode は、切り詰めた入力・未知の type（0 と 9 以上）・数が上限超・dest が NaN/無限大を、false で拒否し、`pos` と `out` を変えない。
3. applyCommand は、ビュー層の対応する関数を直接呼んだ戦闘と**同じ状態（`snapshot()`）**になる（Move・Speed・Torpid・Laser・Gather・Split、それぞれ同じ初期盤面 2 つで比べる）。StopCannon は beamTarget が -1 になる。CancelGather は集合中の分隊を戻す。
4. 相手 team の艦隊の id・死亡した id・範囲外の id だけの命令は false で、`snapshot()` が変わらない。自分の id と相手の id が混ざっていれば、自分の分だけ実行される。
5. Split で ids が空・親が自分の旗艦でない（分隊・相手）・枠が足りないときは false で状態は変わらない。
6. applyCommand はテストのどの場合も、同じ入力から同じ結果になる（2 回やって `snapshot()` が一致）。

### テスト
- 新規 `tests/test_command.cpp`（`tests/sim_test_util.h` の `fastConfig()`・`withShips()` などを使う。既存テストは変えない）。
- コマンド: `bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（g++ で全テストをビルドして走らせる。結果は同じフォルダの `t/out.txt`、終了コード 0 で全通過）。

### 範囲外（本体が行う）
- `src/win/app.cpp` の呼び出しを `applyCommand` 経由にする付け替え（Windows 専用で、この PC ではビルドできない）。

### 段階 137 の結果と持ち越し
- `command.h/.cpp` と `tests/test_command.cpp`（32 本）を追加。全体 1056 本通過。`app.cpp` の移動・速度・TORPID・レーザー（発射・停止）・発艦は `issue()`（= `applyCommand`）経由に付け替えた。Windows のビルドは CI で確認する。
- **持ち越し（段階 138）**: 集合のトグル（`toggleGatherFor`。全員集合中ならキャンセル）は、状態を見て決めるため `app.cpp` から直接呼んだまま。ONLINE では送れないので、`ToggleGather` を足して「適用時に判断する」形にする（`test_command.cpp` の「type 9 は未知」のテストも合わせて直す）。
- **持ち越し（段階 140）**: 発艦の直後に「出た分隊を選択する」処理（`squadronLaunch`）は、結果の id をその場で使う。ONLINE では 0.2 秒遅れて出るため、出現を検知して選択する形に直す。

---

## 段階 138 の詳細（tester・implementer に渡す形）

### 1. ToggleGather（`command.h/.cpp` の変更）
- `CommandType` に `ToggleGather = 9` を足す。適用時に、team の生きている ids を絞ったうえで `toggleGatherFor(b, ids)` を呼ぶ（全員集合中ならキャンセル、そうでなければ集合）。対象が残れば true。
- `decodeCommand` は type 1〜9 を受理し、0 と 10 以上を拒否する（`test_command.cpp` の「9 は未知」のテストを、「10 は未知」に直す）。
- `app.cpp` の `toggleGatherFor` 直呼び（Action::SquadronGather）は、本体が `issue(app, CommandType::ToggleGather, targetsOf(app))` に付け替える（Windows 専用なので本体が行う）。

### 2. 状態のチェックサム（新規 `src/core/lockstep.h/.cpp`、名前空間 `tdos`）
```cpp
// Battle の状態（snapshot の tickCount・winner・全 Fleet・全 Missile・config の主な値）から作る 64 ビットの要約（FNV-1a）。
// double はビット列（memcpy）で混ぜる。同じ状態なら同じ値、1 隻・1 座標・1 tick でも違えば（実用上）違う値。
uint64_t battleChecksum(const Battle& b);
```

### 3. 通信の抽象とメモリ上の実装
```cpp
// メッセージ単位の順序保証つきの双方向の通り道（TCP の上に載せる想定）。
class Transport {
public:
    virtual ~Transport() = default;
    virtual void send(const std::vector<unsigned char>& message) = 0;
    // 届いているメッセージがあれば 1 つ取り出して true（なければ false）。
    virtual bool receive(std::vector<unsigned char>& message) = 0;
};
// テスト用: 互いにつながった 2 つの Transport（a の send は b の receive に届く。順序は保つ）。
// hold(true) の間は send されたメッセージを相手へ渡さずためておき、hold(false) でまとめて渡す（遅延のテスト用）。
class MemoryLink {
public:
    MemoryLink();
    Transport& a();
    Transport& b();
    void hold(bool on);   // 両方向とも
};
```

### 4. ロックステップのセッション
```cpp
constexpr int kTurnTicks = 3;          // 1 ターン = 3 tick（0.1 秒）
constexpr int kInputDelayTurns = 2;    // 操作は 2 ターン先に実行
constexpr int kChecksumEveryTurns = 10;  // 10 ターン（1 秒）ごとに要約を交換

class LockstepSession {
public:
    // battle・transport は呼び出し側が持ち、セッションより長く生きる。myTeam は 0 か 1。両者の Battle は同じ BattleConfig から作る。
    LockstepSession(Battle& battle, int myTeam, Transport& transport);
    // 自分の操作を予約する。実行は「予約したときの次に閉じるターン + kInputDelayTurns」。
    void queue(const Command& c);
    // 進められるだけ進めて、進めたターン数を返す（1 回の呼び出しで最大 maxTurns。既定 1）。
    // 相手のそのターンの操作が届いていなければ進めず 0 を返す（待つ）。勝敗が決まったあと・失敗後は 0。
    int update(int maxTurns = 1);
    int turn() const;           // 実行を終えたターンの数
    bool waiting() const;       // 直近の update が、相手待ちで止まった
    bool desynced() const;      // 要約が食い違った
    bool failed() const;        // 壊れた・順序の合わないメッセージを受けた（以後は進めない）
};
```
- 動き: 最初の update で、自分のターン 0〜kInputDelayTurns-1 分の（空の）操作を相手へ送る。ターン T を実行するときは、(1) ターン T+kInputDelayTurns の自分の操作（queue のたまり）を送り、queue を空にする。(2) 相手のターン T の操作が届いていなければ待つ。(3) ターン T の操作を team 0 → team 1 の順に `applyCommand` で適用し（同じ team 内は届いた順）、(4) `battle.tick()` を kTurnTicks 回。(5) 実行済みターン数が kChecksumEveryTurns の倍数になったら、要約を送る。相手の同じターンの要約と比べて違えば `desynced()`（両側が検出する）。
- メッセージ形式（内部。テストはメッセージの中身を前提にしない）: 種別 1 = 操作（ターン番号・操作の数・各コマンドの encode）、種別 2 = 要約（ターン番号・64 ビット値）。ターン番号は連続でなければ `failed()`。

### 受け入れ条件
1. `battleChecksum`: 同じ設定から作った 2 つの Battle は同じ値。1 つの艦隊の座標や隻数を変える・tick を 1 進めると値が変わる。snapshot からの復元後も同じ値。
2. ToggleGather: 全員集合中でなければ集合させ（`toggleGatherFor` と同じ snapshot）、集合中なら戻す。相手 team の id は無視。decode の type 範囲は 1〜9。
3. 2 つのセッション（team 0 と team 1、MemoryLink で接続）を交互に `update()` で進めると、操作なしで 300 ターン進めたあと、両方の `battle.tickCount()` が `300 * kTurnTicks`、`battleChecksum` が一致し、`desynced()`・`failed()` は false。
4. 操作を `queue` した場合: 両セッションが相手の操作を含めて同じ順に適用し、tick 数が同じとき両 Battle の `snapshot()` が一致する（Move・Speed・Split・Torpid・Gather を含む 1000 tick 分のスクリプト操作で）。操作は queue してから少なくとも kInputDelayTurns ターンあとに効く（queue した直後のターンでは効かない）。
5. 待ち: `hold(true)` の間、相手のメッセージが届かないため、遅れる側は kInputDelayTurns ターン以上は先へ進めない（`update` が 0 を返し `waiting()` が true）。`hold(false)` のあとに再開して、最終的に両者の状態が一致する。
6. ずれの検出: 片方の Battle にだけ、セッションを通さない変更（`warpFleet` など）を入れると、次の要約の交換（最大 kChecksumEveryTurns ターンあと）までに**両方**の `desynced()` が true になる。ずれがなければ一度も true にならない（1000 ターン）。
7. 壊れたメッセージ（空・未知の種別・途中で切れた・ターン番号が飛ぶ）を受け取ると `failed()` が true になり、以後 `update` は 0 を返し、Battle は変わらない。
8. 勝敗が決まったら（`battle.winner() != -1`）`update` は 0 を返す。両者の Battle は同じ結果で止まる。

### テスト
- 新規 `tests/test_lockstep.cpp`（ToggleGather と decode の範囲は `tests/test_command.cpp` を直す）。`sim_test_util.h` の `fastConfig()` などを使う。コマンドは `bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（終了コード 0・`t/out.txt` に全通過）。

### 範囲外（本体が行う）
- `app.cpp` の ToggleGather 付け替え。

### 段階 138 の結果
- `lockstep.h/.cpp`（`battleChecksum`・`Transport`・`MemoryLink`・`LockstepSession`）と `ToggleGather` を追加。`tests/test_lockstep.cpp`（22 本）を追加し、全体 1083 本通過。`app.cpp` の集合も `issue()` 経由にした（Windows のビルドは CI で確認）。
- 決定性の洗い出し: core に `unordered_*`・乱数・時刻・可変の静的変数がないことを grep で確認した。2 つの Battle が同じ操作で同じ状態になることはテストで確認済み（同じ環境の中）。Windows 2 台での最終確認は段階 141。

---

## 段階 139 の進め方（2 つに分ける）
- **139a（core・この PC でテストできる）**: 通信の「枠組み」。TCP は流れてくるバイト列なので、メッセージの区切り（フレーム）と、接続直後の握手（ビルドの一致確認と、編成・設定の受け渡し）を、通信の部品（`Transport`）に依存しない形で作る。
- **139b（Windows 専用・CI のビルドと実機で確認）**: `src/win/net.cpp`（Winsock の `TcpTransport`・待ち受け・接続）、出撃準備の ONLINE タブ（主催・参加・接続状況）、握手のあとの対戦開始（`LockstepSession` で `battle.tick()` の代わりに進める。操作は `issue()` から `session.queue()` へ）。参加者の視点は段階 140。

### 139a の外から見える形（新規 `src/core/netproto.h` / `netproto.cpp`、名前空間 `tdos`。`lockstep.h`・`rules.h`・`tuning.h` を include してよい）
```cpp
constexpr size_t kMaxFrameBytes = 65536;
// 長さ（u32 リトルエンディアン）+ 本体。本体が kMaxFrameBytes を超えるときは空の vector を返す。本体が空（0 バイト）は許す。
std::vector<unsigned char> encodeFrame(const std::vector<unsigned char>& payload);
// 流れてくるバイト列からフレームを取り出す。
class FrameReader {
public:
    void append(const unsigned char* data, size_t n);     // 何バイトずつでも（1 バイトずつでも）よい
    bool next(std::vector<unsigned char>& payload);       // 完全なフレームが 1 つあれば取り出して true
    bool broken() const;   // 長さが kMaxFrameBytes を超えるフレームを見たら true。以後 next は常に false
};

// 握手のメッセージ（先頭 1 バイトが種別。lockstep の 1・2 と重ならない）
enum class NetMsgType : unsigned char { Hello = 16, Start = 17, Reject = 18 };
struct Hello { std::string buildId; StatusAllocation allocation; };   // buildId は 0〜64 バイト
std::vector<unsigned char> encodeHello(const Hello& h);
bool decodeHello(const std::vector<unsigned char>& bytes, Hello& out);       // 種別・長さ不正・余りバイトは false（out は変えない）
std::vector<unsigned char> encodeStart(const BattleConfig& c);               // playersPerTeam・allocation[2]・tune・mapWidth・mapHeight・startSpeed
bool decodeStart(const std::vector<unsigned char>& bytes, BattleConfig& out); // 不正は false。検証: playersPerTeam==1、両方の allocation が isValidAllocation、tune の各 int は 0..1000000、map 寸法は有限で 0 以上、startSpeed は -1..kMaxSpeed
std::vector<unsigned char> encodeReject(const std::string& reason);         // reason は 0〜200 バイト
bool decodeReject(const std::vector<unsigned char>& bytes, std::string& reason);

// 握手。host は team 0、guest は team 1。同じ Transport に対して update() を呼び続ける（lockstep の前に使い、終わったら同じ Transport を LockstepSession に渡す）。
class OnlineHandshake {
public:
    enum class Role { Host, Guest };
    // host: myAllocation = 自分（team 0）の編成、tune = 対戦に使う調整値。guest: myAllocation = 自分（team 1）の編成（tune は使わない）。
    OnlineHandshake(Role role, const std::string& buildId, const StatusAllocation& myAllocation, const WeaponTuning& tune);
    void update(Transport& t);   // 届いたメッセージを処理し、送るべきものを送る。done・failed のあとは何もしない
    bool done() const;           // 双方の編成が決まって Start を送った（host）/ 受け取った（guest）
    bool failed() const;
    std::string failReason() const;   // failed のときの日本語の理由（Reject を受けたら相手の reason。壊れた・予期しないメッセージは「通信の内容が正しくありません」）
    const BattleConfig& config() const;   // done のとき有効。playersPerTeam=1・allocation[0]=host・allocation[1]=guest・tune=host のもの
    int myTeam() const;          // host=0、guest=1
};
```
- 動き: guest は最初の update で Hello（buildId・自分の編成）を送る。host は Hello を受け取ったら、buildId が自分と違う → Reject（理由「相手のバージョンが違います」）を送って failed。編成が不正（isValidAllocation でない）→ Reject（「編成が正しくありません」）を送って failed。問題なければ config を作って Start を送り done。guest は Start を受け取ったら done、Reject なら failed（理由は reason）。

### 139a の受け入れ条件
1. `encodeFrame` → `FrameReader` で往復する（空の本体・1 バイト・kMaxFrameBytes ちょうどを含む）。1 バイトずつ append しても、まとめて append しても、連続した複数のフレームを順に取り出せる。途中までのフレームは `next` が false。
2. kMaxFrameBytes+1 の本体は `encodeFrame` が空の vector を返す。長さの欄が kMaxFrameBytes を超えるデータを読むと `broken()` が true になり、以後 `next` は false。
3. Hello・Start・Reject の encode → decode が往復で一致する（Start は tune の全項目・allocation・map 寸法・startSpeed）。切り詰め・種別違い・余りバイト・buildId 65 バイト以上・Start の検証違反（playersPerTeam=3、allocation の合計が 100 でない、tune に負の値、map が NaN、startSpeed が範囲外）を拒否し、out は変えない。
4. `OnlineHandshake`（host と guest を `MemoryLink` でつなぎ、交互に update）: 同じ buildId・正しい編成なら両方 done になり、両者の `config()` が一致（`encodeStart` の結果で比較）し、`allocation[0]` が host の編成、`allocation[1]` が guest の編成、tune が host のもの。myTeam は host 0・guest 1。
5. buildId が違うと、host・guest の両方が failed になり、理由に「バージョン」が含まれる。guest の編成が不正でも両方 failed。
6. 握手のあと、同じ `MemoryLink` で `LockstepSession` 2 つを作って 300 ターン進められる（握手の config で作った 2 つの Battle で、tick 数とチェックサムが一致）。
7. 壊れた・予期しないメッセージ（空・未知の種別・host が Start を受け取る・guest が Hello を受け取る）で failed になり、理由が「通信の内容が正しくありません」。failed のあとは update しても何も送らない。

### テスト
- 新規 `tests/test_netproto.cpp`。コマンドは `bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（終了コード 0・`t/out.txt` に全通過）。

### 段階 139 の結果
- 139a（core）: `netproto.h/.cpp`（フレーム・握手）と `tests/test_netproto.cpp`（34 本）。全体 1116 本通過。
- 139b（Windows 専用。この PC ではビルド・動作とも未確認。CI のビルドと実機で確認）: `src/win/net.h/.cpp`（Winsock の `TcpTransport`・`TcpListener`・`TcpConnector`）、出撃準備の ONLINE タブ（IP・ポート・主催・参加・やめる・状況の文）、握手のあとの対戦開始（`startOnlineBattle`・`stepOnline`）。ONLINE 中は一時停止・セーブ・ロード・やり直し・チート・開発の即反映を使えない。
- 参加者（team 1）の視点・選択・レーザー状態は段階 140。今の参加者は、画面の操作が相手の艦隊 id になり、相手側で無視されるので遊べない（主催者側だけ操作できる）。
- 実機で確認すること: ONLINE タブの見た目、同じ PC で 2 つ起動して `127.0.0.1` で主催・参加がつながるか、主催側で操作できるか、片方を閉じたらもう片方がタイトルに戻るか、ファイアウォールの確認が出るか、TORPID ボタンに回数が出ないこと。

---

## 段階 139c: TORPID の迎撃を「ミサイルが敵の艦隊円に入ったら」に変える（ONLINE とは別の規則変更）
ユーザーの回答: 迎撃する円は**艦隊円**（半径 `tune().fleetCircleRadius`、既定 150）、**どの敵旗艦の円でも**迎撃。

### 変更（core）
- 今の迎撃（`moveMissiles` の「狙った分隊が自分の旗艦の視界の円に入っていたらミサイルが消える」）をやめる。
- 新しい迎撃: 毎 tick、ミサイルを動かした**あと**（目標に届いて当たった場合を除く）、ミサイルの位置が「ミサイルを撃った team から見た敵の、生きている旗艦（isFlagship）」の**艦隊円**（距離 ≤ `tune().fleetCircleRadius`、境界を含む）に入っていたら、そのミサイルは消える（`alive=false`。目標には当たらない）。撃った側の旗艦の円・死んだ旗艦の円・分隊の円では消えない。ミサイルを撃った時点で円の中にいたものも、最初の tick に消える。
- イベントを足す: `BattleEventType::MissileIntercepted`。`BattleEvent` に `Vec2 pos{0.0, 0.0}` を足す（消えた位置）。迎撃のイベントは `team` = ミサイルを撃った側の team、`fleetId` = 迎撃した敵旗艦の id、`pos` = ミサイルが消えた位置。
- `orderTorpidAt`（`view.cpp`）の自動選びから「`inOwnFleetCircle` の分隊を外す」処理をやめる（射程内の見える敵分隊すべてへ撃つ）。ロックした分隊を優先する動きは今のまま。
- `Battle::inOwnFleetCircle` の関数自体は残す（挙動は変えない。Battle のミサイル処理では使わなくなる）。
- 発動の消費（1 発動 = 1 回）は今のまま。迎撃で全部消えても回数は戻らない。

### 受け入れ条件（新規 `tests/test_revision67.cpp`。既存で旧迎撃を前提にしたテストは、この仕様に合わせて tester が直す）
1. 敵旗艦の艦隊円の外から撃ったミサイルが、その円に入った tick に消え（`missiles()` の alive が false）、`MissileIntercepted` が 1 つ出る。`pos` は円の中、`fleetId` はその旗艦、`team` は撃った側。狙った分隊は撃破されず `ships` もそのまま。
2. 円に入らない経路のミサイルは、今までどおり届いて分隊を撃破する（`Destroyed`、`relaunchAt` が付く）。
3. 狙った分隊が自分の旗艦の円の外・視界円（半径 200）の中（円の中心から 150 < d ≤ 200）にいるとき、**迎撃されず**撃破される（旧仕様では迎撃されていた）。
4. 狙った分隊が自分の旗艦の艦隊円の中（d ≤ 150）にいるとき、ミサイルは円の縁で消え、分隊は撃破されない。
5. 撃った側の旗艦の艦隊円の中を通っても消えない。死んだ旗艦の円は迎撃しない。敵が複数の旗艦を持つ 3v3 で、狙った分隊の親ではない別の敵旗艦の円に入っても消える。
6. 撃った時点で敵旗艦の円の中にいるミサイルは、最初の tick で消える。
7. `orderTorpidAt` は、自分の旗艦の艦隊円の中にいる敵分隊も撃つ（`fireMissileVolley` の発射数に含まれ、`torpidLeft` は 1 だけ減る）。ロックした分隊を優先する動き、射程・見える条件は今のまま。
8. 決定性: 同じ入力で 2 回やって `snapshot()` が一致する。

### 範囲外（本体が行う）
- 画面と音（`src/win/`）: 迎撃の位置に分隊より一回り小さい撃破エフェクト（半径 8。分隊は 12・旗艦は 24）、音は分隊の撃破と同じ。
- ゲーム説明・DESIGN.md、ml セッション（`TDOS-ml`）への報告（TORPID の規則変更で、CPU の戦い方に影響する）。

### 段階 140 の結果
- `App::humanTeam`（OFFLINE は 0、ONLINE は主催 0・参加 1。`enterBattle` で決め、対戦を出たら 0 に戻す）を作り、`kHumanTeam` の直接参照をすべて置き換えた（`app.cpp`・`render.cpp`）。味方・敵の色、視界、ミニマップ、勝敗の文字（参加者は team 1 が勝てば「勝利」）、クリック・選択・レーザーの自動発射が team 1 でも動く。マップの向きは反転しない（参加者は上側の本拠から始まる）。
- ONLINE で発艦した分隊は 2 ターンあとに出るので、`stepOnline` が増えた艦隊から自分の分隊を見つけて選択する（OFFLINE の発艦と同じ: 最新が主選択、残りは同時操作）。
- 切断・同期のずれ・通信の異常は、139b の `stepOnline` でタイトルへ戻して知らせる。ONLINE 中は一時停止・セーブ・チートを使えない。
- Windows の動作はこの PC では確認できない（CI のビルドのみ）。段階 141 で友達と実機確認する。

---

## 段階 142: 出撃配分のバランス（R3: 防御の効きを強く + 攻撃を頭打ち）
ユーザーの回答: R3 で進める。背景: ml の総当たり（3v3・CPU Lv4・各 160 試合）で攻撃 100 が平均勝率 91.2%、攻撃 0 の配分は 0%、均等（34/33/33）は攻撃 60 以上のほぼ全配分に負けた。

### 新しい火力の式（整数。決定的）
- `int defenseFactorPermille(int defense)`（新規、`sim.h`・`sim.cpp`）: 防御 d を 0..200 に丸め（負は 0）、`k = d / 50`、`lo = 1000 >> k`、`hi = 1000 >> (k + 1)` として `lo - (lo - hi) * (d % 50) / 50`（整数の割り算）。値: 0→1000、20→800、33→670、50→500、60→450、100→250。防御が増えて下がることはあっても上がらない（0..200 で単調に減らない）。
- `laserPerSecond(attack, defense, multiplier)`（既存を変更）: `attack × max(0, 200 − attack) × multiplier × defenseFactorPermille(defense) / 200000`（long long の切り捨て）。例: (100, 0, 10) = 500、(34, 33, 10) = 189、(100, 100, 10) = 125、攻撃 0 は 0、攻撃 200 以上は 0。
- ゲームの既定: `gameDefaultTuning().laserMultiplier = 15`（均等どうしの毎秒火力は 283 のまま、旧式と同じ）。`WeaponTuning{}`（エンジン・テストの基準）の 10 は変えない。
- 設定ファイル: 版を 16 に（`format=16`）。`laserMultiplier` は format ≥ 16 のときだけ読む（古い版に保存された値が新しい既定 15 を隠さないため。既存の「項目ごとの読み込みの版の条件」と同じ書き方）。「未知の将来の版」を表すテストの値は 17 に上げる。
- 1v1 の撃ち合い（速度・移動を無視した毎秒火力の比）の目安: 34/33/33 → 0/0/100 の比が 0.82、20/20/60 → 0/0/100 が 1.05、80/0/20 → 0/0/100 が 0.36。

### 受け入れ条件（新規 `tests/test_revision68.cpp`。火力の数字を固定している既存テストは、意図を保ったまま新しい式に合わせて直す）
1. `defenseFactorPermille` が上の値になる。負の防御は 0 と同じ。0..200 で単調に減らない（増えない）。0 以下にならない。
2. `laserPerSecond` が上の例どおり。攻撃 0 は 0。攻撃 ≥ 200 は 0。
3. 配分の比（`laserPerSecond` を両方向に計算した比 = 左→右 ÷ 右→左）: 34/33/33 vs 0/0/100 が 0.75〜0.90、20/20/60 vs 0/0/100 が 0.90〜1.20、80/0/20 vs 0/0/100 が 0.5 未満、攻撃 0 の配分は攻撃を持つ相手に 0（撃てない）。（配分は 速度/防御/攻撃 の順で、速度は火力の式に入らない。）
4. `gameDefaultTuning().laserMultiplier == 15`、`WeaponTuning{}.laserMultiplier == 10`。
5. 設定: 保存すると `format=16`。`format=15` のファイルに `laserMultiplier=30` があっても無視され既定の値になる。`format=16` で `laserMultiplier=30` なら 30 を読む。
6. 戦闘（`Battle`）で、1 本のレーザーが撃ったときの毎 tick の減り方が新しい式に従う（例: 攻撃 100・防御 0 の側が防御 0 の旗艦を撃つと、速度 0 の旗艦で 1 秒（30 tick）に 500 隻、倍率 10 のとき）。

### 範囲外（本体が行う）
- DESIGN.md・ゲーム説明（`settings_dialog.cpp` のステータス・配分の説明）の更新、ml への報告（CPU の強さ・戦い方に影響）。

### ONLINE の守り固め（段階 141 の前）
- 握手が 15 秒進まないときは、状況の文に理由を出して止める（バージョン違いや別のものとつながった場合）。
- 対戦中に、最後に相手から何かが届いて 0.5 秒たつと、左上に黄色の「通信待ち」を出す。10 秒たつと、通信が止まったとして、メッセージを出してタイトルへ戻る。
- 相手が読まないまま送信のたまりが 1MB を超えたら切る。
- Windows 専用なので、この PC では動作を確認できない（CI のビルドと実機で確認）。

---

## 段階 143: 速度配分の効きを強くする（案 α）
ユーザーの回答: 案 α（移動の効きを 5 倍に）。背景: ml の総当たり（段階 142 のあと）で、速度 0 の「攻防半々」配分が一択になった（0/60/40 が平均 88.8%、速度 60 以上は 38% 以下）。
- 式: `fleetSpeed(level, stat) = clampSpeed(level) × (10 + stat × 0.4) × kSpeedScale`（今は `0.2`）。`kSpeedScale` は 0.46 から **0.33** に。速度配分 34 のときの速さがほぼ同じ（7.728 → 7.788 /レベル）になり、0 は遅く（4.6 → 3.3）、100 は速く（13.8 → 16.5）なる。配分 100 と 0 の比は 3 倍から 5 倍。分隊の速さ（`squadSpeed × fleetSpeed(1, 速度配分)`）、CPU の到達計算（`ai.cpp` の `fleetSpeed` 呼び出し）は関数を通っているので自動で追従する。
- `kSpeedScale` を使う場所はほかに無いことを確かめて直す（`tuning.h` のコメントも新式に）。

### 受け入れ条件（新規 `tests/test_revision69.cpp`。移動の距離を固定数で書いている既存テストは、意図を保ったまま新しい式に合わせて直す）
1. `fleetSpeed(1, 0)` ≈ 3.3、`fleetSpeed(1, 34)` ≈ 7.788、`fleetSpeed(1, 100)` ≈ 16.5、`fleetSpeed(4, 100)` ≈ 66.0、`fleetSpeed(0, 任意)` = 0（許容誤差 1e-9）。`fleetSpeed(1, 100) / fleetSpeed(1, 0)` が 5（許容誤差 1e-9）。速度レベル・配分について単調に増える。
2. 配分 34 のときの 1 レベルあたりの速さが、旧式（`(10 + 34×0.2) × 0.46` = 7.728）の ±2% 以内。
3. `Battle` で、速度配分 0・34・100 の旗艦に同じ移動先を命令して一定 tick 進めた移動距離が、`fleetSpeed(速度レベル, 配分) × tick ÷ kTicksPerSec`（`pace` 1.0）と一致する（既存の移動テストのやり方に合わせる）。
4. 分隊の通常速度（レベル 4 相当 = `squadSpeed`）・集合速度（`kSquadGatherSpeed`）が、配分に応じて同じ係数で変わる（配分 100 の分隊が配分 0 の 5 倍の距離を進む）。
5. 決定性: 同じ入力で 2 回やって `snapshot()` が一致する。

### 範囲外（本体が行う）
- DESIGN.md・ゲーム説明（速度配分の説明）の更新、ml への報告と再測定の依頼。

---

## 段階 144: ONLINE の見え方（自分の IP を表示／参加者は自陣を手前に）
ユーザーの要望: ONLINE 画面で自分の PC の IP が分かるように。参加者側は自分のサイドが手前（画面の下側）に見えるように。

### A. 自分の IP の表示（Windows。本体が行う）
- `net.cpp` に `std::vector<std::string> localIpAddresses()`（`gethostname` + `getaddrinfo` の IPv4。127.* と 169.254.* を除き、重複を除く。`100.` で始まる仮想 LAN のものを先頭に）。
- ONLINE ページに「このPCのIPアドレス」の読み取り専用の欄（選んでコピーできる）。

### B. 画面の 180 度回転（core。tester・implementer に渡す形）
参加者（team 1）は本拠が上側にいる。参加者の画面は、マップを 180 度回して、自陣が下側（手前）に見えるようにする。
```cpp
struct Camera { ...既存...; bool flipped = false; };   // 末尾に追加。true のとき画面を 180 度回す（既存の初期化を壊さない）
Vec2 worldToScreen(const Camera&, Vec2);   // flipped のとき: ((cx - w.x) * zoom + viewW/2, (cy - w.y) * zoom + viewH/2)（中心からのずれの符号を両軸で反転）
Vec2 screenToWorld(const Camera&, Vec2);   // 上の逆変換
void panCamera(Camera&, double dxPixels, double dyPixels);  // 「画面上で (dx, dy) ピクセル分ずらす」の意味を保つ: 実行前に画面の (x, y) にあった世界の点は、実行後に (x − dx, y − dy) に来る（クランプされない範囲で。flipped でも同じ）
void zoomCamera(Camera&, int steps, Vec2 anchorScreen);     // anchor の下の世界の点が動かない（flipped でも同じ）
Vec2 worldToMinimap(Vec2 w, int mmW, int mmH, Vec2 mapSize = {5000.0, 10000.0}, bool flipped = false);   // flipped のとき (mmW − x, mmH − y)
Vec2 minimapToWorld(Vec2 m, int mmW, int mmH, Vec2 mapSize = {5000.0, 10000.0}, bool flipped = false);   // 逆変換（マップ内にクランプは今のまま）
double screenHeading(const Camera&, double heading);        // flipped のとき heading + π（画面上の向き。そうでなければ heading）
```
受け入れ条件（新規 `tests/test_revision70.cpp`）:
1. flipped=false の挙動は今までと同じ（既存テストが通る。`Camera` の既存の初期化形も通る）。
2. flipped=true: 中心の世界の点は画面の中心に写る。中心より右（x が大きい）の世界の点は、画面の左側に写り、下（y が大きい）の点は画面の上側に写る。`screenToWorld(worldToScreen(w)) == w`（許容 1e-9）が両方の向きで成り立つ。
3. `panCamera` と `zoomCamera` が上の意味を、flipped=false・true の両方で満たす（マップの端にクランプされない中央付近の設定で）。
4. `worldToMinimap` / `minimapToWorld` の flipped が、180 度回転（点対称）になり、往復で元に戻る（マップ内の点）。flipped を省いた呼び出しは今までと同じ。
5. `screenHeading`: flipped=false は heading のまま、true は heading + π。

### C. Windows 側（本体が行う）
- `enterBattle` で `app.cam.flipped = (app.humanTeam == 1)`。描画の `cone(..., f.heading)` を `screenHeading(app.cam, f.heading)` に。ミニマップの描画・クリック・視野の四角は flipped を渡す（視野の四角は 2 点の最小・最大を取り直す）。

### 段階 144 の結果
- core: `Camera::flipped`・`worldToScreen`/`screenToWorld`/`panCamera`/`zoomCamera`・ミニマップ変換・`screenHeading`（`tests/test_revision70.cpp`、11 本。全体 1158 本通過）。
- Windows（CI のビルドのみ確認。実機確認待ち）: `enterBattle` で参加者の `cam.flipped = true`、旗艦の向き・ミニマップの描画とクリック・視野の四角を回転に対応。ONLINE ページに自分の IP アドレス（読み取り専用の欄。`localIpAddresses()`）。
- 回転は 180 度（上下と左右の両方が入れ替わる）。
