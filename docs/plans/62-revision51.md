# 修正プラン 51（段階 109）

## Context
実機確認のあとの要望: ① 分隊からも分隊を出せるようにする ② 分隊の視界を直径 1.5 マスにする ③ 敵艦隊・敵分隊を移動地点の代わりにクリックして追従させる ④ STATUS の文字を枠いっぱい（ぎちぎち）に大きくし、「STATUS」は黄色で他より一回り大きく。
確認済みの答え: 追従は MAP の敵を左クリック（移動地点をクリックするのと同じ感覚）／ロックオンは Shift+左クリックへ移す／追従中の敵が撃破・視界外になったら最後に見えた位置まで行って止まる。

## 変更
### 1. 分隊から分隊を出す（`src/core/sim.cpp`・`view.cpp`・`src/win/app.cpp`・`render.cpp`）
- `Battle::splitSquadron` の「`parent.index >= 2` なら false」をやめる。分隊も親になれる。新しい分隊は親（艦隊でも分隊でも）の位置のまわり（半径 `fleetCircleRadius`）に出す。隻数は今どおり 1。艦隊の総数の上限（`kMaxFleets` 20）は同じ。`splitFailureReason` の「分隊からは発艦できません」も消す。
- 操作中が分隊のとき DEPLOY・DETACH は「その分隊」から出す／切り離す（今は親の艦隊）。`squadronLaunch`・`squadronDetach` の `parentFleetId` をやめて `selected` を使う。発艦直後の分隊を操作中にして、移動地点を指定したら親の艦隊へ戻る処理（`returnFromLaunched`）は今のまま。DEPLOY ボタンの有効・無効の描画（分隊の操作中も有効）を直す。
- 分隊の「集合」は今のまま主艦隊を目指す。AI（CPU）は今までどおり艦隊からだけ出す。

### 2. 分隊の視界（`src/core/tuning.h`）
- `gameDefaultTuning().squadSearchRadius` 100 → 150（直径 1.5 マス）。`WeaponTuning{}` の基準値（テスト用）は変えない。

### 3. 追従（`src/core/sim.h`・`sim.cpp`・`save.cpp`・`view.cpp`・`src/win/app.cpp`）
- `Fleet` に `followTarget`（敵の id、-1 は追従なし）と `followLastSeen`（最後に見えた位置）を足す。
- `Battle::orderFollow(fleetId, targetId)`: 生きている相手の team の艦隊で、見えている（`isVisible`）ときだけ成功。`setDestination`・`orderGather`・`warpFleet` は追従を解除する。
- 毎 tick の移動の前（`moveFleets`）で、追従中の艦隊は、目標が生きていて見えていれば `dest = 目標の位置`（`followLastSeen` も更新）、見えない・撃破なら追従を終えて `dest = followLastSeen`・`hasDest = true`（そこへ行って止まる）。移動の仕組みは今の `dest` をそのまま使う。分隊の `squadGoal` の押し合いなども今のまま。
- `orderFollowFor(b, fleetIds, targetId)`（view.cpp。`orderMoveFor` と同じ形）と、長門モードの Ctrl 一括（`nagatoCtrl`）にも対応。
- win: `onLeftClick` で、敵（`pickEnemyFleet`）を左クリックしたら、操作対象（グループ全員）を追従させる。**Shift+左クリックのときだけ**ロックオン（`toggleLock`）。MAP の移動線は今の `dest` がそのまま使えるので、追従中は敵へ線が伸びる。
- セーブ: 艦隊の行に `followTarget` と最後に見た位置を足す（TDOS-SAVE 16。15 以前は読めない）。

### 4. STATUS の文字をぎちぎちに（`src/win/app.cpp`・`layout.cpp`・`render.cpp`）
- 中身の文字（ラベルと値）の高さを、「DEFENSIVE POWER」＋数字 3 桁が枠の幅（右列 272 の 0.9）にちょうど入る最大のサイズにする。フォント作成時に `GetTextExtentPoint32` で測って決める（`measureCommandInnerW` と同じ流れ）。
- 「STATUS」は黄色のまま、中身より一回り大きいフォント（中身 + 約 4px）。
- 行の高さ（`statusRowH`）と STATUS の高さからレイアウトの `statusH` を決める（`App` に持たせて `layout.cpp` へ渡す）。CONDITION がつぶれすぎないよう、`condMinH` の範囲で収める。

## テスト（先に書く。`tests/test_revision51.cpp`）
- 分隊から分隊: `splitSquadron(分隊 id, n)` が成功し、新しい分隊は親の分隊のまわり（半径 100）にいて隻数 1、上限 20 は守る。`splitFailureReason` は分隊からでも空文字（上限のときだけ理由）。既存の「分隊からは発艦できない」テスト（`test_squads_rules.cpp` など）は新仕様に直す。
- 視界: ゲーム既定の分隊の `searchRadiusOf` が 150。
- 追従: 見える敵へ `orderFollow` が成功し、目標が動くと `dest` がついていく／見えない・味方・自分は失敗／`setDestination`・`orderGather`・`warpFleet` で解除／目標が撃破・視界外になったら最後に見た位置まで行って止まる／分隊でも同じ／`orderFollowFor` が複数に効く／セーブの往復で追従が残る。
- 既存テストの「TDOS-SAVE 15」→ 16。win の描画・クリック・STATUS のサイズは、この PC では確かめられない。

## 文書
PLAN.md（段階 109）、DESIGN.md、`docs/plans/62-revision51.md`、`docs/cpu-principles.md`（分隊から分隊を出せる点だけ。CPU は今までどおり）、記憶。

## 検証
g++ で全テスト → CPU 対 CPU の試行（既存どおり決着するか）→ commit・push → CI 成功と alpha の更新を確認。画面・操作は実機確認待ちと伝える。

## リスク
- 分隊から分隊を出せると、分隊が増えて上限 20 までの運用が速くなる（意図した変更）。
- 追従中の分隊は、敵旗艦に近づくと「他人の旗艦に近づけない」処理で押し戻される。追いつけない動きは実機で見て調整する。
- STATUS の文字サイズはフォントの実測で決まるので、PC によって数 px 変わりうる。
