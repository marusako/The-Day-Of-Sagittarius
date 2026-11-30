# 段階 5: 旧型 AI と長門モード

全体は `00-overall.md`。原作: コンピ研は不正をし、長門は全分隊を同時に操作できる。旧版動画: 長門モード =「敵のズルと隠しコマンド」。AI の挙動の数値は推測の初期値（tuning.h に集約）。

## core の外から見える形
### `tuning.h` に追加
`constexpr int kAiIntervalTicks = 10; kAiScoutCount = 3;`（`kAiScoutShips` は `kSquadronUnit` と同じ 700 を使う）

### `sim.h`（Battle の拡張。既存の挙動は変えない）
- `BattleConfig` の末尾に `bool enemyCheat = false;`
- enemyCheat が true のとき（長門モードの「敵のズル」）:
  - team 1 の初期ミサイルは各艦隊 `initialMissiles(ships) * 2`（旗艦なら 60）。分隊切り出しの割り当ては従来どおり
  - `isVisible(1, id)` は、team 0 の生きている艦隊すべてに対して true（射程は別。`fireMissile` の射程 kMissileRange は従来どおり）。`isVisible(0, …)` は従来どおり
  - false のときは完全に従来どおり

### `src/core/ai.h`（新規、`sim.h` と `setup.h` を include）
- `void runAi(Battle& b, int team, int player)` : 旧型 AI の 1 回分の判断。次のとおり
  1. (team, player) の生きている艦隊がなければ何もしない
  2. その player の生きている艦隊が旗艦(index 1)のみで、旗艦の ships が `(kAiScoutCount + 1) * kSquadronUnit` 以上なら `splitSquadron(旗艦, kSquadronUnit, kAiScoutCount)` で偵察分隊を出す
  3. 生きている各艦隊について:
     - 速度: 分隊(index>=2)は 4、旗艦は 2 を `setSpeed`
     - 攻撃: `nearestVisibleEnemy` があり `missiles>0` なら `fireMissile`（1 回の呼び出しで 1 艦隊 1 発まで）
     - 移動: team から見えている敵（`isVisible(team, 敵id)` が true の生きている敵艦隊）がいれば、その艦隊から最も近い見えている敵の現在位置を `setDestination`（旗艦も同じ）。見えている敵がいなければ、分隊(index>=2)は敵の本拠 y（team 0 なら 400、team 1 なら 3600）、x = `kMapWidth * k / (kAiScoutCount + 1)`（k = ((index-2) % kAiScoutCount) + 1）の点へ `setDestination`。旗艦は目的地を変えない
- `class AiRunner { public: explicit AiRunner(const SetupConfig&); void update(Battle&); };`
  - update は毎 tick 呼ぶ。`b.tickCount() % kAiIntervalTicks != 0` なら何もしない
  - 該当 tick では、敵 AI として team 1 の全 player(1..N、N は `playersFromChoice(playersChoice)`) に `runAi`、味方 AI として team 0 の player 2..N に `runAi`（player 1 は人間なので触らない）。AI の種類 (`allyAi`/`enemyAi`) は今は 1 種類のみなので無視してよい

### `view.h`（追加）
- `int pickPlayerFleet(const Battle&, int team, int player, const Camera&, Vec2 screenPos, double radiusPx = 16.0)` : `pickFleet` と同じだが (team, player) の艦隊だけが対象
- `int nextPlayerFleetId(const Battle&, int team, int player, int currentId)` : `nextFleetId` と同じだが (team, player) の生きている艦隊だけを id 順で巡回。current が (team, player) の生きている艦隊でなければ最初の 1 つ。いなければ -1
- 長門モード用の一括命令（戻り値は命令が成功した艦隊の数）:
  - `int orderAllDestination(Battle&, int team, int player, Vec2 dest)` : (team, player) の生きている艦隊すべてに `setDestination`
  - `int orderAllSpeed(Battle&, int team, int player, int level)`
  - `int orderAllTorpid(Battle&, int team, int player)` : 各艦隊に `orderTorpid`（撃てた数を返す）

### `setup.h`（変更）
- `toBattleConfig` が `enemyCheat = nagatoMode` を設定する

## Win32 側（`src/win/`、テスト不可）
- 出撃時に `AiRunner` を作って `App` に持ち、対戦 tick の直前（`Battle::tick` の前）に `update(battle)` を呼ぶ
- 人間は味方 player 1 のみ操作する。選択・クリック判定・Tab 巡回・CONDITION の一覧は `pickPlayerFleet` / `nextPlayerFleetId` と player 1 の艦隊に限定する（味方 AI の艦隊は少し薄い青で描画するが選択不可）
- 長門モード（`nagatoMode` が true）のとき、Ctrl を押しながらの右クリック＝全艦隊を同時に移動（`orderAllDestination`）、Ctrl+数字＝全艦隊の速度（`orderAllSpeed`）、Ctrl+TORPID（T）＝全艦隊発射（`orderAllTorpid`）。非長門モードでは Ctrl は今までどおり単独操作
- 長門モードのとき、画面左上の「経過」の行の下に「長門モード」と一行出す（仮素材）

## 受け入れ条件
- Linux: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` で全テスト通過（警告なし）
- CI（windows-latest）で `tdos.exe` がビルドでき ctest が通る
- 既存テストは変えない（BattleConfig の追加メンバは末尾・既定 false のため既存コードは通る）
- core に Win32 を入れない

## 決めたこと（tester 報告への回答）
- enemyCheat の分隊のミサイル: 切り出しは従来どおり `min(親の missiles, initialMissiles(shipsEach))`（cheat の倍化は初期値のみ。親から減らす分も従来どおり）
- `nearestVisibleEnemy` は従来どおり射程 kMissileRange 内かつ見えている敵のみ。AI は `nearestVisibleEnemy` が -1 なら撃たない
- 見えている敵が複数のとき距離が同じなら id の小さい方を選ぶ
- `pickPlayerFleet` は `pickFleet` と同じ除外規則（team 1 を選ぶ場合は見えていない艦隊を除く、死んだ艦隊を除く）
- `runAi` は存在しない team / player では何もしない（例外なし）
