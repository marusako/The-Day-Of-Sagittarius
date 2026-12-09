# libjuice（取り込み）

- 取得元: https://github.com/paullouisageneau/libjuice
- 版: v1.7.6（コミット 9924b454794e00237192c799b7d07d9c7b00af2e、2026-11-29）
- ライセンス: Mozilla Public License 2.0（`LICENSE`）。ソースは無改変。
- 取り込んだもの: `src/`（サーバー・TURN を含む全ソース）、`include/juice/juice.h`、`LICENSE`。テスト・fuzzer・上流の CMake は取り込まない（この `CMakeLists.txt` はこのリポジトリ用に書いたもの）。
- 使い方: `src/win/ice.cpp` から、STUN で自分の外側の住所を調べて、接続コードを交換した相手と UDP でつなぐ（TURN は使わない）。
