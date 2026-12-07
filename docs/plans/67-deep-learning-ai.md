# 67: 深層学習 AI（CPU Lv5）の設計プラン

状態: **案（合意待ち。コードはまだ変えない）**。ブランチ `ml` で進める。

## 目的
CPU Lv4（制約なしの従来の Lv3）より強い CPU Lv5 を、学習で作る。公平のため、Lv5 は人間・Lv4 と同じ「チームから見える情報」だけで判断し、見えない敵の位置などは使わない。

## 現状の確認（コードから）
- `src/core/` の `Battle`（シミュレーション）と `AiRunner`（CPU）は画面に依存しない純粋な C++。乱数と時刻を使わず、同じ状態からは同じ動き。→ **画面なしで高速に何千試合も回せる**。
- AI は `kAiIntervalTicks`（10 tick）ごとに判断し、`Battle` の公開関数（`setDestination`・`fireCannon`・`orderFollow`・`splitSquadron` など）で命令を出す。Lv5 も同じ入口を使えば、ゲームのルールを変えずに済む。
- AI の選択肢は `kAiCount`（setup.h）と `AiRunner` の拡張で増やす（PLAN.md の方針）。セーブは `setup.allyAi/enemyAi` を `kAiCount` で丸めている（save.cpp）。
- この PC には Python3 はあるが、PyTorch は未導入で GPU（nvidia-smi）もない。→ **CPU だけで学習できる小さなモデル**にする。

## 設計の柱
1. **学習は Python、推論はゲーム内の C++**。Windows のゲームに Python は持ち込まない。学習済みの重みを小さなバイナリファイルに書き出し、C++ の素朴な多層パーセプトロン（MLP: 全結合層を重ねた小さなニューラルネット）で推論する。外部ライブラリなし。
2. **高レベルの判断だけを学習する。** 分隊 1 つ 1 つの細かい動き（衝突回避など）は `Battle` に任せる。AI が選ぶのは「この分隊は何をするか」。
   - 行動の候補（Lv4 の原理を部品にする）: 敵旗艦を囲む / 見張る / 見えている敵分隊を追従 / 怪しい地点へ / マップの担当区画を巡回 / 旗艦の目的地（敵本拠・自陣・敵旗艦へ接近）/ レーザーの狙い / TORPID の発射。
   - 旗艦の移動・速度、分隊の出し直しの数も出力に含める。
3. **観測（AI への入力）は固定長のベクトルにする。** チームから見える情報だけ: 自軍の艦隊（位置・HP・隻数・役割・向き）、見えている敵（位置・HP）、最後に見た敵旗艦の位置と経過時間、撃たれた向きの記録、マップを粗く区切った格子ごとの「最後に見てからの時間」、経過 tick。艦隊の並びは id 順ではなく、旗艦からの距離順などで並べて不変にする。
4. **学習は 3 段階。**
   - (a) 模倣学習（behavior cloning）: Lv4 の判断を記録して、同じ観測から同じ行動を出すように教師あり学習する。まず「Lv4 と互角の Lv5」を作る。
   - (b) 強化学習で伸ばす: Lv4 と対戦させ、勝敗を報酬にして方策を改善する。自己対戦（過去の自分との対戦）も混ぜる。
   - (c) 評価: 下記の固定の対戦表で勝率を測り、Lv4 に勝ち越したものだけを Lv5 として採用する。
5. **評価の物差しを最初に作る。** 勝率が測れないと、強くなったか分からない。

## 評価（受け入れ基準）
- 対戦表: 1v1・3v3 で、Lv1〜4 との総当たり。先手・後手（陣地の左右）を入れ替え、出撃配分（攻撃/防御/速度）を数種類にして N 試合ずつ。
- 指標: 勝率、引き分け（25 分で決着しない）の割合、平均決着時間。
- 採用条件の案: Lv4 に対して 1v1・3v3 とも勝率 60% 以上、かつ引き分けが Lv4 同士より増えない。数値は P0 の結果を見てから確定する。

## 段階（P0 から順に、各段階の終わりで合意を取る）
| 段階 | 内容 | 成果物 |
|---|---|---|
| P0 | 画面なしの対戦ハーネスと評価表。Lv1〜4 の総当たり勝率を出す | `tools/` の実行ファイルと結果の記録。**既知の「3v3 で決着しない」問題の大きさもここで数字になる** |
| P1 | 観測と行動の入口（`AiRunner` の判断を「観測 → 行動の列」に分けて、ログに書ける形にする）。挙動は変えず、既存テストが全部通ること | リファクタリング + テスト |
| P2 | Lv4 のデータ収集と模倣学習（Python）。重みの書き出し形式と C++ の推論を作り、Python と C++ の出力が一致するテストを書く | `tools/ml/`、重みファイル、一致テスト |
| P3 | Lv5 としてゲームに組み込む（`kAiCount` を 5、名前、セーブの丸め、設定画面）。Lv5 = 模倣版で互角であること | 出撃準備で選べる CPU Lv5 |
| P4 | 強化学習で改善し、採用条件を満たすまで繰り返す | 重みの更新と評価結果 |
| P5 | `docs/cpu-principles.md` に Lv5 の節を追加し、β版の説明に反映 | 文書 |

## P0 の詳細（対戦ハーネスと評価表）

### 実測（2026-12-07、g++ -O2、Lv4 同士、味方の player 1 は動かない今の状態）
| 編成 | 結果 | tick | 時間 |
|---|---|---|---|
| 1v1 | 敵の勝ち（味方の旗艦が動かないため） | 11,696 | 0.10 秒 |
| 3v3 | 25 分で引き分け | 45,000 | 7.6 秒 |
| 5v5 | 25 分で引き分け | 45,000 | 26.9 秒 |

この PC は 16 コアなので、試合を並列に回せば評価表は数分で作れる。

