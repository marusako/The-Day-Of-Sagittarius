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

## 段階 21: win の外から見える形（テストなし、CI でビルド確認）

core は段階 20 で完了（`Fleet::heading`/`gathering`、`orderGather`、`orderGatherFor`/`orderMoveFor`/`setSpeedFor`/`orderTorpidFor`/`orderCannonFor`、`followFleet`、`Action::SquadronGather`、`kSquadronUnit=500`）。ここでは `src/win` だけを変える。core・tests は触らない。

1. **出撃条件（screens.cpp）**: 暫定で複製した `normalizeAllocation`（static）を削除。スライダー（トラックバー 0..100）は他の 2 つを動かさない。合計（速度+防御+攻撃）が 100 でなければ「出撃」ボタンを無効（`EnableWindow(false)`）にし、合計表示は「合計 N」。100 でないときは赤字で「100 にしてください」。100 ならボタン有効。`isValidAllocation`（core）を使う
2. **艦アイコンの向き（render.cpp）**: `cone` を任意角（`Fleet::heading`。画面座標で右 0、下が +π/2）に。艦隊アイコンとミニマップの三角形が heading を向く（先端が進行方向）。敵の「下向き固定」は廃止し、味方・敵とも heading を使う
3. **「A-B」ラベル**: 各艦隊のアイコンのそばに `fleetLabel(player, index)`（例 "1-1"）を小さく表示（味方は青系、敵は赤系の薄い色）。画面外では描かない
4. **MAP 左上の情報（render.cpp の drawMap 内）**: 操作中の艦隊について、経過時間（今の表示）・「SPEED n」（速度レベル）・「MISSILE n」（ミサイル残弾）・「LASER ∞」を縦に並べる。チート表示の位置とぶつからないよう調整
5. **ボタンの押し込み（render.cpp / app）**: LASER / TORPID / DEPLOY / CHANGE を押している間、くぼんだ見た目（暗い塗り＋枠を内側へ 1px・文字を 1px ずらす）。`App` に `pressedButton`（-1=なし。ボタン番号）を持たせ、左ボタン押下でセット、離す・キャプチャ喪失で解除。実際の動作は押した瞬間に 1 回（今まで通り）
6. **キー（app.cpp）**: Q=砲撃（`Action::Cannon`）、G=分隊集合（`Action::SquadronGather`）は設定どおり。G は、グループ（下記 8）が空なら選択中の艦隊だけ、あれば `選択中 + グループ` を `orderGatherFor` に渡す（主艦隊が含まれていれば全分隊）。設定ダイアログのキー一覧（settings_dialog.cpp）のラベルは core の `actionLabel` に従い、「次の艦隊」の行が残っていないこと
7. **視点固定 C**: `lockMain` の追従先を「操作中の艦隊（`app.selected`）」にする（`followFleet`）。`selected` が無効（死亡など）なら旗艦、それも無ければ何もしない。分隊を選んでいればその分隊を追う。ステータス表示の「視点固定」の文言があれば「視点固定」のまま
8. **複数操作（グループ）**: `App` に `std::vector<int> group`（主選択 `selected` 以外に追加で操作する艦隊の id。死んだ艦隊は毎 tick 取り除く）。CONDITION の行を**右クリック**: その艦隊が `selected` でも group でもなければ group に追加、すでに group にいれば外す（`selected` と同じ艦隊を右クリックしたときは何もしない）。CONDITION の行を**左クリック**: `selected` をその艦隊にして group を空にする（解除）。MAP・ミニマップの左クリックでの選択変更・Tab の切替・出撃（`showScreen`）でも group を空にする。命令の適用先は `targets = [selected] + group`: 左クリックの移動先（ドラッグ追従を含む）、ミニマップのクリック移動、数字キー/SPEED ボタンの速度、E/TORPID のミサイル、Q/LASER の砲撃、G の集合は、`orderMoveFor` / `setSpeedFor` / `orderTorpidFor` / `orderCannonFor` / `orderGatherFor` で targets 全員へ。移動先は全員同じ点。描画では group の艦隊にも選択と同じ黄枠、CONDITION の行も黄枠
9. **MOVE の矢印 WAY**: 視点移動ではなく、targets の移動。`wayDir` の間、毎 tick、targets それぞれの位置から該当方向（上=y−、下=y+、左=x−、右=x+）へ 600 進んだ点（マップ内にクランプ）を移動先にする（`orderMoveFor` ではなく、各艦隊へ個別の座標が要るので `Battle::setDestination` を各艦隊に使ってよい）。押している間ボタンは点灯、離したら止まらず目的地へ向かう（最後に置いた移動先で確定）。`panByKeys` の `wayDir` 合成は削除（WASD/矢印キーの視点移動は残す）
10. **MAP の右クリックでつかんで視点移動**: MAP 領域内で右ボタンを押したまま動かすと、カメラが逆向きに動く（つかんで引きずる感覚）。`WM_RBUTTONDOWN` で `SetCapture`・つかみ開始位置のワールド座標を保存、`WM_MOUSEMOVE` で、そのワールド点が常にカーソル下になるようカメラ center を更新（`view.h` の視点の制限に収める。`centerCamera` を使う）、`WM_RBUTTONUP` / `WM_CAPTURECHANGED` で解除。戦闘外の右クリック（「戻る」）は今のまま。つかみ中は `lockMain` を解除してよい
11. **チートウィンドウ（cheat_window.cpp）**: 入力欄 1 つだけの小さなダイアログ（幅 120×高さ 22 程度・画面中央・タイトルバーは残す）。説明文・メッセージ欄・「実行」「閉じる」ボタンを廃止。Enter で実行（見えない既定ボタン IDOK を残す。サイズ 0 や非表示でよい）、Esc で閉じる。不明なコマンドは入力を全選択して `MessageBeep(MB_ICONEXCLAMATION)`。`showCheatWindow` の戻り値・呼び出し側は変えない
12. **暫定コードの後片付け**: app.cpp の `followFlagship` 置き換えの暫定（旗艦を探す for）と、`SquadronGather` の「選択中の 1 隻だけ」の暫定を、上記の本実装に置き換えて残骸を残さない。保存/ロード（セーブ）で `selected` を復元した場合も group は空
