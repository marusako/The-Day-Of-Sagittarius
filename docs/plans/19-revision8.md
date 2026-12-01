# 段階 30〜31: 修正 8（円と射程・艦隊円の侵入禁止・ミサイル誘導・マップ拡大・画面の整理・チート）

## 段階 30: core（tests/ で検証）
1 マス = `kGridStep` 200（`tuning.h`）。数値は仮で `tuning.h` に集約。
- 円と射程: `kFleetCircleRadius` 100（直径 1 マス）、視界は速度 4 で半径 300・速度 0 で半径 400（`searchRadiusFor(0)==400`、`kSearchSlowBonusPerLevel` = 1/12）、`kShellRange` 500（直径 5 マス）、`kMissileRange` 900（直径 9 マス）。火力・弾速・CT・弾数（20 発）は据え置き。
- マップ `kMapWidth` 4000、`kMapHeight` 8000（基地の y は高さの 10% / 90%）。
- 重ならない規則（`separateFleets`）を撤去し、「自分の分隊以外は、他人の艦隊円（index 1 の生きている艦隊を中心に半径 `kFleetCircleRadius`）の内側に入れない」に置き換える。毎 tick の移動後、円の内側にいたら縁まで放射状に押し出す。主艦隊同士は半分ずつ押し合う（数回反復）。同位置なら id から決まる向き。分隊の発艦位置は、自分の艦隊円の中で他人の艦隊円の外の最初の点（決定論・最大 32 回）。艦隊・分隊同士の重なりは許す。
- ミサイル: `Missile` に `heading`・`lost`・`travelled`。目標が撃った側の視界（`isVisible(m.team, 目標)`）の外に一度でも出たら `lost = true`（以後ずっと）。`lost` の間は 1 tick に回れる角度を `kMissileLostTurnRate`（rad/秒）÷ tick 数に制限して目標へ曲がる。速度 2 以下の艦隊には当たり、速度 4 で動く艦隊は振り切れる（場面をテストで固定し、定数を調整）。`travelled` が `kMissileMaxTravel` を超えたら消える。`lost` でないときは今まで通りの追尾。
- SAVE: `TDOS-SAVE 5`（ミサイル行に `heading`・`lost`・`travelled`。1〜4 は読めない）。
- チート: `setEnemyCheat(false)` は敵（team 1）の各艦隊のミサイルを `kMissilesPerFullFleet`（20）までに切り詰める。`setEnemyCheat(true)` は弾数を変えない。
- 補助関数: `int parentFleetId(const Battle&, int id)`（`view.h`）。id が index 1 ならそのまま、分隊なら同じ team・player の生きている index 1 の id、無効・親が死亡なら -1。

## 段階 31: win（CI のビルドで確認）
- 円は core の定数・関数から描く。グリッドは `kGridStep`。艦隊円は選択中の艦隊（index 1）だけ。分隊のレーザー円・ミサイル円はなし。
- 分隊を操作中の COMMAND: LASER / TORPID / SPEED / DEPLOY / CHANGE と対応キーはすべて親の艦隊（`parentFleetId`）に作用。分隊に作用するのは移動（WAY・左クリック・ミニマップ）と集合（`SquadronGather`）だけ。ボタンの表示は親の艦隊の状態。複数選択は、移動・集合は選択した各艦隊・分隊、そのほかは親の艦隊（重複は 1 回）。
- MAP 左上 6 行: 分隊を操作中は SPEED・MISSILE・LASER を親の艦隊の値で出す。
- マップ上で分隊の HP（隻数）を出さない。
- WAY 矢印: 押したらその方向（端まで）へ移動し続ける。選択の解除・切り替え（その艦隊を停止）、またはマップ上のカーソル操作（左クリック移動・ミニマップ・集合）で止まる。ボタンを押している間だけの方式は廃止。
- チート: `yuki` でウィンドウ。`scan` = 敵と、敵の視界円（赤系の細い実線）を見られる（切り替え）。`warp` = 選択中の艦隊・分隊をクリックした地点へ移す。`hack` = 敵のチートを解除（切り替えではない。`setEnemyCheat(false)`）。空白・不明なコマンドで Enter → ビープなしでウィンドウを閉じる。
- MAP と STATUS に、CONDITION / COMMAND と同じ見た目の枠（見出し帯）を付ける。`lay.map` は枠の内側。
- LOCATION: ミニマップ（1:2）が枠いっぱいに収まるように LOCATION の幅を合わせ、余りを COMMAND に配分。CONDITION・STATUS の高さも調整（COMMAND の幅は下限約 110）。