### 分かった問題
`AiRunner::update` は味方（team 0）の player 1 を「人間」とみなして必ず飛ばす。このままでは 1v1 の CPU 同士の対戦ができず、3v3・5v5 でも味方が 1 人欠けた状態になる。これまでの「CPU 同士の対戦」も、この状態で測っていた可能性がある（推測。根拠: 今のテストのハーネスは `AiRunner::update(b)` を呼ぶだけ）。

### 外から見える形
1. **`AiRunner` に、味方の player 1 も CPU に任せる切り替えを足す**（`src/core/ai.h`）
   - `void setAllyLeadCpu(bool on);`。既定は false で、ゲームの動きは変わらない。
   - true のとき、`update` は team 0 の player 1 も、`allyAi` の Lv の CPU として判断する（team 0 の player 2 以降と同じ扱い）。`humanControlled` に 1 が入っていれば、今までどおり旗艦には何もしない。
2. **対戦 1 試合を回す関数**（新しいファイル `src/core/match.h` / `match.cpp`）
   ```cpp
   struct MatchSpec {
       int playersChoice = 0;  // 0:1v1 / 1:3v3 / 2:5v5
       int level[2] = {3, 3};  // team ごとの CPU の Lv の番号（0 = Lv1 … 3 = Lv4。範囲外は丸める）
       StatusAllocation allocation[2] = {{34, 33, 33}, {34, 33, 33}};  // team ごと。不正なら {34,33,33}
       int maxTicks = 25 * 60 * kTicksPerSec;  // これを過ぎたら引き分けで打ち切る
   };
   struct MatchResult {
       int winner = -1;   // 0 / 1 / -1（打ち切りの引き分け）
       int ticks = 0;     // 決着した、または打ち切った時点の tick 数
       int flagshipsAlive[2] = {0, 0};  // 終了時に生きている旗艦の数（team ごと）
   };
   MatchResult runMatch(const MatchSpec& spec);
   ```
   - 本番の対戦開始（`startBattle`）と同じ条件にする: 調整値は `gameDefaultTuning()`、ミサイル間隔は既定の設定の値（`defaultSettings().missileInterval * kTicksPerSec / 10`。いまは 10 秒 = 300 tick）。
   - 両チームの全 player が CPU（`setAllyLeadCpu(true)`）。乱数を使わないので、同じ `MatchSpec` からは必ず同じ結果になる。
3. **2 つの Lv の対戦成績を集める関数**（同じ `match.h`）
   ```cpp
   struct PairingResult {
       int games = 0;
       int winsA = 0, winsB = 0, draws = 0;
       long long totalTicks = 0;  // 全試合の tick の合計（平均の決着時間に使う）
   };
   // levelA と levelB を、allocations の全組み合わせ（A の配分 × B の配分）× 陣地の入れ替え（A が team 0 / team 1）で戦わせる。
   // games = allocations.size()^2 × 2。
   PairingResult runPairing(int playersChoice, int levelA, int levelB,
                            const std::vector<StatusAllocation>& allocations, int maxTicks);
   ```
4. **評価表のツール**（新しいファイル `tools/arena.cpp`。ゲームには入れない）
   - `arena <1v1|3v3|5v5> [maxMinutes]`: Lv1〜4 の全組み合わせ（同じ Lv 同士を含む 10 通り）を `runPairing` で回し、表（A の Lv、B の Lv、試合数、A 勝、B 勝、引き分け、平均決着秒）を標準出力に Markdown の表で出す。
   - 配分は 4 通り（`{34,33,33}`・`{30,30,40}`・`{20,30,50}`・`{40,40,20}`。並びは速度・防御・攻撃）。1 組あたり 4×4×2 = 32 試合。
   - 組み合わせごとに `std::thread` で並列に回す（外部ライブラリは足さない）。
   - CMake には別ターゲット `tdos_arena` として足す（Windows のゲームのビルドとは別）。

### 受け入れ条件
- `setAllyLeadCpu` を呼ばない `AiRunner` は、今と全く同じに動く（既存の 991 テストが全部通る）。
- `setAllyLeadCpu(true)` のとき、1v1 で味方の旗艦にも CPU の命令（行き先）が出る。`humanControlled` に 1 を入れると出ない。
- `runMatch` は同じ `MatchSpec` で 2 回呼ぶと同じ結果になる。
- `runMatch` は `maxTicks` を超えて回らない（打ち切りなら `winner == -1` かつ `ticks == maxTicks`）。決着したら `winner` は 0 か 1、`flagshipsAlive` の負けた側は 0。
- `runMatch` の `level` を入れ替えると、各 team に入れた Lv の CPU が動く（例: 片方を Lv1 にすると、その team の各 player の艦隊（旗艦を含む）の数は、どの時点でも Lv1 の上限 `cpuUnitLimit(1)` を超えない。もう片方を Lv4 にすると、その数を超える player が出る）。
- `runPairing` の `games` は `allocations.size()^2 × 2` で、`winsA + winsB + draws == games`。同じ Lv 同士は、A と B を入れ替えても勝ち数が入れ替わるだけ。
- 評価表（1v1・3v3）の結果を、このプランの「P0 の結果」に記録する。

### 細かい決め（tester の質問への答え）
- `runMatch` のループは「`winner < 0` かつ tick 数 < `maxTicks` の間、AI の判断 → `tick()`」。決着した tick がちょうど `maxTicks` なら決着を優先する。`ticks` は終わったときの `Battle::tickCount()`。
- `maxTicks <= 0` なら 1 tick も進めず、`winner = -1`・`ticks = 0` を返す。
- 不正な配分 = `isValidAllocation` が false のもの。`level` は 0〜`kAiCount-1` に丸める。
- `flagshipsAlive` は `index == 1`（旗艦）で生きている艦隊の数。
- 艦隊数の上限はテストの自前のループ（`SetupConfig` + `setAllyLeadCpu(true)`）で確かめてよい。`runMatch` に観測用のフックは足さない。
- 「旗艦に命令が出る」= 判断のあとに `Fleet::hasDest` が true になること。

