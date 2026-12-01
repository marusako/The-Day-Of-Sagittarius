# 段階 25: 分隊の仕様変更（HP1・艦隊円・攻撃なし）

## core
1. `Battle::splitSquadron(int fleetId, int count)`（隻数の引数を廃止）。
   - 成功条件: fleetId が生きている／count ≥ 1／同じ (team, player) の生きた艦隊数 + count ≤ `kMaxFleets`(20)。親の隻数は条件に関係しない（親が 1 隻でも出せる）。
   - 分隊は 1 隻（HP1）で発進し、親の隻数は減らさない（総隻数は増える）。分隊のミサイルは 0、`gathering=false`、`hasDest=false`、速度レベルなどその他は親のコピー。index は今まで通り「最大 index + 1 + i」。
   - 位置: 親の艦隊円（親を中心に半径 `kFleetCircleRadius`）の内側のランダムな位置。決定論的な疑似乱数（`tickCount`・親 id・分隊の index から作る。保存する状態は増やさない）。同じ状態から同じ呼び出しをすれば同じ位置になる。`dest` は出現位置。
2. `tuning.h`: `kFleetCircleRadius = 40.0`（仮）を追加。`kMergeRadius` は廃止して置き換え。
3. 集合（`orderGather` は今まで通り）: 集合中の分隊が、主艦隊（同じ player の index 1）から `kFleetCircleRadius` 以内に入ったら合体する。合体した分隊は消滅（`alive=false`, `ships=0`）。主艦隊の隻数・ミサイルは増えない。
4. 分隊は攻撃しない: `fireMissile`・`fireCannon` は、index ≥ 2 の艦隊からは常に失敗（false、弾・クールタイム・イベントなし）。AI の分隊も撃たない（`runAi` の処理で自然にそうなる）。`initialMissiles` は旗艦用のまま。
5. `view.h`: `splitFailureReason(const Battle&, int fleetId, int count)`（隻数の引数を廃止）。理由: 艦隊なし /「分隊の数は 1 以上にしてください」/「艦隊の数が上限（20）を超えます」。親の隻数不足の理由は無くなる。
6. CPU の偵察: 旗艦（index 1）が 1 つだけのとき、`splitSquadron(flag.id, kAiScoutCount)`（3 分隊・1 隻）。旗艦の隻数の条件は無し。
7. セーブは `TDOS-SAVE 3` のまま（形式は変えない）。ロード検証は今まで通り。

## win
- 分隊設定ダイアログ: 「隻数」を廃止して「数」だけにする（`App::squadronShips` も廃止）。
- 分隊の見た目: 艦隊（円錐）より小さい点（半径 3）。敵は赤、味方は水色。CONDITION は今まで通り。
- 艦隊円: 選択中の艦隊が主艦隊（index 1）のとき、半径 `kFleetCircleRadius` の円を線で描く（視界円・射程円と同じ流儀）。
- MAP 左上の「分隊 500 隻 × n」の表示は「分隊 × n」に直す。ほかの文言も「隻数」前提の説明があれば直す。
