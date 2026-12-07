# β版（友達向けの release）の出し方

開発中の版（alpha）は、main に push するたびに自動で更新される（`.github/workflows/build.yml`。`alpha` という pre-release）。
友達向けの版（β版）は、次の手順で**手動で**出したときだけ作られる。

## パッチとバージョンの使い分け（β版から。2026-12-07 に決定）
版数は `MAJOR.MINOR.PATCH`（例 0.2.1）で、release のタグは `v` + 版数（例 `v0.2.1`）。ゲームの版数（`src/core/version.h` の `kVersionString`）とタグを必ず同じにする（release.yml が違うと止める）。

| 種類 | 何を入れるか | 版数の例 |
|---|---|---|
| バージョン | 機能の追加・仕様の変更 | 0.2.0 → 0.3.0 |
| パッチ | 不具合の修正・数値や見た目の調整 | 0.2.0 → 0.2.1 |

- β版の間も同じ決め方（番号に `-beta` は付けない。release の名前が「TDOS-β版 vX.Y.Z」になる）。
- 最初の友達向け release は `v0.2.0-beta.1`（この決め方の前に出したもの）。次からは上の決め方。

## 手順
1. `src/core/version.h` の `kVersionString` を新しい版数にする（`tests/test_version.cpp` の `version_initial_value` も合わせる）。テストを通して main に push する。
2. GitHub のリポジトリの「Actions」→「release」→「Run workflow」。
3. タグ名（`v` + 版数。例 `v0.2.1`）を入れて実行する。
4. 完了すると、正式な release（`TDOS.zip`・`TDOS.zip.sha256`・`build-id.txt`）ができる。リリースページには、表示名（ラベル）が「TDOS-β.zip」「TDOS-β.zip.sha256」と出る（GitHub は日本語のファイル名を置き換えるので、実際のファイル名は ASCII の `TDOS.zip` のまま、ラベルだけ日本語。更新はファイル名で取るので影響しない）。友達にはこの release のページを教える。

- β版のビルドは、開発機能なし（出撃準備に「開発モード」の行が出ない。武装の数値はゲームの既定値固定）、ゲーム名「TDOS-β版」、実行ファイル `TDOS-β.exe`（ビルドの出力名は `TDOS.exe`。`-DTDOS_CHANNEL=beta -DTDOS_DEV_FEATURES=OFF`）。
- β版の自動更新は「最新の正式 release」（`releases/latest/download/`）を見る。alpha は pre-release なので選ばれない。別の正式 release を作ると、そちらが「最新」になる点に注意。
- 配布 zip には exe（β版は `TDOS-β.exe`、alpha は `TDOS-α.exe`）だけを入れる（txt などは入れない）。ビルドの出力は ASCII 名（`TDOS.exe` / `TDOS-alpha.exe`）で、CI の Package の手順で付け替える。zip の名前は ASCII（`TDOS.zip` / `TDOS-alpha.zip`）。
- 段階 121 で zip の中の exe の名前を変えたので、それより前の版（`v0.2.1` まで・当時の alpha）は、新しい zip を更新で取っても exe が見つからず更新に失敗する。そうした版の人は、zip を取り直す。
- GitHub のアカウントがない人には、Google Drive で zip を渡す（補助の配布先）。Drive には `TDOS.zip`（β版の release からダウンロードしたもの）と、説明の txt `docs/Drive配布用_操作方法.txt` を一緒に置く。txt は設定画面の説明（`settings_dialog.cpp` の `kGameDescription`）から `python3 tools/make_manual.py` で作る。説明を変えたら作り直す。Drive の zip は、版を出すたびに手作業で入れ替える（古くても、ゲームの自動更新で最新になる。自動更新は GitHub のアカウントなしで動く）。
- アイコンは版ごと（alpha は右下に α、beta は β のバッジ）。`python3 tools/make_icons.py` で `assets/app.ico` から作る。
- 感想は（β版だけ。alpha には入れない）、ヘルプメニューの「感想・意見を送る...」（v0.2.2 まではタイトル右下のボタンもあった）から GitHub の Issue 投稿ページ（`.github/ISSUE_TEMPLATE/feedback.yml`）が開く。友達には GitHub のアカウントが要る。アカウントのない人は、Drive の共有フォルダ内のファイルへのコメントで感想をもらう（`docs/Drive配布用_操作方法.txt` に書いてある）。
- 一度公開した release は友達に届く。公開前にユーザー本人が確認してから実行する。