### テストのコマンド
```sh
g++ -std=c++17 -O2 -Isrc src/core/*.cpp tests/*.cpp -o <scratchpad>/tdos_tests && <scratchpad>/tdos_tests
```
新しいテストは `tests/test_match.cpp`（名前は `match_` で始める）。この PC には cmake がないので g++ で直接ビルドする（CI は cmake）。

## P0 の結果（2026-12-07）
`arena 1v1`（11 秒）と `arena 3v3`（約 10 分）。配分 4 通り × 陣地の入れ替えで 1 組 32 試合。

### 1v1
| A の Lv | B の Lv | 試合数 | A 勝 | B 勝 | 引き分け | 平均決着秒 |
|---|---|---|---|---|---|---|
| Lv1 | Lv1 | 32 | 16 | 16 | 0 | 275.6 |
| Lv1 | Lv2 | 32 | 3 | 29 | 0 | 301.9 |
| Lv1 | Lv3 | 32 | 16 | 16 | 0 | 230.8 |
| Lv1 | Lv4 | 32 | 9 | 23 | 0 | 247.9 |
| Lv2 | Lv2 | 32 | 16 | 16 | 0 | 240.0 |
| Lv2 | Lv3 | 32 | 11 | 21 | 0 | 239.9 |
| Lv2 | Lv4 | 32 | 16 | 16 | 0 | 224.7 |
| Lv3 | Lv3 | 32 | 16 | 16 | 0 | 228.5 |
| Lv3 | Lv4 | 32 | 16 | 16 | 0 | 228.5 |
| Lv4 | Lv4 | 32 | 16 | 16 | 0 | 226.2 |

### 3v3
| A の Lv | B の Lv | 試合数 | A 勝 | B 勝 | 引き分け | 平均決着秒 |
|---|---|---|---|---|---|---|
| Lv1 | Lv1 | 32 | 16 | 16 | 0 | 305.2 |
| Lv1 | Lv2 | 32 | 32 | 0 | 0 | 293.5 |
| Lv1 | Lv3 | 32 | 13 | 19 | 0 | 411.0 |
| Lv1 | Lv4 | 32 | 12 | 4 | 16 | 947.7 |
| Lv2 | Lv2 | 32 | 16 | 16 | 0 | 395.2 |
| Lv2 | Lv3 | 32 | 9 | 23 | 0 | 328.0 |
| Lv2 | Lv4 | 32 | 25 | 7 | 0 | 386.9 |
| Lv3 | Lv3 | 32 | 0 | 0 | 32 | 1500.0 |
| Lv3 | Lv4 | 32 | 3 | 14 | 15 | 919.5 |
| Lv4 | Lv4 | 32 | 16 | 16 | 0 | 405.4 |

### 読み取り
- **1v1 は Lv がほとんど効かない。** Lv3 と Lv4 で勝敗が変わった試合は 0（決着の tick が数十〜100 ずれるだけ）。勝敗はほぼ配分と陣地で決まる。
- **同じ Lv・同じ配分の 1v1 は 4 試合とも team 0 が勝つ**（陣地の有利不利。原因は未調査）。評価は陣地を入れ替えるので打ち消される。
- **3v3 の膠着は Lv3 同士で起きる**（32 試合すべて引き分け）。Lv4 同士はすべて決着する。
- **強さが Lv の順になっていない**（3v3 で Lv1 が Lv2 に全勝、Lv2 が Lv4 に 25 勝 7 敗）。Lv4 は最強ではない。
- 学習の速さ: 1v1 は 1 試合 0.1 秒前後、3v3 は決着すれば数秒、引き分けは約 8 秒。

### ML1 のあと（ml 側の修正 1。味方の旗艦が止まる不具合とレーザーの並び順を直した）
1v1 の表は勝敗が変わらなかった。3v3 は引き分けが 0 になった。

| A の Lv | B の Lv | 試合数 | A 勝 | B 勝 | 引き分け | 平均決着秒 |
|---|---|---|---|---|---|---|
| Lv1 | Lv1 | 32 | 16 | 16 | 0 | 305.2 |
| Lv1 | Lv2 | 32 | 32 | 0 | 0 | 293.5 |
| Lv1 | Lv3 | 32 | 13 | 19 | 0 | 305.5 |
| Lv1 | Lv4 | 32 | 22 | 10 | 0 | 312.1 |
| Lv2 | Lv2 | 32 | 16 | 16 | 0 | 298.8 |
| Lv2 | Lv3 | 32 | 9 | 23 | 0 | 328.0 |
| Lv2 | Lv4 | 32 | 26 | 6 | 0 | 310.8 |
| Lv3 | Lv3 | 32 | 16 | 16 | 0 | 332.6 |
| Lv3 | Lv4 | 32 | 18 | 14 | 0 | 333.1 |
| Lv4 | Lv4 | 32 | 16 | 16 | 0 | 292.7 |

3v3 は大将（player 1 の旗艦）が沈んだ側の負け。Lv1 対 Lv2 の 2 試合を調べると、最初に沈んだのは負けた側の大将で、勝った側のほうが敵旗艦にレーザーを当てた時間が長かった（60 秒対 40 秒・26 秒）。分隊が多いと敵を早く見つけ、大将が先に近づいて集中して撃たれる、と推測している（未検証）。今の CPU には大将を守る考えがない。

### 試したが採用しなかった案: 大将を射程の外に下げる（2026-12-07）
3v3・5v5 で、大将（player 1 の旗艦）は味方の旗艦が残っている間、敵旗艦へ射程の 1.6 倍までしか近づかない、を作業用のコピーで試した。
- 同じ決まりどうしの評価表は Lv1 対 Lv2 が 21-11、Lv1 対 Lv4 が 13-19 になったが、Lv1 対 Lv3 が 22-10 に悪化し、Lv の順はそろわなかった。
- 今の CPU との直接対戦（同じ Lv、配分 4×4 × 陣地入れ替えの 32 試合）は、Lv1 16-16、Lv2 18-14、Lv3 10-22、Lv4 16-16。強くならない。
- 推測: 大将が狙われるのは確かだが、下げると味方の火力が 1 隻分減って差し引きで得にならない（未検証）。

