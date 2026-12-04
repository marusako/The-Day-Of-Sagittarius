# 修正プラン 30（段階 56: 1v1 の CONDITION 欄に敵の情報）

## Context
1v1 の CONDITION 欄は、いまロックオン中の敵を出している。ユーザーは、ここに「B 敵の情報」を出すことを選んだ。索敵の駆け引きを見やすくするのが目的。3v3・5v5 の表示（味方の旗艦の一覧）は変えない。

## 表示（1v1 のとき。味方にほかのプレイヤーの旗艦がいない場合）
```
CONDITION OF YOUR SIDE
▶ 見えている敵分隊      3
▶ 敵旗艦           発見中 / 12 秒前 / 未発見
▶ 方向                北東 / —
```
- **見えている敵分隊**: 自チーム（team 0）から見えている、生きている敵分隊の数。
- **敵旗艦**:
  - 見えている間は「発見中」と出す。
  - 見失ったら、最後に見てからの時間を出す。60 秒未満は「N 秒前」、それ以上は「N 分前」。
  - 一度も見ていなければ「未発見」と出す。
  - 撃破したら「撃破」と出す。
- **方向**: 自分の旗艦から見た、敵旗艦の位置の 8 方位（北・北東・東・南東・南・南西・西・北西。画面の上が北）。
  - 発見中はいまの位置、見失ったら最後に見た位置を使う。
  - 未発見・撃破のときは「—」。
- 1v1 では、行をクリックしても何も選ばない。

## core（テストあり）
- `src/core/view.h/.cpp` に、記憶を持つ小さなクラスを足す。
  ```cpp
  class EnemyIntelTracker {
  public:
      void update(const Battle& b, int team);  // 毎 tick 呼ぶ。敵旗艦が見えていれば位置と tick を覚える
      void reset();                             // 新しい対戦・ロードのとき
      EnemyIntel intel(const Battle& b, int team, int player) const;
  };
  struct EnemyIntel {
      int visibleSquads;
      enum class Flagship { Unknown, Visible, Lost, Destroyed } flagship;
      int secondsSinceSeen;    // Lost のとき
      std::string direction;   // 8 方位（UTF-8）。分からなければ空
  };
  std::string compassDirection(Vec2 from, Vec2 to);  // 上（-y）が北
  std::string enemyIntelAgoText(int seconds);        // "12 秒前" / "2 分前"
  ```
- 1v1 の敵旗艦は 1 隻。それでも、複数いるときは自分の旗艦に近いもの（見えているものを優先）を対象にしておく。
- 記憶はセーブしない。ロードしたら「未発見」から始める（CPU の AI と同じ扱い）。

## win
- `App` に `EnemyIntelTracker intel` を持たせる。
  - 対戦の開始・再戦・ロードで `reset` する。
  - 戦闘の tick のあと（`battle.tick()` の直後）に `update` する。
- `render.cpp` の `drawCondition`: 1v1 なら上の 3 行を描く。
  - 左にオレンジの矢印、右寄せで値。いまの行の描き方（`conditionRowRect`、文字の大きさの決め方）を流用する。
  - 1v1 かどうかは、`conditionIds` と同じ判定（味方にほかのプレイヤーの旗艦がいない）を core の関数 `hasAllyFlagships` にして共用する。
- `app.cpp` の `conditionFleetAt`: 1v1 なら -1 を返す。

## テスト（`tests/test_revision30.cpp`）
- `compassDirection`:
  - 8 方位のそれぞれの代表点で、正しい名前が出る。
  - 境界（22.5° ずつ）が分かれている。
  - 同じ点のときは空になる。
- `enemyIntelAgoText`: 0・59 秒は「N 秒前」、60・125 秒は「N 分前」。
- Tracker:
  - 見えていない間は Unknown。
  - 見えたら Visible（方向はいまの位置への方位）。
  - 見えなくなったら Lost になり、秒数が tick とともに増え、方向は最後に見た位置への方位。
  - 撃破されたら Destroyed。
  - `reset` で Unknown に戻る。
- `visibleSquads`: 見えている敵分隊だけを数える（見えていないもの・死んだもの・旗艦は数えない）。
- `hasAllyFlagships`: 1v1 では false、3v3 では true。

## 進め方（role-loop）
1. このプランを `docs/plans/41-revision30.md` に保存する。
2. tester がテストを書き、落ちることを確かめる。
3. implementer が core → win の順で実装する。
4. 本体が次をする。
   - テストを走らせ、差分を確かめる。
   - commit・push し、CI を待って、dev が HEAD と一致するかを確かめる。
   - DESIGN、PLAN、メモを更新する。

## 検証
- core のテストが 0 failures。
- 実機（1v1）で次を見る。
  - 敵分隊を見ると数が増える。
  - 敵旗艦を見ると「発見中」になり、見失うと秒数が進む。
  - 方向が画面の向きと合う。
- 3v3 の表示は変わらない。

## 留意
- 費用の見込みは $4〜7。

## 補足（テストを書いたあとに決めたこと）
- `bool hasAllyFlagships(const Battle& b, int selectedId)`。宣言は `core/view.h`。
- 「N 分前」は切り捨て。一度も見ていなくても、撃破されたら「撃破」。
- 自分の旗艦がいないときは方向を空にする。敵旗艦がどれも見えていないときは、最後に見たのが新しいものを対象にする。
- 秒数は、最後に見えた `update` の tick からの経過。方向は、いまの自分の旗艦から最後に見た位置へ。
