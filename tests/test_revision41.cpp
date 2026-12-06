// 段階 95: 画面の名前は TORPID（中身は前のミサイル）。仕様は docs/plans/52-revision41.md。
#include <string>

#include "core/settings.h"
#include "test_main.h"

using namespace tdos;

TEST(rev41_missile_action_is_labelled_torpid) {
    CHECK_EQ(std::string(actionLabel(Action::Torpid)), std::string("TORPID"));
}