### 次の判断への影響（案）
- Lv5 の採用条件は「Lv4 に勝ち越す」でなく「**Lv1〜4 の全部に勝ち越す**」にする。
- 学習と評価は、Lv が効く **3v3 を主**にする。1v1 は配分の影響が大きいので補助にする。
- 模倣の手本を Lv4 だけにするかは、P1 の前に決める（Lv2 のほうが 3v3 では強い）。

## P0b: CPU の改良を比べる道具（2026-12-07、ユーザーが選択）

CPU を改良したとき「強くなったか」を、推測でなく直接対戦で決めるため、チームごとに CPU の試し用の設定を変えて戦わせられるようにする。Lv5 の採用判定にも同じ物差しを使う。

### 外から見える形
1. **CPU の試し用の設定**（`src/core/ai.h`）
   ```cpp
   struct CpuOptions {
       int unitLimit = 0;                 // 旗艦を含む艦隊の合計の上限。0 なら Lv の既定（cpuUnitLimit）。1〜40 に丸める
       double leaderStandoffRatio = 0.0;  // 0 なら無効。>0 のとき、3v3・5v5 の大将（player 1 の旗艦）は、ほかの味方の旗艦が
                                          // 生きている間、敵旗艦へレーザー射程 × この値までしか近づかない（ふだんは射程 × 0.9）
   };
   ```
   - `void AiRunner::setTeamOptions(int team, const CpuOptions& o);`（team は 0 か 1。範囲外は無視）
   - 何も設定しない（すべて既定値）と、今と全く同じに動く。分隊の役割（攻撃用 = 分隊の 1/3）は上限から今と同じ式で決まる。
   - 中身はあとから増やしてよい（増やすときも既定値は「今と同じ」）。
2. **`MatchSpec` に `CpuOptions options[2];`**（team ごと）を足し、`runMatch` が `setTeamOptions` で渡す。
3. **一般化した対戦成績の関数**（`src/core/match.h`）
   ```cpp
   struct Contender {
       int level = 3;       // 0 = Lv1 … 3 = Lv4
       CpuOptions options;  // 既定なら今の CPU
   };
   PairingResult runPairing(int playersChoice, const Contender& a, const Contender& b,
                            const std::vector<StatusAllocation>& allocations, int maxTicks);
   ```
   - 既存の `runPairing(int, int levelA, int levelB, ...)` は、既定の `CpuOptions` で新しいほうを呼ぶだけにする（結果は今と同じ）。
4. **評価表のツールに直接対戦を足す**（`tools/arena.cpp`）
   - `arena duel <1v1|3v3|5v5> <Lv 1〜4> <A の設定> <B の設定> [maxMinutes]`
   - 設定は `unitLimit=10,leaderStandoff=1.6` のような「名前=値」をカンマでつないだ文字列。`-` なら既定（今の CPU）。知らない名前はエラー（終了コード 2）。
   - 出力は 1 行の Markdown の表（A の設定、B の設定、試合数、A 勝、B 勝、引き分け、平均決着秒）。配分 4 通り × 陣地の入れ替えの 32 試合。
   - 既存の `arena <1v1|3v3|5v5> [maxMinutes]` はそのまま。

### 受け入れ条件
- 既定の `CpuOptions` を渡しても渡さなくても、`runMatch` の結果が同じ（既存の全テストが通る）。
- `unitLimit` を設定した team の各 player の艦隊数（旗艦を含む）は、どの時点でもその値を超えず、分隊を出し直してその値まで増える。設定しない team は Lv の既定のまま。
- `leaderStandoffRatio` を設定した team の 3v3 では、大将は、ほかの味方の旗艦が生きていて敵旗艦の位置が分かっている間、CPU の判断で敵旗艦（分かっているもの）へ `laserRange × ratio` より近い行き先を与えられない。1v1 では効かない。
- `runPairing` の `Contender` 版で A と B が全く同じなら `winsA == winsB`。A と B を入れ替えると勝ち数が入れ替わる。
- 既存の `runPairing(int, int, int, ...)` は、`Contender` 版に既定の設定を渡したときと同じ結果。

### 細かい決め（tester の質問への答え）
- 「敵旗艦の位置が分かっている」は CPU の記憶（最後に見た位置）を含む。テストは「見えている間」だけ確かめればよい。
- 距離を守る相手は、CPU が狙う 1 隻（見えているものを優先し、その中で大将に近いもの）だけ。テストは「大将にいちばん近い、見えている敵旗艦」で確かめる。
- 大将がすでに `laserRange × ratio` より近いときは、とどまらず、その敵旗艦から `laserRange × ratio` 離れた点（大将の側）へ下がる。
- 確かめるのは CPU の判断の直後（`update` が判断した tick。`tickCount % kAiIntervalTicks == 0` のときの `update` の直後）の行き先と、その時点の敵旗艦の位置。判断と判断の間は敵が動くので確かめない。
- `unitLimit` が 0 以下は既定（Lv の上限）、1〜40 の外は丸める（0 だけは既定の意味）。負の値は既定として扱う。

### テスト
新しいテストは `tests/test_match_options.cpp`（名前は `matchopt_` で始める）。コマンドは P0 と同じ。

### P0b で分かったこと（2026-12-07）
- Lv の強さの順が逆さまに見えたのは、強さの差ではない。遠回りの向きと量を決める値（`detourSeed`、`src/core/ai.cpp`）に両チームの Lv の番号が混ぜてあり、Lv を変えると通る道が変わって、その当たり外れで勝敗が決まっていた。作業用のコピーで Lv を外すと、3v3 の 10 組はすべて 15〜17 勝の五分になった。
- 分隊の数（上限 10・15・20）を変えても、3v3 はほぼ五分（Lv1・Lv4 とも）。Lv1〜4 の本当の強さの差はほとんどない。
- 上限を 21 以上にすると分隊を 1 隻も出せない（`splitSquadron` は player ごとの `kMaxFleets` = 20 を超える数を頼まれると全部断る）。試し用の設定だけで起きる。
- 32 試合は決定的なので道の種類が少なく、1 つの道の当たり外れが表全体をゆがめる。

