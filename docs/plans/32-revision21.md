# 修正プラン 21（段階 47: offline に開発モード、設定の「適用」を廃止して OK＝適用）

## Context
21 回目の依頼。
- offline に「開発モード」を足し、その対戦では設定（武装・フィルター）の調整が動かした瞬間に反映されるようにする。
- 設定ダイアログの「OK／キャンセル／適用」から「適用」を消し、OK＝今の適用（保存して閉じる）にする。
AskUserQuestion の答え: 切替は出撃準備の OFFLINE ページにチェック／開発モードが OFF のとき武装は既定値で固定（フィルターは今まで通り）。
現状: 武装の調整は開発版ビルド（`TDOS_DEV_FEATURES`）なら常に `activeTune(app)`（app.cpp:276）で反映。フィルターのライブ反映（`pushFilter`）は既にある。段階 46 の `Battle::setTune` は「設定を閉じた後」だけ反映。見込み費用 $3〜5。

## 1. 開発モードの持ち方（core ＋ win）
- `SetupConfig::devMode`（bool、既定 false。src/core/setup.h）。セーブ（TDOS-SAVE）には入れない… ただし LOAD した対戦は「開発モード OFF」で動く（`d.battle.config.tune` は現在の `activeTune` を使う、app.cpp:742 を devMode 対応）。`setup.devMode` は SAVE に書かない（SAVE format は変えない）。
- `activeTune(app)`: `app.setup.devMode && 開発版ビルド` のときだけ `app.settings.tune`、そうでなければ `defaultWeaponTuning()`。ロック数（`lockSquadLimit`）も同じ `activeTune` を通るので OFF では既定になる。
- 開発版ビルドでない（`TDOS_DEV_FEATURES` なし）場合は、チェック自体を出さず、常に既定。
- 出撃準備の OFFLINE ページ（src/win/screens.cpp）に「開発モード」のチェックボックスを追加（チートの行の下、味方 CPU の上あたり。位置は既存の行間に合わせてずらす。ダイアログの高さが足りなければ少し広げる）。説明文「武装・フィルターの調整が即反映」。クリックで `app.setup.devMode` を更新（`handleSetupCommand`）。
- タイトル画面の既存の挙動、ONLINE ページは変えない。

## 2. 設定の即時反映（win）
- 設定ダイアログ（src/win/settings_dialog.cpp）の武装タブ: スライダー／「初期値に戻す」を動かすたびに、対戦中かつ開発モードなら `Battle::setTune(work.tune)` をその場で呼ぶ（ダイアログから Battle へ届く口を、ロック数の `st->target->tune.lockSquadMax` のように `Settings` 経由ではなく、`showSettingsDialog` に渡すコールバック（`std::function<void(const WeaponTuning&)> live`、なければ空）で作る）。app.cpp の `kMenuSettings` がコールバックを作り、`app.screen == Screen::Battle && app.setup.devMode` のときだけ `app.config.tune = t; app.battle.setTune(t)`。
- キャンセル: 即時反映していた分を、ダイアログを開く前の値（`savedTune`）に戻す（フィルターの `savedFilter` と同じ考え方。ロック数だけ戻す今の処理も、この仕組みに統一して消す）。
- OK: 保存して閉じる（`applySettings`）。閉じた後の反映（段階 46 の `setTune`）は、開発モード対戦のときだけ。開発モード OFF の対戦は、開始時の既定値のまま（武装タブの値は次の開発モード対戦から効く）。
- フィルターは今まで通り（開発版ビルドなら常にライブ反映）。

## 3. 「適用」ボタンの廃止（win）
- `kIdApply` と「適用」ボタン、`WM_COMMAND` の `kIdApply` 分岐を削除。ボタンは OK／キャンセルの 2 つ（右詰め、位置を詰め直す）。OK = `applySettings` ＋ `EndDialog(IDOK)`（今の OK のまま）。キャンセルはライブ反映の分を元に戻して閉じる。

## 進め方（role-loop）
1. `docs/plans/32-revision21.md` にこのプランを保存。
2. tester（core のみ）: ①`SetupConfig::devMode` の既定 false ②setup→`toBattleConfig` 経由でも devMode が tune に影響しないこと（devMode は win が `activeTune` で使う。core には「devMode が SAVE に書かれず、読むと false」だけ）③`Battle::setTune` を連続で呼んでも（スライダーを動かす想定）各 tick で最後の値が使われる（段階 46 のテストで十分なら重複しない）。core にテストしにくい部分が多い（win 中心）ので、tester は最小限、win は CI と実機確認。
3. implementer: core → win。テストは触らない。
4. 本体: core テスト 0 failures、差分確認（個人情報なし）→ commit・push → CI → dev 一致 → DESIGN.md/PLAN.md（段階 47）/メモリ更新 → 日本語で報告。

## 検証
- core: `g++ -std=c++17 -Wall -Wextra -Isrc src/core/*.cpp tests/*.cpp` が 0 failures。win は CI（MSVC）。
- 実機: OFFLINE に「開発モード」チェックがある／ON で対戦を始め、メニューの設定→武装タブのスライダーを動かすと、OK を押す前に円・射程・倍率が即変わる／キャンセルで元に戻る／OK で保存／OFF の対戦では武装が既定値のまま／設定のボタンが OK とキャンセルだけ。

## 留意
- 開発モード OFF の対戦では武装タブの値が効かなくなる（段階 46 まで「開発版ビルドなら常に効く」だったのを変更）。
- ミサイルの最大弾数は対戦開始時に決まるため、即時反映の対象外（開始前に開発モードで決める）。
