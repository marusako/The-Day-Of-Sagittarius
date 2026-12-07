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