## P0c: 物差しを道の当たり外れに強くする（2026-12-07、ユーザーが選択）

### 外から見える形
1. **遠回りの値から Lv を外す**（`detourSeed`）。ふつうのゲームでも、CPU の道は Lv で変わらなくなる。
2. **道の種（seed）**: `AiRunner::setRouteSeed(unsigned seed)` を足す。`detourSeed` にこの値を混ぜる。既定は 0（ゲームは 0 のまま）。
3. **`MatchSpec` に `unsigned routeSeed = 0;`** を足し、`runMatch` が `setRouteSeed` で渡す。
4. **`runPairing` の 2 つの版の最後に `int seeds = 1`**（既定 1）を足す。種 0〜seeds-1 ごとに今の総当たりを回す。`games = allocations.size()^2 × 2 × seeds`。seeds が 1 未満なら 1。
5. **arena**: `arena <1v1|3v3|5v5> [maxMinutes] [seeds]` と `arena duel ... [maxMinutes] [seeds]`。seeds の既定は 4（1 組 128 試合）。
6. **`CpuOptions::unitLimit` の丸めを 1〜`kMaxFleets`（20）にする**（21 以上で分隊が出なくなるのを防ぐ）。

### 受け入れ条件
- Lv だけが違う 2 つの CPU（試し用の設定は既定）で、同じ配分・同じ種の対戦をすると、両チームの CPU の遠回りの値が Lv に依らない。テストでは「Lv1 対 Lv1・Lv2 対 Lv2・Lv3 対 Lv3 で（Lv4 は動きそのものが違うので比べない）、分隊の上限が同じになるよう `unitLimit` を合わせると、試合の結果（勝者と決着 tick）が一致する」で確かめる。
- `routeSeed` を変えると、少なくとも 1 つの配分の組で試合の結果（勝者か決着 tick）が変わる（種が効いている）。
- `routeSeed` が 0 で、Lv 以外の条件が同じなら、`runMatch` は何度呼んでも同じ結果（決定的）。
- `runPairing(..., seeds)` の試合数は `allocations.size()^2 × 2 × seeds`。A と B が全く同じなら `winsA == winsB`。
- `unitLimit` に 21 以上を渡すと 20 として扱い、分隊を出す（艦隊数は 20 まで増える）。
- 既存のテストのうち、遠回りの道に依る数値を確かめているものが落ちたら、本体が理由を確かめてから直す。

### テスト
新しいテストは `tests/test_match_seed.cpp`（名前は `matchseed_` で始める）。`matchopt_` の上限 40 のテストは 20 に直す。コマンドは P0 と同じ。

### P0c の結果（2026-12-07。main の段階 129 まで取り込み済み、TORPID の射程 250）
3v3、配分 4 通り × 陣地の入れ替え × 種 4 = 1 組 128 試合（16 コアで約 5 分）。

| A の Lv | B の Lv | 試合数 | A 勝 | B 勝 | 引き分け | 平均決着秒 |
|---|---|---|---|---|---|---|
| Lv1 | Lv2 | 128 | 58 | 70 | 0 | 329.0 |
| Lv1 | Lv3 | 128 | 57 | 71 | 0 | 326.1 |
| Lv1 | Lv4 | 128 | 57 | 71 | 0 | 326.1 |
| Lv2 | Lv3 | 128 | 61 | 67 | 0 | 328.5 |
| Lv2 | Lv4 | 128 | 66 | 62 | 0 | 328.7 |
| Lv3 | Lv4 | 128 | 64 | 64 | 0 | 326.9 |

（同じ Lv どうしはすべて 64-64。）逆さまの順は消えたが、差は最大でも 57:71（勝率 55%）と小さい。Lv3 と Lv4 は区別がつかない。

### 段階 133 のあとの表と、分隊の張り付きの測定（2026-12-07）
- 分隊の速度を 4（艦隊の最速と同じ）にした段階 133 のあとの 3v3（1 組 128 試合）。同じ Lv どうしは 64-64。ほかは Lv1 対 Lv2 が 74:54、Lv2 対 Lv4 が 55:73 などで、最大 58%。Lv の順は一貫せず（Lv1 が Lv2 に勝ち、Lv2 が Lv4 に負ける）、ほぼ雑音の範囲。時間制限（10 分）には届かず、全試合が約 330 秒で決着する。
- CPU の分隊が自分の旗艦の近く（250 以内）にいる数（3v3、CPU どうし、10 秒ごとの標本の平均）: Lv1 は 9 隻中 0.2 隻、Lv3・Lv4 は 19 隻中 0.5 隻。いまの CPU の分隊は旗艦に張り付いておらず、マップに散っている。逆に、敵旗艦から 250 以内にいる分隊は平均 1 隻（最大 7 隻）。「全分隊が艦隊に張り付いて TORPID 1 回で全滅」は、CPU どうしの対戦では起きていない。
- 張り付きが起きるのは、発艦の直後（親の旗艦の周りに出る）か、人間が旗艦を操作して近づいたときと推測（未確認）。

## P0d: main の段階 134・135 に CPU を合わせる（2026-12-07、ユーザーが選択した「判断の速さで Lv の差を作る」の前に、CPU が壊れないようにする）

main の規則変更で、今の CPU は次の 2 つが困る。測定（3v3 の Lv3 どうし）: 接触の 5 秒ほどで、3 隻の旗艦の TORPID 30 回のうち 18 回を使った（1 回の発動は何発撃っても 1 回と数える。補充なし）。再発艦は、撃破された枠が戻る 20 秒の間は枠の分だけ失敗する。

