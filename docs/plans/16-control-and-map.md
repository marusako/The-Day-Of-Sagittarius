# 段階 26: 操作範囲（味方 CPU への指示）とマップ拡大

## core
1. 戦場: `kMapWidth` 3000、`kMapHeight` 6000（縦横比 1:2 のまま）。新定数 `kEnemyBaseY = kMapHeight * 0.1`（600）、`kAllyBaseY = kMapHeight * 0.9`（5400）。初期位置（味方 y=kAllyBaseY、敵 y=kEnemyBaseY。x の割り付けは今まで通り `kMapWidth` から）・AI の偵察点と前進先（味方 team 0 は敵の本拠 `kEnemyBaseY` へ、敵 team 1 は `kAllyBaseY` へ）・ミニマップ・カメラの範囲は `kMapWidth/kMapHeight` に連動する（直書きの 400 / 3600 をやめる）。テストの座標は定数を使う形に直す。
2. `Fleet::ordered`（bool）: 人間が味方 CPU の艦隊に出した「指示」の最中は true。
   - `Battle::setOrdered(int fleetId, bool on)`（生きている id だけ。戻り値なし）を追加。
   - `orderMoveFor`（移動）と `orderGatherFor`（集合。実際に集合を命じた各分隊）は、命令を受けた艦隊を `ordered=true` にする。`setSpeedFor` は変えない。AI 自身が使う `Battle::setDestination` / `orderGather` は `ordered` を変えない。
   - `Battle::tick()` の最後に、`ordered && !hasDest && !gathering` の艦隊を `ordered=false` に戻す（移動先に着いた・集合が終わった・集合先が消えた）。
   - `runAi`: `ordered` の艦隊は、速度設定・移動先の設定をしない（撃つのは今まで通り。偵察分隊の発進も今まで通り）。
3. セーブ: 先頭行を `TDOS-SAVE 4` にし、fleet 行の末尾に `ordered`（0/1）を足す。`TDOS-SAVE 3` 以前は「旧形式のセーブデータです（この版では読めません）」で拒否。往復で `ordered` が保たれる。

## win
1. 操作できる艦隊を、味方チーム全体（player 1〜5 の艦隊と分隊）に広げる。左クリックの選択は `pickFleet`（team 全体）を使う。敵は選べない（クリックは今まで通り攻撃対象の選択）。
2. CONDITION: 味方の全艦隊を並べる（自分 → 味方 CPU の順。ラベルは「A-B」＋名前）。行が多くて収まらないときは、行の高さを詰め、それでも収まらなければ末尾を「…ほか N」と表示する。右クリックでグループに追加/外す、左クリックで選択、は今まで通り。
3. 移動・速度・集合・視点固定などの命令は、選択中の艦隊（味方 CPU でも）にそのまま出せる。移動と集合は `orderMoveFor` / `orderGatherFor` を通す（`ordered` を立てるため。`setDestination` を直接呼ぶ人間側の経路があれば置き換える）。レーザー/ミサイルの ON/OFF は味方 CPU には効かない（CPU は常時攻撃）。ON/OFF の押下は無視してよい。
4. 描画（視界円・射程円・艦隊円・STATUS）は、選択中の艦隊が味方 CPU でも同じように出す。
5. マップ拡大に伴い、ミニマップ・グリッド・カメラの制限が定数に連動していることを確認する（直書きがあれば直す）。既定ズームは今のまま。
