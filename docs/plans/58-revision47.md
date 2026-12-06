# 修正プラン 47（段階 105）

## ユーザーの要望
- MAP 上の艦隊名は「味方／敵」＋「第」＋数字＋「艦隊」、第 1 艦隊に★（分隊の表示を消したため）。自分の旗艦は「設定」で決めた名前。
- 1v1 では CONDITION 画面に何も表示しない。3v3 以降は CPU のレベルを敵味方で統一する。

## 内容
- `mapFleetName`（core/view）で MAP の旗艦名を作る。
- 1v1 の CONDITION は題字の帯だけ。敵の情報（`EnemyIntel`・`EnemyIntelTracker`・方位・「○秒前」）は廃止した。
- 出撃準備の CPU の選択を 1 つにし、`setCpuLevel` で `allyAi` と `enemyAi` を同じ値にする（セーブの形式は変えない）。
