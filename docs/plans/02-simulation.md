# 段階 2: core シミュレーション

全体は `00-overall.md`、前段階は `01-foundation.md`。Win32・描画は触らない。数値は旧版動画から読めないものが多いので **推測の初期値**で、`src/core/tuning.h` の定数に集約する。

## 外から見える形
ヘッダ `src/core/sim.h`（名前空間 `tdos`、`rules.h` を include）。tuning 定数は `src/core/tuning.h`（`constexpr`）。

### 定数（tuning.h）
`kTicksPerSec=30; kMapWidth=2000.0; kMapHeight=4000.0; kSearchRadius=300.0; kMissileRange=500.0; kMissileSpeed=200.0; kMissileHitRadius=6.0; kMissilesPerFullFleet=30;`

### 型
- `struct Vec2 { double x; double y; };`
- `struct Fleet { int id; int team; int player; int index; int ships; Vec2 pos; Vec2 dest; bool hasDest; int speedLevel; int missiles; bool alive; };`  
  team は 0（味方）/1（敵）、player と index は 1 始まり。ラベルは `fleetLabel(player, index)`。旗艦は index==1。id は生成順の通し番号で、死んでも変わらない（vector から消さない）
- `struct Missile { int team; Vec2 pos; int targetFleetId; bool alive; };`
- `struct BattleConfig { int playersPerTeam = 1; StatusAllocation allocation[2] = {{34,33,33},{34,33,33}}; };`  playersPerTeam は 1/3/5 を想定。範囲外は 1〜5 に丸める

### 自由関数
- `double fleetSpeed(int speedLevel, int speedStat)` : 1 秒あたりの移動距離。level 0 なら 0、level に比例、speedStat が大きいほど速い（単調増加）、level は clampSpeed で丸める。具体値は `level * (10.0 + speedStat * 0.2)`
- `int missileDamage(int attackStat, int defenseStat)` : 1 発で減る隻数。attack が増えると増え、defense が増えると減る（どちらも単調）、常に 1 以上。具体値は `max(1, 300 * (50 + attackStat) / (50 + defenseStat))`（整数計算）
- `int initialMissiles(int ships)` : `max(1, ships * kMissilesPerFullFleet / kFleetShips)`（ships<=0 は 0）

### class Battle
- `explicit Battle(const BattleConfig&)`
  - 各 team に playersPerTeam 人、各 player が index 1 の艦隊を 1 つ持つ。ships=15000、missiles=30、speedLevel=4、hasDest=false、alive=true
  - 味方(team 0)は下側（y=3600）、敵(team 1)は上側（y=400）。同じ team の player は x を等間隔（`kMapWidth * p / (N+1)`、p は player 番号）に並べる
  - 艦隊 id は team 0 の player 順→ team 1 の player 順
- `void tick()` : 1/30 秒進める。順序は 移動 → ミサイル移動と命中 → 勝敗判定
  - 移動: hasDest の艦隊が `fleetSpeed` で dest へ。dest に届く 1 tick なら dest に着地して hasDest=false。位置は常にマップ内（0..kMapWidth, 0..kMapHeight）にクランプ
  - ミサイル: 目標艦隊の現在位置へ `kMissileSpeed` で追尾。距離が `kMissileHitRadius` 以下（または 1 tick で届く）で命中し、目標の ships を `missileDamage(発射側 team の attack, 目標側 team の defense)` だけ減らす。ships<=0 で alive=false。目標が先に死んでいたらミサイルも消える（alive=false）
  - 勝敗: ある team の「リーダー艦隊（player 1 の index 1）」が死ぬか、全艦隊が死んだら、その team の負け
- `const std::vector<Fleet>& fleets() const`, `const std::vector<Missile>& missiles() const`（生きているものだけでなく全部。Missile は alive=false を残してよい）
- `int tickCount() const`, `int elapsedSeconds() const`（tickCount / kTicksPerSec）
- `bool setDestination(int fleetId, Vec2 dest)` : 生きている艦隊のみ true。dest はマップ内にクランプして保存し hasDest=true
- `bool setSpeed(int fleetId, int level)` : 生きている艦隊のみ true。clampSpeed して保存
- `bool isVisible(int viewerTeam, int fleetId) const` : 自分の team の艦隊は常に true（alive なら）。敵艦隊は、viewerTeam の生きている艦隊のどれかから `kSearchRadius` 以内（以下）にいれば true。死んだ艦隊は false
- `int nearestVisibleEnemy(int fleetId) const` : fleetId の艦隊から kMissileRange 以内で、見えている（isVisible）最も近い敵の艦隊 id。いなければ -1
- `bool fireMissile(int fleetId, int targetFleetId)` : 発射側が alive で missiles>0、目標が敵 team の alive で isVisible かつ kMissileRange 以内のとき、missiles を 1 減らし Missile を追加して true。それ以外は false で何も変えない
- `bool splitSquadron(int fleetId, int shipsEach, int count)` : 親艦隊から shipsEach 隻の分隊を count 個切り出す。条件: 親が alive、shipsEach>0 かつ kSquadronUnit の倍数、count>=1、`shipsEach*count < 親の ships`（親に最低 1 隻残す）、その player の生きている艦隊数 + count <= kMaxFleets。成功すると新艦隊を count 個（同 team・player、index はその player の既存最大 index+1 から連番、親と同じ位置・speedLevel、hasDest=false、missiles は `min(親の missiles, initialMissiles(shipsEach))`）作り、親の ships と missiles をその分減らして true。失敗は false で何も変えない
- `int winner() const` : -1=継続中、0 または 1=勝った team。両方が同じ tick で負けたら -1 にせず 0 を返す（味方側優先）
- 勝敗が決まった後も tick() は呼べるが、状態は変えなくてよい

## 受け入れ条件
- 上のとおりに動く。境界: fleetSpeed(0,*)=0、setSpeed(…,9)→4、split で 700×2、親が足りない／700 の倍数でない／20 艦隊超え、発射の失敗条件（弾切れ・見えない・射程外・味方）、dest 到達、マップ外 dest のクランプ、リーダー撃破で winner
- Linux の g++ で `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` がビルドでき、全テストが通る（cmake が無い環境のため。CMake の `tdos_core` は `src/core/*.cpp` を GLOB する）
- src/core に Win32 や新しい依存を入れない

## テストの動かし方
`g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp -o build_t && ./build_t`（出力ファイルは scratchpad 等に置く）。CI では cmake/ctest。

## 決めたこと（tester 報告への回答）
- `fleets()[i].id == i`（id は vector の添字）。分隊は末尾に追加
- Missile の発射位置は発射艦隊の位置。座標は double（許容誤差 1e-6）
- 分隊を切り出しても親の hasDest・dest は保つ
- 艦隊が死んだら ships<=0 かつ alive=false。ミサイルは alive=false で missiles() に残してよい
- 敵（team 1）は自動で動かず撃たない（AI は段階 5）
- 20 艦隊の上限は player ごとの生きている艦隊数
- isVisible に不正 id を渡したら false
