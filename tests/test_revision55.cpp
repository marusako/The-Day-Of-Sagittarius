// 段階 116（修正 55）: レーザーの Q（ON/OFF）と Shift+Q（固定 ON）の状態遷移。仕様は docs/plans/66-revision55.md。
#include "core/view.h"
#include "test_main.h"

using namespace tdos;

TEST(rev55_plain_q_toggles_on_and_off_and_releases_a_lock) {
    CHECK_EQ(toggledLaserState(0, false), 1);  // OFF → ON
    CHECK_EQ(toggledLaserState(1, false), 0);  // ON → OFF
    CHECK_EQ(toggledLaserState(2, false), 0);  // 固定 → OFF（解除は Q）
}

TEST(rev55_shift_q_locks_from_any_state) {
    CHECK_EQ(toggledLaserState(0, true), 2);  // OFF → 固定
    CHECK_EQ(toggledLaserState(1, true), 2);  // ON → 固定（ON 状態でも発動）
    CHECK_EQ(toggledLaserState(2, true), 2);  // 固定のまま（Shift+Q では解除しない）
}

TEST(rev55_only_plain_on_turns_off_automatically) {
    CHECK(laserAutoOffAllowed(1));
    CHECK(!laserAutoOffAllowed(2));  // 固定は、敵が見えなくなっても OFF にしない
    CHECK(!laserAutoOffAllowed(0));  // OFF は対象外（何もしない）
}
