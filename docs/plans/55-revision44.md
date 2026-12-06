# 修正プラン 44（段階 100）

## 段階 100（ユーザーの要望）
「map左上に戻して、speed,torpid,laserの表示を消し、torpidを無限にしたい」

- TORPID の弾数をなくす。撃てるかどうかは CT（攻撃間隔）だけで決まる。`Fleet::missiles`・`tune.missilesPerFullFleet`・開発画面の「TORPID総弾数」・ステータス行の「残弾」を削除。
- セーブは TDOS-SAVE 12（fleet 行から弾数の列を外す）。版 10・11 は読める。設定は、古い `tune.missilesPerFullFleet` の行を無視する。
- MAP 左上は拡大レベル・経過時間・艦隊数（分隊を含む生存数）の 3 行に戻し、SPEED・TORPID・LASER の行は消す。STATUS 画面は原作の 5 行（SHIPS LEFT・SPEED・DEFENSIVE POWER・OFFENSIVE POWER）だけにして、追加していた 3 行を外し、高さを 148 → 108 にする。
- 解釈: 「map左上に戻す」は、段階 94 で STATUS に移した 3 項目（拡大レベル・経過時間・艦隊数）を戻すこと。
