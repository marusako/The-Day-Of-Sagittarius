> **取りやめ（計画 70 `docs/plans/70-p2p.md` に置き換え）。** 中継サーバーを運営する方式をやめ、運営するサーバーを持たない方式（IPv6 の直接接続 + ICE の穴あけ・接続コード）にした。段階 145 の途中までの実装（合言葉・部屋の規則）は使わないので削除した。

# 計画 69（段階 145〜147）: 中継サーバーでつなぐ ONLINE（合言葉で、Tailscale なし）

## 背景と方針
- Tailscale を入れるのが面倒、という要望。Minecraft の mod（Essential など）は、ルーターの設定なしで友達とつながる。調べた範囲では、Essential は「直接つなぎ（ICE）+ だめなら中継（TURN）」で、どちらも運営側のサーバーが関わる（公式の資料は見つからず、第三者の説明が中心。確認できていない部分あり）。
- TDOS は**中継だけ**にする（直接つなぎはやらない）。ゲームの通信は操作だけで小さく、操作の遅れ（0.2 秒）にも余裕があるので、中継を通しても遊べる見込み。**外向きの通信（Web と同じ 443 番）だけ**なので、ルーターの設定も、Windows ファイアウォールの許可の確認も要らない。
- 今の「IP とポートで直接つなぐ」は残す（Tailscale や同じ LAN の人向けの「直接接続」）。中継は、新しい「かんたん接続」。

## 全体の形
```
主催者のゲーム ──wss(443)──▶ 中継サーバー（部屋 = 合言葉）◀──wss(443)── 参加者のゲーム
```
- 中継サーバーは、部屋の合言葉ごとに最大 2 人をつなぎ、片方から来たメッセージ（バイナリ）をもう片方へそのまま渡す。中身は読まない・保存しない。
- ゲーム側は、WebSocket（メッセージ単位の双方向通信）の上に、今の `Transport`（`core/lockstep.h`）を載せる。**握手（`OnlineHandshake`）・ロックステップ・ビルド ID の確認は、今のまま変えずに中継の上で動く。**

## 部品

### 1. 中継サーバー（`server/relay/`。Cloudflare Workers + Durable Objects を想定）
- `GET /room/<合言葉>?role=host|guest` を WebSocket にアップグレード。部屋（Durable Object）は合言葉で決まる。
- 規則: host が先に入って部屋ができる。host がいる部屋に host が来たら断る（「合言葉が使われています」）。guest は host がいる部屋にだけ入れる（いなければ断る）。2 人そろったら、それ以上は入れない。片方が切れたら、もう片方にも閉じる通知を送って部屋を閉じる。部屋は 5 分、2 人そろわなければ消える。メッセージの大きさは 64KB まで（ゲーム側の `kMaxFrameBytes` と同じ）。
- ログに合言葉・IP を残さない。リポジトリには、アカウント名・ID・秘密の値を入れない。
- サーバーの部分は、ロジックを純粋な関数（部屋の規則）に分けて、node の `node:test` でこの PC でテストする（Workers の実機・デプロイはあなたの作業）。

### 2. 合言葉（core。この PC でテストできる）
- 6 文字（紛らわしい文字を除いた 32 種: A〜Z から I・O を除いた 24 文字と、数字 2〜9 の 8 文字）。主催者のゲームが、乱数（Windows の暗号用乱数）から作る。
- 入力の正規化: 大文字にし、空白・ハイフンを除く。**使わない文字（0・1・I・O を含む）は拒否**して分かりやすい理由を出す。長さが 6 でなければ拒否。
- 推測されにくさ: 32^6 ≈ 10.7 億通り。部屋は短命（2 人そろうまで 5 分）なので、現実的に当てられない。

### 3. ゲーム側（Windows 専用）
- `src/win/ws.cpp`: WinHTTP の WebSocket（Windows 標準。新しいライブラリは足さない。`winhttp` は既にリンク済み）で `WsTransport : Transport`。受信と送信を別のスレッドにし、メインのタイマーからは今までどおり `send` / `receive` をノンブロッキングで呼べるようにする（キューで受け渡し）。
- ONLINE タブ: 上に「かんたん接続（合言葉）」、下に「直接接続（IP）」。かんたん接続は、主催 →「合言葉」が出る（相手に伝える）、参加 → 合言葉を入れる。接続・握手・失敗の表示は、今の仕組み（状況の文・タイマー）を流用。
- 中継サーバーの URL は、ビルド時の定数（CMake の変数。既定は設定の値）。サーバーを変えられるよう、設定ファイルで上書きもできる（開発版のみ）。

