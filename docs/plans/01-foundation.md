# 段階 1: 土台

全体プランは `00-overall.md`。この段階では「ビルドとテストと CI が回る」ことが目的。

## 作るもの
- `CMakeLists.txt`（C++17）。ターゲット: `tdos_core`(静的ライブラリ, `src/core/*.cpp`), `tdos_tests`(実行ファイル, `tests/*.cpp`, ctest に登録), Windows のときだけ `tdos`(WIN32 実行ファイル, `src/win/*.cpp`)
- `src/core/` は Win32 や標準ライブラリ以外に依存しない
- `.github/workflows/build.yml`: main への push で windows-latest 上でビルド＆ctest、`tdos.exe` を `win.zip` にして `win.zip.sha256` と共に pre-release タグ `dev` へ上書き公開
- `src/win/main.cpp`: 標準メニュー ゲーム(G)/操作(O)/ヘルプ(H) と、タイトル「The Day Of Sagittarius」の空ウィンドウ（黒背景でよい）

## core の外から見える形（tester はこれに対してテストを書く）
ヘッダ `src/core/rules.h`、名前空間 `tdos`:
- 定数 `constexpr int kFleetShips = 15000; kSquadronUnit = 700; kMaxFleets = 20; kMinSpeed = 0; kMaxSpeed = 4; kStatusTotal = 100;`
- `struct StatusAllocation { int speed; int defense; int attack; };`
- `bool isValidAllocation(const StatusAllocation&)` : 3 値とも 0 以上で合計がちょうど 100 のとき true
- `StatusAllocation normalizeAllocation(StatusAllocation a, int changed /*0=speed,1=defense,2=attack*/)` : changed の値を a で動かしたあと、残り 2 値を比例配分（両方 0 なら半分ずつ、端数は先の項目に）して合計を 100 にして返す。changed の値は 0〜100 にクランプ
- `std::string fleetLabel(int side, int index)` : side は 1 始まり、index は 1 始まり → "1-1"。index が 1 のとき旗艦
- `bool isFlagship(int index)` : index == 1
- `int clampSpeed(int s)` : 0〜4 に丸める
- `int maxSquadrons(int totalShips)` : 分隊に切り出せる 700 隻単位の個数の上限。ただし艦隊の総数は kMaxFleets を超えない（totalShips=15000 → 19: 旗艦を除く最大数 = kMaxFleets-1 と、totalShips/700 の小さい方）

## 受け入れ条件
- `cmake -S . -B build && cmake --build build && ctest --test-dir build` が Linux(g++) で成功する
- 上の各関数の仕様どおりに動く（境界: 合計 99/101、負値、speed=0 で残りが両方 0、index 0）
- tests にテストを置き、実装ファイル（src/）はテストが触らない
- CI ファイルの YAML が文法的に正しい（`python3 -c "import yaml..."` 等で確認）

## テストの動かし方
`cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure`

## 決めたこと（tester 報告への回答）
- normalizeAllocation の按分: 残り合計 r = 100 - changed値。残り 2 項目（宣言順 speed→defense→attack で changed を除いた前・後）の元の値を a, b とする。a+b>0 のとき 後 = floor(r*b/(a+b))、前 = r - 後（端数は前の項目へ）。a+b==0 のとき 後 = r/2（切り捨て）、前 = r - 後
- `tdos_tests` に `src` をインクルードパスとして渡す。ヘッダは `#include "core/rules.h"` で読む
- 未定義の入力（fleetLabel の 0 以下、maxSquadrons の負数）は 0 以下を安全側（空文字・0）に丸めてよいが、テストはしない
- ctest は `tdos_tests` の終了コード（失敗 1 本以上で非 0）で判定する
