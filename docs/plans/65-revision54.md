# 修正プラン 54（段階 115）

## Context
実機確認のあとの要望（段階 114 の続き）。① 味方の円・移動線をすべて緑にする。② 分隊の複数操作を整理する（艦隊と分隊は同時に操作しない。複数操作は 1 つ命令したら解除）。③ 長門モード（yuki のチート）の一括命令を Ctrl から Shift に替える。ユーザーの回答: 命令後は「親の艦隊の単体操作に戻る」、複数操作中の艦隊アイコンの Shift+クリックは「無視（知らせなし）」、Shift の既存の意味（敵 = ロックオン、味方 = 複数選択）は今のまま。

## 変更

### 1. 味方の円・移動線を緑に（`src/win/render.cpp`）
- `drawFleet` の射程円・艦隊円・移動先の円と移動線のペン（`kSearchBlue`）を `kAllyGreen` にする。
- 味方 CPU の艦隊の色（`kAllyAi`、薄い緑）をやめて、MAP の艦隊・ミニマップの点も `kAllyGreen` に統一（`kAllyAi` は削除）。艦名ラベル（`kLabelAlly`）は今のまま。
- `kSearchBlue` が他で使われていなければ削除。

### 2. 複数操作の整理（core の関数 + `src/win/app.cpp`）
モデル: 「主選択 `selected` + 追加 `group`」のまま。`group` が空でなければ複数操作（新しい持ち物は増やさない）。複数操作の対象は分隊だけ。
- core（`src/core/view.h/.cpp`、テストしやすいよう純粋な関数）:
  - `Selection { int main; std::vector<int> group; }`
  - `Selection shiftClickSelect(const Battle&, const Selection& cur, int clickedId)`:
    - 艦隊（旗艦）のクリックは何も変えない（艦隊と分隊は同時操作不可。知らせなし）。
    - 分隊のクリック: 今の主選択が艦隊なら、艦隊の選択を外して、その分隊を主選択にする（②。群は空）。主選択が分隊なら、その分隊を追加・解除する（主選択自身を解除したら、残りの先頭を主選択に昇格。1 隻に減ったら単体操作）。
    - 死んだ・味方でない id は無視。
  - `int releaseTarget(const Battle&, int selected)`: 命令後に戻る先（親の艦隊。なければ -1 = 変えない）。既存の `parentFleetId` を使う。
- app.cpp:
  - 左クリックの Shift+味方（`toggleGroup(app, id)` の所）を `shiftClickSelect` に置き換える。
  - CONDITION の右クリックによるグループ追加（`toggleGroup(*app, conditionFleetAt(...))`）は、艦隊を群に入れられなくなるので廃止（CONDITION の左クリックで艦隊を選ぶのは今のまま）。
  - 「命令後の解除」: 既存の `returnFromLaunched`（発艦直後の分隊が移動の指示のあと親へ戻る）を、`releaseAfterOrder` に広げる。複数操作（`group` が空でない）か、発艦直後の分隊のときに、親の艦隊を単体で選び直す（`selectFleet` が group を空にする）。呼ぶ場所は、移動のドラッグが終わるとき（WM_LBUTTONUP の `dragMove`）、敵の左クリックによる追従の直後、集合キー（G、`orderGatherFor` の直後）。ふつうの単体の分隊操作は解除しない（⓪ 単体と同じ操作感）。
  - 複数操作の対象が分隊だけになるので、G は選んだ分隊だけが集合する（旗艦を選んでいるときの「全分隊が集合」は単体操作のまま）。
  - F（DEPLOY）で 2 隻以上出した分隊（群が空でない）も、同じ規則で 1 回命令したら親へ戻る。
  - ヘルプ（`settings_dialog.cpp` の Shift・CONDITION 右クリックの説明）を直す。

### 3. Ctrl → Shift（長門モード）
- `nagatoCtrl`（`GetKeyState(VK_CONTROL)`）を `VK_SHIFT` に替える（関数名は `nagatoShift` に）。一括命令の対象は今のまま（移動・速度・武装）。
- すでに Shift が持つ意味は変えない: Shift+敵のクリック = ロックオン、Shift+味方のクリック = 複数選択、Shift+ホイール = 速度。このため長門モードの「敵クリック = 全艦隊で追従」（`orderAllFollow`）は無くなる。使われなくなる `orderAllFollow`（core）と、その分岐・テストは残骸として削除する。
- 副作用: 長門モード中は Shift+ホイールの速度変更も全艦隊に効く（`setSpeed` が `nagatoShift` を見るため）。

## テスト（先に書く。`tests/test_revision54.cpp`）
- `shiftClickSelect`: 艦隊を選択中に分隊を Shift+クリック → 艦隊が外れて分隊が主選択、群は空 / 分隊に分隊を Shift+クリック → 群に入る / 群の分隊をもう一度 → 外れる / 主選択自身を外す → 残りの先頭が昇格 / 艦隊の Shift+クリックは何も変えない（分隊選択中も）/ 死んだ・無効 id は無視。
- `releaseTarget`: 分隊 → 親の旗艦、親が死んでいれば -1、旗艦 → 自分（解除不要）。
- G の対象: 旗艦を選んでいれば全分隊、分隊だけを選んでいれば選んだ分隊だけ（`orderGatherFor` の既存の挙動を明記するテスト）。
- 既存テストの直し: `orderAllFollow` のテストを削除。win 側の色・クリックはこの PC では確かめられない。

## 文書
PLAN.md（段階 115）、DESIGN.md、`docs/plans/65-revision54.md`、記憶（MEMORY.md の段階数と、複数操作の規則）。

## 検証
g++ で全テスト → commit・push → CI 成功と alpha の更新を確認。画面・操作（緑の円、Shift+クリック、命令後の解除、長門モードの Shift）は実機確認待ちと伝える。

## リスク
- 複数操作で別の艦隊の分隊を混ぜた場合、解除先は主選択の分隊の親になる（混ぜないのが前提。混ぜる使い方が必要なら、同じ親の分隊だけに制限する案を相談する）。
- 長門モードの「敵クリックで全艦隊が追従」は無くなる（Shift が既にロックオンに使われているため）。