## 段階
- **段階 145（core + サーバーのロジック。この PC でテスト）**: 合言葉（生成・正規化・検証）、中継の部屋の規則（純粋なロジック）と `server/relay/` のコード、node でのテスト。
- **段階 146（Windows。CI のビルドのみ確認）**: `WsTransport`、ONLINE タブの「かんたん接続」、握手へ接続。URL はまだ仮。
- **段階 147（あなたの作業 + 実機）**: Cloudflare の無料アカウントを作り、`server/relay/` をデプロイ（ブラウザのログインが要るので私は代行できない。`! npx wrangler login` をこの画面で打つ形なら、デプロイまで私がやれる）。URL を決めてゲームに入れ、実機で 2 台つなぐ。

## あなたにお願いすること・決めること
1. Cloudflare の無料アカウント（クレジットカードは要らないと認識しているが、**未確認**。画面で確認）。アカウントの `workers.dev` サブドメイン名は URL に入って**公開される**ので、本名などを含めない名前にする。
2. 中継サーバーは、あなたが運営する公開の窓口になる。無料枠の上限（概算: 1 試合が数百〜千回台の要求相当で、1 日に百試合以上は足りる見込み。**数字は未確認で、段階 147 で Cloudflare の資料を見て確かめる**）を超えたら止まる。止まっても、直接接続（IP）は使える。
3. 通信は、サーバーまで暗号化（wss）される。サーバー側からは操作の中身が見える作りになる（中身は保存しない）。合言葉が鍵の役目。

## リスクと対策
- 遅延: 中継で往復が増える。ロックステップの入力の遅れ（2 ターン = 0.2 秒）で吸収できるが、実機で測り、必要なら遅れを 3 ターンに増やせる定数にしておく。
- 中継が落ちている・無料枠が尽きた: 「中継サーバーにつながりませんでした」と出し、直接接続を案内する。
- 悪用: 合言葉は部屋ごとの使い捨て。部屋の人数と大きさに上限。IP ごとの回数制限は Cloudflare の設定（段階 147）。
- この PC では、Windows の通信・画面と、サーバーの実機（Workers）を確かめられない。ロジックのテストと CI のビルド、実機で補う。

## テスト方針
- core（合言葉）は C++ のテスト（`tests/test_roomcode.cpp`）。サーバーの規則は node のテスト（`server/relay/test/`）。
- CI（Windows のビルド）に、node のテストは入れない（C++ のテストと別）。必要なら、あとで足す。


---

## 段階 145 の詳細（tester・implementer に渡す形）

### A. 合言葉（C++。新規 `src/core/roomcode.h` / `roomcode.cpp`、名前空間 `tdos`）
```cpp
constexpr int kRoomCodeLength = 6;
extern const char kRoomCodeAlphabet[];   // "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"（32 文字。I・O・0・1 を含まない）
// 乱数のバイト列から合言葉を作る。先頭の 6 バイトを使い、各バイト & 31 を alphabet の添字にする（32 で割り切れるので偏らない）。6 バイト未満なら空文字。
std::string makeRoomCode(const std::vector<unsigned char>& randomBytes);
// 利用者の入力を正規化する。小文字は大文字に。空白・タブ・ハイフン（'-'）は取り除く。成功なら out に 6 文字の合言葉を入れて true。
// 失敗なら false で、errorJa に日本語の理由（out は変えない）:
//   alphabet に無い文字（0・1・I・O を含む）→ "合言葉に使えない文字が入っています（0・1・I・O は使いません）"
//   長さが 6 でない → "合言葉は6文字です"（文字の検査を先に行う。両方に当たるときは文字のほうの理由）
bool normalizeRoomCode(const std::string& input, std::string& out, std::string& errorJa);
// 表示用に "ABC-234" の形にする（6 文字でなければそのまま返す）。
std::string formatRoomCode(const std::string& code);
```

