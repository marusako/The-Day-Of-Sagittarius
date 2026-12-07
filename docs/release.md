# β版（友達向けの release）の出し方

開発中の版（alpha）は、main に push するたびに自動で更新される（`.github/workflows/build.yml`。`alpha` という pre-release）。
友達向けの版（β版）は、次の手順で**手動で**出したときだけ作られる。

1. GitHub のリポジトリの「Actions」→「release」→「Run workflow」。
2. タグ名（例 `v0.3.0-beta.1`）を入れて実行する。
3. 完了すると、正式な release（`TDOS.zip`・`TDOS.zip.sha256`・`build-id.txt`）ができる。友達にはこの release のページを教える。

- β版のビルドは、開発機能なし（出撃準備に「開発モード」の行が出ない。武装の数値はゲームの既定値固定）、ゲーム名「TDOS-β版」、実行ファイル `TDOS.exe`（`-DTDOS_CHANNEL=beta -DTDOS_DEV_FEATURES=OFF`）。
- β版の自動更新は「最新の正式 release」（`releases/latest/download/`）を見る。alpha は pre-release なので選ばれない。別の正式 release を作ると、そちらが「最新」になる点に注意。
- 感想は、タイトル右下の「感想・意見」ボタン（とヘルプメニュー）から GitHub の Issue 投稿ページ（`.github/ISSUE_TEMPLATE/feedback.yml`）が開く。友達には GitHub のアカウントが要る。
- 一度公開した release は友達に届く。公開前にユーザー本人が確認してから実行する。
