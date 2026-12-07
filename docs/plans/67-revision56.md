# 修正プラン 56（段階 118）: β版の仕組み

## Context
CPU 強化・深層学習 AI は別の AI セッション（worktree TDOS-ml、ブランチ ml）に移したので、ここでは次の項目「β版」（PLAN.md の今後 5 番）に移る。友達にも遊んでもらうため、開発中の版（alpha。push のたびに自動更新）と、友達向けの版（release。ユーザーが出すと決めたときだけ）を分ける。ユーザーの回答: release は **手動ボタン（workflow_dispatch）で出す**。意見の入口は **タイトルに「感想・意見」ボタン → GitHub の Issue**。

## 今の仕組み（確認済み）
- `.github/workflows/build.yml`: main に push するたびに Windows でビルド・テストし、`alpha` という pre-release（TDOS-alpha.zip・.sha256・build-id.txt）を作り直す。
- `src/core/version.h`: 更新の取得先（`.../releases/download/alpha/`）と配布物の名前、`kGameTitle`（"TDOS-α版"）。`src/win/updater.cpp` が `build-id.txt` と zip を取りに行く。
- `CMakeLists.txt`: `TDOS_DEV_FEATURES`（既定 ON）、exe 名 `TDOS-alpha`。開発機能は `#ifdef TDOS_DEV_FEATURES` で囲んであり、OFF にするとゲームの既定値（`gameDefaultTuning`）固定・開発モードの行なしになる（既存のコード）。
- タイトルのボタンは START・LOAD・EXIT の 3 つ（`createTitleControls`、位置は原作の写真から測った割合）。

## 変更

### 1. 版の「チャンネル」（alpha / beta）
- `src/core/version.h`: alpha と beta の設定（ゲーム名・更新の取得先・zip 名・exe 名）を両方定数で持ち、CMake が定義するマクロ `TDOS_CHANNEL_BETA` の有無で `kUpdateBaseUrl` などを選ぶ。
  - alpha（今のまま）: `.../releases/download/alpha/`、`TDOS-alpha.zip`、`TDOS-alpha.exe`、"TDOS-α版"。
  - beta: `.../releases/latest/download/`（GitHub の「最新の正式 release」。alpha は pre-release なので選ばれない）、`TDOS.zip`、`TDOS.exe`、"TDOS-β版"。
- `CMakeLists.txt`: オプション `TDOS_CHANNEL`（alpha / beta。既定 alpha）。beta のとき exe 名を `TDOS`、`TDOS_CHANNEL_BETA` を定義する。`TDOS_DEV_FEATURES` は CI が OFF で渡す。
- `kVersionString` は数字 3 つのまま（β版の名前は release のタグ側に付ける）。

### 2. friends 向けの release を作る CI（新規 `.github/workflows/release.yml`）
- `workflow_dispatch`（入力: タグ名 例 `v0.3.0-beta.1`）だけで動く。push では動かない。
- Windows でビルド（`-DTDOS_CHANNEL=beta -DTDOS_DEV_FEATURES=OFF -DTDOS_BUILD_ID=<SHA>`）→ テスト → `TDOS.zip`・`TDOS.zip.sha256`・`build-id.txt` を作る → 正式 release（pre-release にしない）として作成する。本文に「意見がほしい点」の一覧（効果音・円・火力・速度・操作・CPU）と、感想の送り方（ゲーム内のボタン）を書く。
- 既存 `build.yml` は変えない（alpha はこれまでどおり）。

### 3. 「感想・意見」ボタン（`src/win/screens.cpp`・`app.cpp`・`app.h`）
- タイトルの右下に、小さな「感想・意見」ボタン（`kIdFeedback`）を足す。START/LOAD/EXIT の 3 つの原作寄せの配置は動かさない。押すと `ShellExecuteW` で Issue の投稿ページ（`https://github.com/marusako/The-Day-Of-Sagittarius/issues/new?template=feedback.yml`）を開く（外部のブラウザ。ゲームには何も送らない）。
- alpha 版・β版どちらにも出す。ヘルプメニューにも同じ項目「感想・意見を送る...」を足す。

### 4. Issue のテンプレート（新規 `.github/ISSUE_TEMPLATE/feedback.yml`）
- 項目: 気になった点（チェック: 効果音・円や見た目・火力・速度・操作・CPU・その他）、内容、遊んだ版（バージョン情報で確認、と書く）。個人情報は書かないよう注意書き。

## テスト（先に書く）
- `tests/test_version.cpp`: beta の設定の定数（取得先が https で `/releases/latest/download/` で終わる、zip・exe 名が ASCII、alpha の値は今のまま）。チャンネルの選択はマクロなので、両方の設定を別名の定数で持ってテストする。
- ゲームの窓・ボタン・CI は Windows 専用で、この PC では確かめられない。

## 文書・記憶
PLAN.md（段階 118）、DESIGN.md（チャンネルと release の出し方）、`docs/plans/67-revision56.md`、記憶（prerelease-vs-release の合意内容、MEMORY.md の段階数）。release の出し方（Actions 画面の手順）を README か docs に短く書く。

## 検証と公開の扱い
- g++ で全テスト → commit・push → 既存の alpha の CI が成功することを確認。
- **release の実行（友達に届く版を作る）は、私は勝手にしない**。ユーザーが Actions のボタンを押すか、実行してよいと言ったときだけ。外向けの操作なので、実行前に必ず確認する。
- release 後の確認（ユーザーの実機）: β版の exe が起動する、更新確認が `latest` を見る、感想ボタンで Issue ページが開く、開発モードの行が出ない。

## リスク
- 友達が感想を送るには GitHub のアカウントが要る（ユーザー了承済み）。
- `releases/latest` は「最後に作った正式 release」を指す。β版を出し続ける間は問題ないが、別系統の release を作るとそちらに向く。
- release.yml は実際に動かすまで検証できない（ローカルでは試せない）。最初は pre-release 扱いで試すか、ユーザーが実行して確認する形にする。
