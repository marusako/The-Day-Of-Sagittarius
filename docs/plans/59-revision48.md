# 修正プラン 48（段階 106）

## ユーザーの要望
距離系の数値を原作のマスに合わせて変えたので、それに合わせて速度 0〜6 とマップのサイズを調整する。
確認済みの数値: マップは約 0.7 倍（1v1 18×36 マス、3v3 28×50、5v5 42×64）、旗艦の最高速（レベル 6）は約 0.22 マス/秒。

## 内容
- `kMaxSpeed` 6、`fleetSpeed` に `kSpeedScale`（0.46）、視界の補間は `kMaxSpeed` まで。SPEED キーは 7 個（`Action::Speed5/6`、既定キー 6・7。設定は format=9、版 8 以前のキー番号は +2 してずらして読む）。
- `gameDefaultTuning` はユーザーの調整値（レーザー 1000・TORPID 300・艦隊円 100・艦隊視界 200〜400・分隊視界 100）。
- セーブは TDOS-SAVE 14（旧版は読まない。`config.mapSize` 行を足した）。
- `BattleConfig::mapWidth/mapHeight`: 0 なら人数から決まる。テスト（`makeConfig`）が旧マップの座標で書かれているため、その広さを指定できるようにした。
- CPU の距離の定数を縮尺に合わせた（`docs/cpu-principles.md`）。
- テストの切り分け用に、`tests/test_main.cpp` へ番号指定の実行（引数に番号）と `--names` を足した。