### 外から見える形
1. **再発艦の数を、入る分に合わせる**（`AiRunner::act`。既定の動きとして直す。Lv1 の上限 10 では影響が小さく、上限 20 の Lv3・Lv4 で効く）
   - 出す数 = `min(上限 − 生きている艦隊の数, kMaxFleets − 生きている艦隊の数 − Battle::pendingSlots(team, player))`。1 未満なら出さない。
   - 受け入れ条件: 3v3 の Lv3・Lv4 どうしの対戦で（測ると、実際に破れるのは Lv4 の約 7000 tick 以降。Lv3 は回帰用）、AI の判断の直後（`tickCount % kAiIntervalTicks == 0` の `update` の直後）、旗艦が生きている各 player について、生きている艦隊の数（旗艦を含む）≥ `min(上限, kMaxFleets − pendingSlots)`。いまの CPU は、枠が戻るまで 1 隻も出せず、この条件を破る場面がある（落ちることを確かめる）。
2. **TORPID を温存する試し用の設定**（`CpuOptions`）
   ```cpp
   int torpidMinTargets = 0;  // 射程内（ふだんの迎撃の範囲）の敵分隊がこの数に満たないとき、撃たない。0 と 1 は「1 隻でもいれば撃つ」（今と同じ）
   int torpidTargetCap = 0;   // 1 回の発動で撃つ敵分隊の最大数。0 はロック上限（WeaponTuning::lockSquadMax）。>0 なら 1〜kMaxFleets に丸める
   ```
   - `torpidTargetCap` が 1 以上なら、`lockSquadMax` より大きくても、その数（上限 `kMaxFleets`）まで撃つ（`fireMissileVolley` が `lockSquadMax` で切るなら、その切りを超えられるようにする。超えられないときは止まって報告）。
   - どちらも既定（0）なら今と同じ動き。`fireMissiles` に team の設定を渡す形に直す（`runAutoFire` は人間側の自動射撃なので、既定のまま）。
   - 受け入れ条件: 射程内に敵分隊が 1 隻だけのとき、`torpidMinTargets = 2` の team の旗艦は撃たず（`torpidLeft` が減らない）、2 隻以上いれば撃つ（`torpidLeft` が 1 減る）。`torpidTargetCap = 1` のとき、射程内に 3 隻いても 1 発発動で撃つ発数は 1 発（ふだんは 2 発）。観測のしかたはテストの側で決めてよい（外から見えないときは、見えない旨を報告）。
3. **`arena duel` の設定**に `torpidMinTargets=N`、`torpidTargetCap=N` を足す。

### テスト
新しいテストは `tests/test_cpu_torpid.cpp`（名前は `cputorpid_` で始める）。コマンドは P0 と同じ。

### P0d の結果（2026-12-07。段階 135 まで取り込み済み）
- 3v3 の評価表: 同じ Lv どうしは 64-64。ほかは最大でも Lv2 対 Lv4 の 57:71（56%）で、Lv の差は雑音の範囲。
- TORPID の温存（Lv4 どうし、128 試合）: `torpidMinTargets=2` は 63:65、`=3` は 61:67、`=4` は 61:67、`torpidTargetCap=1` と `=6` はどちらも 64:64（既定どうしと平均決着秒まで同じ）、`minTargets=3,cap=6` は 61:67。差なし。TORPID の撃ち方は、いまの対戦の勝敗にほとんど効いていない。
- 勝敗を決めているものの測定（Lv4 どうし、配分 16 通り、種 0 と 1）: 種 0 では team 1 が 16 戦中 10 勝、種 1 では team 0 が 16 戦中 16 勝（配分が同じ {34,33,33} どうしでも team 0 が勝つ）。遠回りの種で、どちらが勝つかがほぼ決まる。種が 4 通りでは雑音が大きく、5% 程度の差は見えない。検出するには、種を 16 以上（1 組 512 試合、約 4 倍の時間）に増やす必要がある。

### 種 16 と分隊の数の測定（2026-12-07）
3v3 の Lv4 どうし、1 組 512 試合（種 16）:

| A の設定 | B の設定 | A 勝 | B 勝 |
|---|---|---|---|
| 既定 | 既定 | 256 | 256 |
| torpidMinTargets=3 | 既定 | 252 | 260 |
| torpidTargetCap=1 | 既定 | 254 | 258 |
| unitLimit=10 | 既定（20） | 267 | 245 |

分隊の数だけを変える（256 試合、種 8、Lv4 の既定の 20 隻と対戦）:

| A の上限 | A 勝 | B 勝 | 引き分け |
|---|---|---|---|
| 1 | 1 | 249 | 6 |
| 2 | 44 | 211 | 1 |
| 3 | 69 | 186 | 1 |
| 4 | 80 | 175 | 1 |
| 6 | 121 | 135 | 0 |
| 8 | 114 | 142 | 0 |

読み取り: 分隊が少ないと大きく負けるが、8〜10 隻で頭打ちになる（それ以上は勝率が上がらない）。Lv1〜4（10・15・20 隻）の差が出ない理由は、増えた分隊の使い道がない（見張りは敵旗艦 1 隻につき 2 分隊、攻撃用は敵旗艦を囲む、陣形用は巡回）ため。TORPID の撃ち方は、差が出ない。**CPU を強くする余地は、小さな調整ではなく、分隊の使い方そのもの**にある。Lv5（学習）の目標も、ここを狙う。

## P1: 観測と命令の記録（2026-12-07。推奨の方針で着手）

挙動は一切変えず、あとで学習の材料にできる形（観測のベクトルと、CPU が出した命令の記録）を作る。測定（P0d）から、学習の狙いは「分隊の使い方」。ここではその材料だけを作る。

