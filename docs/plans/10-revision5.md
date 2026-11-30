# 修正 5（段階 20: core / 段階 21: win）

段階 20 は core（`src/core`、OS 非依存）だけ。テストは `tests/` に書く。段階 21 は win 側（テストなし、CI でビルド確認）。

テストのコマンド: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp -o <出力先>/t && <出力先>/t`（警告なし・失敗 0）。

## 段階 20: core の外から見える形

### 1. 分隊の単位と初期弾数
- `kSquadronUnit`（`rules.h`）を 700 → 500。分隊の隻数は 500 の正の倍数のみ（今までと同じ規則で単位だけ変わる）。既定の分隊設定（`app.h` の 700 隻・1 分隊）は win 側で 500 にする（段階 21）
- `initialMissiles(ships)`（`sim.cpp`）: `ships < kMissileMinShips`（`tuning.h`、1000）なら 0。それ以上は従来どおり `max(1, ships*30/15000)`（1000 隻→2、1500→3、15000→30）
- 分隊の弾は従来どおり `min(親の弾, initialMissiles(分隊の隻数))` を親から移す。500 隻の分隊は 0 発。分隊発進で親の弾が減るのは移した分だけ
- 敵の 2 倍規則（nagato モード）は今のまま

### 2. 艦隊の向き（heading）
- `Fleet::heading`（double、ラジアン。ベクトル (cos, sin) が画面座標の向き。y は下向き正）。初期値は味方（team 0）が上向き = `-π/2`、敵（team 1）が下向き = `+π/2`
- `moveFleets` で、その tick に移動した艦隊は heading を `atan2(移動ベクトル.y, .x)` に更新。移動しなかった（目的地なし・到着済み）艦隊は変えない
- 分隊が発進したとき、分隊の heading は親の heading を引き継ぐ

### 3. 初期配置
- プレイヤー番号 p（1 始まり）、人数 n。中心 c=1000、間隔 d=2000/(n+1)、k = p/2（整数除算。p=1..5 で 0,1,1,2,2）。p=1 は x=1000（大将は中央）。p が偶数なら x=c−k·d、奇数（p≥3）なら x=c+k·d。例: n=3 → p1:1000, p2:500, p3:1500。n=5 → p1:1000, p2:1000−333.33, p3:1000+333.33, p4:1000−666.67, p5:1000+666.67
- y は従来どおり（味方 3600、敵 400）。チームごとに同じ規則を使う

### 4. 分隊集合（orderGather）
- `Fleet::gathering`（bool、既定 false）。`bool Battle::orderGather(int fleetId)`: 対象が生きた自分側の分隊（index ≥ 2）で、同じ team・player の主艦隊（index==1）が生きていれば `gathering=true` にして true。主艦隊が死んでいる・対象が主艦隊・死んでいる場合は false で何も変えない
- `gathering` 中の分隊は、毎 tick、`dest` を主艦隊の現在位置に更新し `hasDest=true` にして移動する（速度は通常どおり）
- 主艦隊との距離が `kMergeRadius`（`tuning.h`、30）以下になったら合体: 主艦隊の隻数に `min(分隊の隻数, 15000 − 主艦隊の隻数)` を足し、ミサイルも同じ比率ではなく**全弾**を足す（`missiles` は単純加算）。分隊の隻数がすべて入れば分隊は消滅（`alive=false`）。入りきらなかった分は分隊に残り、`gathering` は解除（主艦隊が満杯なので近くにとどまる）。入った分だけミサイルを移す（全部入ればすべて、一部なら分隊の弾×入った隻数/元の隻数を切り捨てで主艦隊へ）
- `setDestination`（移動命令）など、プレイヤーの移動命令で `gathering` は解除される。主艦隊が死んだら `gathering` は解除される（その場で止まる）
- 主艦隊が合体した直後の隻数が 15000 を超えることはない

### 5. ビュー層（view.*）
- `void orderGatherFor(Battle&, const std::vector<int>& fleetIds)`: 主艦隊が含まれていれば、同じ team・player の全分隊に `orderGather`。分隊だけなら、その分隊（複数可）に `orderGather`
- `int followTargetId(...)` は作らず、既存の `followFlagship` を `followFleet(Camera&, const Battle&, int fleetId, ...)` に置き換える（引数の形は `followFlagship` に準じる。対象の艦隊が見つからなければ何もしない）。`followFlagship` は削除
- `orderMoveFor` / `setSpeedFor` / `orderTorpidFor` / `orderCannonFor`（それぞれ既存の単体版の複数版。`const std::vector<int>& fleetIds` を受け取り、各艦隊へ単体版を適用）。単体版は残す
- `fleetLabel(player,index)`（例 "1-1"）は変更なし

### 6. CPU の砲撃
- `runAi`（`ai.cpp`）: 射程 `kShellRange` 内に見える敵がいて、`cannonCooldown==0` なら `fireCannon` で最寄りの見える敵へ撃つ。旗艦・分隊とも。ミサイルとは独立（ミサイル 0 発でも撃つ）
- 分隊の CPU 行動は、ミサイル 0 発でも進行できること（弾 0 でハングしない）
- 人間側の自動砲撃は今回は入れない（`runAutoFire` は従来どおりミサイルのみ）

### 7. 設定（settings.*）
- `Action::NextFleet` を削除し、`Action::SquadronGather`（既定キー G=0x47）を追加。`Action::Cannon` の既定キーを Q（0x51）に。`kActionCount` は 16 のまま。`SwitchMain`=Tab, `LockMain`=C などは変更なし
- 保存形式 `format=5`。5 未満・不明はキー配置を既定にする（今までの 4 への仕組みと同じ）。保存ファイルのキー名は既存の命名規則に従う（`SquadronGather` など、既存の他のアクションと同じ形式）

### 8. セーブ（save.*）
- `TDOS-SAVE 3`。`fleet` 行に `heading`・`gathering`（0/1）を追加して往復できる。旧版（`TDOS-SAVE 2`）は読めない扱い（既存の旧版の扱いと同じメッセージ）。`BattleSnapshot` の検証: `heading` が NaN/inf なら不正

### 9. 出撃条件・配分（rules.*）
- 合計が 100 でない配分は出撃できない。win 側が `isValidAllocation` を使う。`normalizeAllocation` は使わなくなるので、関数と、その関数だけを試すテストは削除する（`isValidAllocation` のテストは残す）

## あいまい点の決め方（本体の決定）
- 集合の合体距離 30・ミサイルの移し方（上記）は仮の値
- CPU の砲撃のあと、AI 同士の決着時間が変わる。既存の決着系テストが落ちたら、**テストの期待をむやみに緩めず**、`tuning.h` の数値で調整する方針を報告に書く

## tester 報告への回答（決定）
- `followFleet(Camera&, const Battle&, int fleetId)`。`orderMoveFor(Battle&, ids, Vec2)` / `setSpeedFor(Battle&, ids, int)` / `orderTorpidFor(Battle&, ids)` / `orderCannonFor(Battle&, ids, int targetId)`（戻り値なし）。単体版は既存名のまま残す
- `Action::SquadronGather` は `NextFleet` があった添字 14、`Cannon` は 15
- 合体は 10 tick 以内でよい。`orderGather` の敵側分隊は不問。`nextPlayerFleetId`・`orderAllTorpid` は残す
