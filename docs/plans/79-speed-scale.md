# 計画 79: 速さの目盛りを 2 倍にし、開始を 2 速にする（段階 157）

ユーザー要望（2026-12-09）: 「速度が遅すぎるから、今の 4 速のスピードを 2 速として他をずらしてほしい。さらに、初期を 2 速としたい」。CPU も新しい速さで動かす（CPU の旗艦の速度レベル 2 は据え置き = 実際の速さは 2 倍）。

## 新しい仕様（core。実装は済み・既存テストを新仕様に合わせる）
- `kSpeedScale` を 0.33 → 0.66（`src/core/tuning.h`）。`fleetSpeed(level, stat) = level * (10 + stat * 0.4) * 0.66`。旗艦の速度レベルは今までどおり 0〜4。新しい速度 n の速さ = 旧版の速度 2n と同じ（新 2 = 旧 4、新 4 = 旧 8）。分隊の移動（`fleetSpeed(1, …)` に速度レベルを掛ける）も同じ係数なので 2 倍になる（旗艦との比は変わらない）。
- `laserSpeedFactor(s) = 1.0 - 0.1 * clamp(s, 0, 4)`（旧: 0.05 刻み）。同じ速さなら旧版と同じ火力（新 2 = 旧 4 = 0.8）。
- 対戦開始時の旗艦の速度: `kStartSpeed = 2`（`BattleConfig::startSpeed < 0` のとき。旧: `kMaxSpeed`）。0〜4 を明示したときはその値のまま。
- `kSimVersion` を 1 → 2（リプレイの互換）。
- CPU: `kFlagshipSpeed = 2` のまま（コードは変えない）。

## 受け入れ条件
現在、次の 12 本（28 件）が、旧仕様の期待値のために落ちる。意図（何を確かめるテストか）は変えず、期待値・数式・名前を新仕様に合わせて直す（テストの名前に旧数値が入っているものは、名前も直してよい）。それ以外のテストは変えない。直したあと、全体スイートが 0 failures になること。
- `tests/test_ai_cannon.cpp`: `ai_cannon_repeated_calls_do_not_change_damage_and_do_not_depend_on_cooldown`、`ai_beam_keeps_reducing_the_enemy_without_further_calls_and_can_decide_the_battle`（開始速度 2 のレーザー火力は 0.8 倍）
- `tests/test_command.cpp`: `cmd_toggleGather_with_only_some_gathering_gathers_everyone`、`cmd_cancelGather_returns_gathering_squads`（分隊の速さが 2 倍になり、時間が変わる）
- `tests/test_revision48.cpp`: `rev48_speed_levels_0_to_4_and_top_speed_is_about_0_15_cells_per_second`（速度 4 は 1 秒に約 0.30 マス。速度 2 が旧 4 速の約 0.15 マス）
- `tests/test_revision50.cpp`: `rev50_laser_speed_factor_is_1_to_0_8`、`rev50_laser_damage_follows_the_shooters_speed`（新しい倍率 1.0 / 0.9 / 0.8 / 0.7 / 0.6）
- `tests/test_revision69.cpp`: `rev69_fleet_speed_values`、`rev69_stat_34_speed_is_within_2_percent_of_old_formula`（旧の式の 2 倍と比べる）
- `tests/test_sim.cpp`: `battle_initial_layout_1v1`（開始速度は `kStartSpeed`）、`setDestination_stores_and_moves_by_fleetSpeed`、`arrival_not_reached_when_farther_than_one_step`
- 新しいテストを足す（`tests/test_speed_scale.cpp`）: ① `fleetSpeed(2, s)` が、旧の `fleetSpeed(4, s)`（= 4 * (10 + s*0.4) * 0.33）と等しい ② `Battle` を既定の設定で作ると、旗艦の速度が 2（`kStartSpeed`）③ `startSpeed = 0` / `4` を指定するとその値 ④ 速度 4 の旗艦は、速度 2 の旗艦の 2 倍の距離を同じ時間で進む（十分遠い目的地・同じ配分）⑤ `kSimVersion == 2`。

## 触るファイル
tests/ のみ（実装の src/ は触らない）。
