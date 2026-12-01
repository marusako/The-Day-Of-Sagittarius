# 段階 28: 分隊・表示の見直し（修正 7）

core（tests/ で検証する部分）と win（CI のビルドで確認）に分かれる。数値は仮で `src/core/tuning.h` に集約する。

## core の外から見える形
- 出撃設定の既定: `SetupConfig{}.playersChoice == 0`（1v1）。
- `kFleetCircleRadius = 150.0`（視界円（速度 4 で半径 300）の直径の半分）。
- `splitSquadron(fleetId, count)`: 発艦元は index 1 の艦隊だけ。index >= 2 の分隊からは false（状態は変えない）。`splitFailureReason(b, id, count)` は分隊に対して「分隊からは発艦できません」。
- 分隊（index >= 2）の速度: `speedLevel` は「`hasDest` または `gathering` なら 4、そうでなければ 0」。`setSpeed` は分隊に対して false で何もしない。発艦直後は 0。`setDestination` / `orderGather` で 4、到着（`hasDest` が false に戻る）で 0。毎 tick の更新でも保証する。艦隊（index 1）は従来どおり。
- ミサイル: `kMissilesPerFullFleet = 20`（`initialMissiles(15000) == 20`、1000 隻未満は 0）。長門モードの敵は 2 倍（40）のまま。
- 火力: `kMissileBaseDamage = 750`、`kShellBaseDamage = 100`、射程（ミサイル 500・レーザー 600）、弾速、CT は据え置き。攻撃 40 対 防御 30 でミサイル 1 発 843、レーザー 1 発 112。全弾（20 発）で 15000 隻をほぼ落とせる（18 発で落ちる）。レーザー＜ミサイルの火力、レーザー＞ミサイルの射程・弾速・短い CT の関係は維持。
- 重ならない: `kFleetRadius = 20.0`、`kSquadRadius = 6.0`（ワールド座標）。生きている艦隊同士（敵味方とも）は、`tick()` の後に中心間距離が半径の和（艦隊は 20、分隊は 6）以上になるよう、中心を結ぶ線上で押し離す。同位置なら id から決まる向き。数回反復。分隊の発艦位置は艦隊円の中で、ほかの艦隊・分隊と重ならない最初の候補（試行 32 回まで・決定論）。合体と到着の判定は従来どおり。

## win の外から見える形
- ズーム連動: 艦隊・分隊の描画サイズ = `kFleetRadius` / `kSquadRadius` × ズーム（最小 2 px）。選択枠・二重丸・移動先の円も同縮尺。文字は固定。
- 分隊を発艦したら操作対象をその分隊に移す（複数なら最後の分隊。group は解除）。
- COMMAND は艦隊用。分隊の操作中は LASER / TORPID / SPEED / DEPLOY をグレーにして無効（対応キーも無効）。WAY と CHANGE は使える。
- 分隊設定ダイアログは「数 1〜19」だけ。
- MAP 左上 6 行: ズーム倍率、経過時間、(艦隊+分隊)/20、SPEED、MISSILE、LASER。分隊では MISSILE / LASER は「—」。
- CONDITION は操作中の 1 艦隊グループ（艦隊＋その分隊）だけ。
- 円の色を 1 色（`kSearchBlue`）に統一。艦隊円は選択中の艦隊（index 1）だけ。

# 段階 29: CPU 戦術の設計（文書のみ）
`docs/plans/18-naval-tactics.md` を参照。コードは変えない。