### 外から見える形（`src/core/ai.h`）
1. **命令の記録**
   ```cpp
   enum class AiCommandKind { Destination, Speed, Pace, Follow, Missile, Cannon, Split };
   struct AiCommand {
       int tick;      // 命令を出した tick（Battle::tickCount()）
       int team, player;
       int fleetId;   // 命令を受けた艦隊（Missile は撃つ旗艦、Split は親の旗艦）
       AiCommandKind kind;
       double x = 0, y = 0;  // Destination の行き先。ほかは 0
       int arg = 0;          // Speed: レベル / Follow: 追う艦隊の id / Cannon: 狙う艦隊の id / Split: 出す数 / Missile: 撃った分隊の数 / ほかは 0
       double value = 0;     // Pace: 速さの倍率。ほかは 0
   };
   void AiRunner::setCommandLog(std::vector<AiCommand>* log);  // nullptr なら記録しない（既定）
   ```
   - `AiRunner` が `Battle` に命令を出すたびに（成功・失敗にかかわらず、出した呼び出しの 1 回につき 1 件）、`log` の末尾へ足す。`Missile` は `fireMissileVolley` を呼んだとき（targets が空でないとき）、`arg` は targets の数。
   - 既存の呼び出し（`setDestination`・`setSpeed`・`setPace`・`orderFollow`・`fireMissileVolley`・`fireCannon`・`splitSquadron`）の 1 つ 1 つに対応する。
2. **観測のベクトル**
   ```cpp
   constexpr int kObsSquads = 19;
   constexpr int kObsEnemies = 20;
   constexpr int kObservationSize = 4 + 3 * kObsSquads + 3 * kObsEnemies;  // 121
   std::vector<double> observe(const Battle& b, int team, int player);     // 長さは常に kObservationSize
   ```
   - `[0]` = `tickCount / (kTimeLimitSeconds × kTicksPerSec)`、`[1]` = 自分の旗艦の x / `mapW`、`[2]` = y / `mapH`、`[3]` = 旗艦の `torpidLeft` / `WeaponTuning::torpidCount`（torpidCount が 0 なら 0）。旗艦が沈んでいるときは `[1]`〜`[3]` は 0。
   - 続く `3 × kObsSquads` = 自分の（同じ team・player の）生きている分隊を、旗艦に近い順に最大 19 隻。1 隻につき（旗艦との差 dx / `mapW`、dy / `mapH`、1.0）。足りない分は 0 で埋める。
   - 続く `3 × kObsEnemies` = チームから見えている（`Battle::isVisible(team, id)`）敵の艦隊（旗艦と分隊）を、自分の旗艦に近い順に最大 20 隻。1 隻につき（旗艦との差 dx / `mapW`、dy / `mapH`、旗艦なら 1.0・分隊なら 0.5）。足りない分は 0 で埋める。見えていない敵は一切入らない。旗艦が沈んでいるときは、基準を (0, 0) とみなさず、敵の欄はすべて 0。
   - 距離が同じ艦隊は id の小さい順。

### 受け入れ条件
- 記録の有無で、`runMatch` の結果（勝者・tick）が変わらない（既存の全テストが通る）。3v3 の Lv4 どうしの 1 試合で、記録が空でなく、`tick` が単調に増えない箇所がなく（同じ tick は可）、7 種の命令がすべて現れる（長さが足りなければ試合を長くしてよい）。
- 観測: 長さが常に `kObservationSize`。同じ状態で呼べば同じ値。見えていない敵の位置を変えても観測は変わらず、見えている敵を動かすと変わる。分隊・敵の欄は旗艦に近い順で、足りない分は 0。旗艦が沈んだ player の観測は、`[0]` 以外が 0。
- `AiCommand::kind` ごとの引数の意味が上の表のとおり（`Destination` は行き先の x・y、`Split` は出した数、など）。

### P1 の細かい決め（tester の質問への答え）
- dx・dy は「相手（自分の分隊・敵）の位置 − 自分の旗艦の位置」を `mapW`・`mapH` で割った値。
- `observe` の player は `Fleet::player`（1 始まり）と同じ。旗艦が沈んだ player は、同じ player の生きている分隊がいても `[0]` 以外が 0。
- 敵の欄の上限 20 は、見えている艦隊（旗艦と分隊）の合計で数える。
- 命令の値の範囲: `Destination` の x・y はマップの中、arg は 0。`Speed` の arg は 0〜`kMaxSpeed`。`Pace` の value は 0 以上 1 以下（行き先に着いているときは 0 を渡す既存の挙動をそのまま記録する）。`Missile`・`Split` の arg は 1 以上。`Follow`・`Cannon` の arg は 0 以上。種に関係ない引数は 0。`AiCommand::tick` は `update` を呼んだ時点の `tickCount()`。
- 7 種のうち 3v3 の Lv4・9000 tick に出ない種があれば、実装は止まって報告する（本体が試合の長さか、種の扱いを決める）。

### テスト
新しいテストは `tests/test_ai_trace.cpp`（名前は `aitrace_` で始める）。コマンドは P0 と同じ。

## 決めておく点（案）
- 重みファイルは `assets/` に置き、リポジトリにコミットする（数十〜数百 KB に収める）。
- 学習の乱数はポリシーの探索ノイズだけ。ゲーム本体（`Battle`）には乱数を入れない（決定性を守る）。推論は決定的に（探索ノイズなし）。
- 学習用ツールは Windows 版ゲームのビルドに含めない（CMake で別ターゲット）。
- 個人情報や PC のユーザー名の絶対パスをファイル・ログ・重みのメタデータに入れない。
- CPU Lv1〜4 の挙動は変えない。

## リスク
- 試合 1 回の長さ（最大 25 分 = 数万 tick）と 3v3 の艦隊数で、学習に必要な試合数を回し切れない恐れ。→ P0 で 1 試合の実測時間を測ってから学習の規模を決める。
- Lv4 が決定的なので、模倣だけでは「Lv4 の癖」を覚えるだけになる恐れ。→ 出撃配分・開始位置を変えてデータを多様にする。
- 引き分けが多いと報酬が薄い。→ 報酬に「敵旗艦への HP 差」などの途中経過を足す。
- 依存の導入（PyTorch または numpy）が必要。→ P2 の前に、ユーザーに入れてよいか確認する。

## 取り消し
この文書だけの変更なので、削除すれば元に戻る。

## P1 の結果（2026-12-07）