### B. 中継の部屋の規則（JavaScript。新規 `server/relay/room.js`。ES モジュール、依存なし、Node でテスト）
```js
export const ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
export const MAX_MESSAGE_BYTES = 65536;
export const ROOM_WAIT_MS = 300000;   // host が入ってから、guest がそろうまでの上限（5 分）

// "/room/ABC234"（先頭の / あり）と role（"host" か "guest"）を検証する。合言葉は alphabet の 6 文字（大文字）だけ。
// 正しければ { code, role }、そうでなければ null。pathname は URL のパス部分、role は文字列または null。
export function parseRoomRequest(pathname, role)

export class Room {
  constructor()
  // 参加を試みる。peerId は呼び出し側が決める識別子（文字列）。now はミリ秒（テストが与える）。
  // 戻り値: { ok: true } または { ok: false, reason }。reason は次のどれか:
  //   "taken"   host を求めたが、すでに host がいる
  //   "no-host" guest を求めたが、host がまだいない
  //   "full"    guest を求めたが、すでに guest がいる
  //   "expired" host が入ってから ROOM_WAIT_MS を超えても guest がそろわなかった部屋（以後すべての join が "expired"）
  //   "closed"  すでに誰かが抜けて閉じた部屋
  join(peerId, role, now)
  // 抜ける。戻り値は、このあと接続を閉じるべき peerId の配列（残っている相手がいれば相手 1 つ。いなければ空）。部屋は閉じ、以後の join は "closed"。知らない peerId なら空配列。
  leave(peerId)
  // peerId から届いたメッセージ（byteLength バイト）の行き先。
  //   { to: 相手の peerId }  両者がそろっていて、byteLength が 0 以上 MAX_MESSAGE_BYTES 以下のとき
  //   { drop: "too-large" }  MAX_MESSAGE_BYTES を超えるとき
  //   { drop: "no-peer" }    相手がまだいない、または peerId が部屋の参加者でないとき
  route(peerId, byteLength)
  // host が入ってから guest がそろわないまま ROOM_WAIT_MS を超えたか。guest がそろったあとは false。
  isExpired(now)
}
```
同じ peerId で 2 回 join した場合は "taken"（host）または "full"（guest）として扱ってよい。

### C. Cloudflare 側のつなぎ（`server/relay/worker.js`、`wrangler.toml`、`README.md`）
- `Room` を使う Durable Object（クラス `RelayRoom`）と、`/room/<合言葉>?role=host|guest` を `parseRoomRequest` で検証して合言葉ごとの部屋へ振り分ける `fetch`。WebSocket のアップグレード、`join` が失敗したときは WebSocket を作らず HTTP の 409/404/410 で理由を返す。受け取ったバイナリを `route` に従って相手へ送り、切れたら `leave` に従って相手を閉じる。ログに合言葉・IP を出さない。
- アカウント名・ID・URL・秘密を書かない（`wrangler.toml` の `name` は "tdos-relay" のような汎用の名前）。README にはデプロイの手順（`npx wrangler login`、`npx wrangler deploy`）を書く。
- このつなぎの部分は、この PC では実行確認できない（段階 147 で確かめる）。`node --check` で構文だけ確かめる。

### 受け入れ条件
**C++（新規 `tests/test_roomcode.cpp`）**
1. `makeRoomCode`: 6 バイト未満は空。既知のバイト列で期待どおりの文字（例: 0,1,2,... → "ABC..."、バイト & 31）。長さ 6、すべて alphabet の文字。同じ入力で同じ結果。256 通りの先頭バイトで alphabet の 32 文字が均等に出る（各 8 回）。
2. `normalizeRoomCode`: 小文字・空白・ハイフン入りの "abc-234"、" a b c 2 3 4 " が "ABC234" になる。0・1・I・O（大文字小文字とも）を含むと false で文字の理由。記号など alphabet 外も同じ理由。長さ 5 や 7 は長さの理由。文字の問題と長さの問題が両方あるときは文字の理由。失敗時に out は変わらない。空文字は長さの理由。
3. `formatRoomCode("ABC234") == "ABC-234"`。6 文字でない入力はそのまま。`normalizeRoomCode(formatRoomCode(c))` が c に戻る。

**JavaScript（新規 `server/relay/test/room.test.js`、`node --test server/relay/test` で動く）**
4. `parseRoomRequest`: 正しい合言葉と role の組を受け入れる。小文字・5 文字・7 文字・alphabet 外（0・1・I・O）・`/room/` の後ろに余分な階層・role が "host"/"guest" 以外や null・パスが違う → null。
5. `Room.join` の規則（taken / no-host / full / expired / closed）。host → guest の通常の流れは ok。
6. `Room.route`: 両者そろえば相手へ、host だけのときは no-peer、MAX_MESSAGE_BYTES ちょうどは通り、+1 は too-large、知らない peerId は no-peer。
7. `Room.leave`: 抜けた相手のほうを返す、閉じたあとの join は closed、host だけのときの leave は空配列。
8. `Room.isExpired`: host が入ってから ROOM_WAIT_MS ちょうどでは false、超えたら true。guest がそろったあとは何時間たっても false。期限切れ後の guest の join は "expired"。

### テストの実行
- C++: `bash /var/tmp/claude-1001/s/563385454356/scratchpad/run.sh`（結果は同フォルダ `t/out.txt`）。
- JS: `cd /home/takeru/Claude/TDOS && node --test 'server/relay/test/*.test.js'`（Node の標準テスト。Node 22 ではディレクトリ指定が使えないのでファイルのパターンで指定する。npm の依存は足さない）。
