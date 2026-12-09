# 計画 78: チャットの改善（段階 156）

承認済みの計画（相手の発言を赤・不適切な単語を * で隠す・チャット窓の形の修正）。詳細は下の「外から見える形」と「受け入れ条件」。

## 外から見える形（core）
- `src/core/battle_log.h`: `enum class LogKind { System, Sink, Discover, Chat, ChatPeer }`。`LogLine makeChatLine(int tick, const std::string& senderName, const std::string& body, bool fromPeer = false);`（`fromPeer` なら `kind = ChatPeer`。省略・false は `Chat`。本文が空なら `text` が空のまま）。`LogBoard::visible/recent/alphaOf` は `ChatPeer` を `Chat` と同じ寿命（`kChatLifeTicks`）として扱う。
- `src/core/chat_filter.h/.cpp`（新規）: `std::string maskBadWords(const std::string& utf8);` 不適切な単語（定数の表 `kBadWords`。短い日本語と英語。強い言葉だけ）を、同じコードポイント数の `*` に置き換える。英字は大文字小文字を区別しない。ひらがなとカタカナは同じとして照合する。部分一致。単語が無ければ元のまま。空・不正な UTF-8 でも落ちない。
- `src/core/settings.h/.cpp`: `bool chatFilter = true;`（`defaultSettings()` でも true）。保存キー `chat.filter=1/0`（`format` の番号は変えない）。キー無しは true。数でない値は無視（既定のまま）。

## 受け入れ条件
1. `makeChatLine(..., true).kind == LogKind::ChatPeer`、`false`・省略は `Chat`。本文が空なら `text` が空。`ChatPeer` の行の寿命（`kChatLifeTicks` まで見える）と濃さが `Chat` と同じ。
2. `maskBadWords`: 登録語（テストでは `"fuck"`・`"しね"`・`"死ね"`・`"殺す"` を使う。表にこれらを必ず含める）が `*` 列になり、`*` の数が元のコードポイント数と同じ。`"FUCK"` も隠れる。`"シネ"` も隠れる（ひらがな/カタカナ違い）。単語が無い文（`"よろしく"`）は変わらない。空文字は空。文の一部だけが隠れる（`"こんにちは死ねバカ"` のうち、登録語の部分だけ。`"こんにちは"` は残る）。不正な UTF-8（`"\xE3\x81"` など）でも落ちない。
3. 設定: 既定は true。`serializeSettings` に `chat.filter=1`（false なら 0）が出る。`parseSettings` で往復（true・false）。キー無しの古い設定は true。`chat.filter=0` で false。`chat.filter=abc` は既定（true）のまま。
4. 既存のテスト全部が通る。

## 触るファイル
- core（implementer）: `src/core/battle_log.h/.cpp`、`src/core/chat_filter.h/.cpp`（新規）、`src/core/settings.h/.cpp`
- テスト（tester）: `tests/test_chat_filter.cpp`（新規）
- Windows（本体）: `src/win/app.cpp`、`render.cpp`、`settings_dialog.cpp`、`chat_window.cpp`、`dialog_template.h`、`tools/make_manual.py`、`PLAN.md`
- 触らない: 既存のテスト、`sim.*`、`lockstep.*`、リプレイ。

## 追記（2026-12-09）
- ユーザー要望で、隠す範囲を「自分の画面に出る自分の発言」にも広げた（送信する文は元のまま。相手の画面で隠れるかは相手の設定）。Windows 側だけの変更。

## tester との取り決め（追記）
- `*` の数は「隠した部分のコードポイント数」と同じ。文全体のコードポイント数は、隠す前後で変わらない。
- 重なる語は、各位置で一番長く合う語を隠す（隠した範囲は先へ進む）。
- 「バカ」「ザコ」など軽い言葉は表に入れない（強い言葉だけ）。表には最低でも `fuck`・`しね`・`死ね`・`殺す` を入れ、英語は `shit`・`bitch`・`asshole` などを足してよい。
- 不正な UTF-8 は、落ちなければよい（戻り値は自由。壊れたバイトはそのまま残してよい）。
- `makeChatLine(..., true).text` は `"名前: 本文"`（Chat と同じ形式）。