- `AiCommand` の記録（`AiRunner::setCommandLog`）と `observe()`（121 次元）を実装した。記録を付けなくても動きは変わらない（既存テスト 1083 件が全部通る）。
- 7 種の命令（Destination・Speed・Pace・Follow・Missile・Cannon・Split）が、CPU どうしの試合で全部出ることを確かめた。
- 決めたこと: `Pace` の value は、行き先に着いているときに既存の挙動が 0 を渡すので、0 以上 1 以下とし、そのまま記録する（挙動は変えない）。
- 次は P2（記録した観測と命令から学ぶ）。学ぶ前に、PyTorch を入れる前に C++ のパラメータ探索（進化的手法）で足りるかを検討して、ユーザーに提示する。

## P2: 方策（小さな MLP）と C++ の進化的探索（2026-12-07、ユーザーが選択。PyTorch は使わない）

設計の柱 1 の「学習は Python」を、**学習も C++**（進化的探索 = ES）に変える。理由: この PC に PyTorch・GPU がなく、試合のシミュレーションが C++ にあるため。重みのファイルと推論は元の計画のまま。模倣学習は、Lv1〜4 に強さの差がなく真似る価値がないため行わない（最初から勝敗を報酬にする）。

### 方策の役割
分隊 1 隻ごとに、行動の型（モード）を 1 つ選ぶ。選ぶのは共有の 1 つの MLP。
- モード 0: 今の CPU の判断のまま（何も上書きしない）
- モード 1: 見えている敵分隊のうち、いちばん近いものを追従する（`orderFollow`）
- モード 2: 敵旗艦へ向かう（見えていればその位置、見えなければ最後に見えた位置。どちらも分からなければ上書きしない）
- モード 3: 自旗艦の近くへ戻る（旗艦の位置を行き先にする）
上書きは、CPU が分隊に指示を出したあとに、その分隊へ 1 回だけ行う。ユーザーが指示中（`ordered`）の分隊、旗艦には上書きしない。

### 外から見える形（`src/core/policy.h`・`policy.cpp`）
```cpp
constexpr int kSquadFeatures = 4;  // 分隊の特徴: 旗艦との差(dx/mapW, dy/mapH)、いちばん近い見えている敵分隊との差(dx/mapW, dy/mapH。見えなければ 0, 0)
constexpr int kPolicyInput = kObservationSize + kSquadFeatures;  // 125
constexpr int kPolicyModes = 4;
struct Policy { std::vector<int> layers; std::vector<double> weights; };  // layers = {kPolicyInput, 中間層..., kPolicyModes}
int policyWeightCount(const std::vector<int>& hidden);                  // 重みとバイアスの総数
Policy makePolicy(const std::vector<int>& hidden, const std::vector<double>& weights);  // 数が合わなければ、足りない分は 0、余りは捨てる
std::vector<double> policyForward(const Policy&, const std::vector<double>& input);    // 中間層は tanh、出力は線形。入力の長さが違えば 0 で埋める/切る
int policyMode(const Policy&, const std::vector<double>& input);        // 出力の最大の添字。同点なら小さい方
bool savePolicy(const std::string& path, const Policy&);
bool loadPolicy(const std::string& path, Policy&);                      // 壊れた/短い/層が合わないファイルは false で、引数を変えない
// AiRunner
void setPolicy(int team, const Policy* p);   // nullptr（既定）なら今までどおり。p は呼び出し側が持ち続ける
```
- 重みの並び: 層ごとに「出力 × 入力」の行列（行優先）、続けて出力のバイアス。
- ファイル: 先頭に 4 バイトの印 `TDPL`、層の数、各層の大きさ、重み（double、リトルエンディアン）。
- 分隊の特徴は `observe()` と同じ視点（チームから見える情報だけ）で作る。

### 受け入れ条件
1. 重みがすべて 0 の方策は、方策なしと全く同じ試合になる（モード 0 の同点）。
2. `policyForward` は決定的で、重みと入力が同じなら同じ出力。中間層なし（直結）と 1 層の手計算と一致する。
3. `savePolicy`→`loadPolicy` で重みが完全に同じになる。壊れたファイルは false で、引数は変わらない。
4. 出力のバイアスでモードを固定した方策（例: モード 1 のバイアスだけ大きい）をつけると、`Follow` の命令が増える（記録で確かめる）。モード 3 では、分隊の行き先が自旗艦の位置になる。
5. 方策をつけた試合も決定的（同じ条件で同じ結果）。方策を team 0 にだけつけても、team 1 の動きの仕組みは変わらない。
6. 既存の全テストが通る。

### 探索の道具（`tools/evolve.cpp`、テストの外）
- 進化戦略（ES）: 重みの平均 μ を持ち、ノイズ ε_i（i=1..N、対称にして ±）を足した方策を、固定の相手（Lv4 と、Lv4 の別の遠回りの種）と対戦させ、勝ち=1・引き分け=0.5・負け=0 の平均を適応度とする。適応度の順位で μ を更新する。16 スレッドで並列。
- 使い方: `evolve <1v1|3v3> <世代数> <集団の大きさ> <出力ファイル> [中間層の大きさ=16]`。
- 結果は `arena` と同じ物差し（種 16・512 試合）で、Lv4 との勝率を測る。**採用は P4 の条件（Lv4 に 60% 以上）**。

### テスト
`tests/test_policy.cpp`（`policy_` で始まる名前）。コマンドは今までと同じ。

### P2 の細かい決め（tester の質問への答え）
- 方策による上書きは、CPU の通常の命令と同じ `setCommandLog` に、同じ tick・`team`・`player`・`fleetId` であとから追記する。
- モード 3 の `Destination` の x・y は、その時点の自旗艦（`index==1`）の `pos` と同じ値にする。
- ファイルのヘッダの整数は 32 ビットのリトルエンディアン（`TDPL`、層の数、各層の大きさ、続けて double の重み）。入力の大きさが 125 でない、出力の大きさが 4 でない、重みの数が合わないファイルは `loadPolicy` が false を返す。
- `policyForward` の出力の長さは、最後の層の大きさ（4）。
