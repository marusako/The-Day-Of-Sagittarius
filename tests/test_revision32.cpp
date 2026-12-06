// 段階 60: CPU の初動は扇形に索敵／3v3・5v5 で敵旗艦 1 隻の見張りはチームで 2 分隊。
// 仕様は docs/plans/43-revision32.md。公開の API だけで確かめる。
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/ai.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/tuning.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;
using namespace simtest;

namespace {

SetupConfig setup32(int choice, int level) {
    SetupConfig sc;
    sc.playersChoice = choice;
    sc.allyAi = level;
    sc.enemyAi = level;
    return sc;
}

void decide32(Battle& b, AiRunner& r) {
    while (b.tickCount() % kAiIntervalTicks != 0) b.tick();
    r.update(b);
}

std::vector<int> enemySquads(const Battle& b) {
    std::vector<int> v;
    for (const Fleet& f : b.fleets())
        if (f.alive && f.team == 1 && f.index >= 2) v.push_back(f.id);
    return v;
}

// 行き先が target から見張りの距離（分隊の視界の 0.85 倍）にある敵チームの分隊。
std::vector<int> watchers(const Battle& b, Vec2 target) {
    std::vector<int> v;
    const double r = b.tune().squadSearchRadius * 0.85;
    for (int id : enemySquads(b))
        if (F(b, id).hasDest && near(dist(F(b, id).dest, target), r, 1.0)) v.push_back(id);
    return v;
}

void kill32(Battle& b, int id) {
    BattleSnapshot s = b.snapshot();
    s.fleets[static_cast<size_t>(id)].alive = false;
    s.fleets[static_cast<size_t>(id)].ships = 0;
    Battle r(BattleConfig{});
    CHECK(Battle::fromSnapshot(s, r));
    b = r;
}

}  // namespace

// 開戦直後、分隊の行き先は後ろや真横ではなく、左右にも広がる。
TEST(rev32_opening_squads_fan_out_forward) {
    for (int choice = 0; choice <= 2; ++choice) {
        for (int lv = 0; lv < kAiCount; ++lv) {
            const SetupConfig sc = setup32(choice, lv);
            Battle b(toBattleConfig(sc));
            AiRunner r(sc);
            decide32(b, r);
            b.tick();
            decide32(b, r);
            double lo = b.mapW(), hi = 0.0;
            for (int id : enemySquads(b)) {
                const Fleet& f = F(b, id);
                CHECK(f.hasDest);
                CHECK(f.dest.y > f.pos.y);  // 敵チームの前は +y
                lo = std::min(lo, f.dest.x);
                hi = std::max(hi, f.dest.x);
            }
            CHECK(lo < b.mapW() * 0.25);
            CHECK(hi > b.mapW() * 0.75);
        }
    }
}

// 3v3・5v5 では、見つけた敵旗艦 1 隻へ向かう分隊はチームで 2 つ。撃破されたら 1 つ補充する。
TEST(rev32_multi_sends_only_two_watchers_per_enemy_flagship) {
    for (int choice = 1; choice <= 2; ++choice) {
        const SetupConfig sc = setup32(choice, 2);
        Battle b(toBattleConfig(sc));
        AiRunner r(sc);
        decide32(b, r);
        b.tick();
        decide32(b, r);
        const Vec2 target{b.mapW() / 2.0, b.mapH() / 2.0};
        CHECK(b.warpFleet(0, target));
        CHECK(b.warpFleet(enemySquads(b).front(), Vec2{target.x, target.y - 150.0}));
        CHECK(b.isVisible(1, 0));
        for (int id : enemySquads(b))
            if (id != enemySquads(b).front()) CHECK(b.warpFleet(id, F(b, id).pos));  // ほかの分隊は着いて止まっている
        decide32(b, r);
        std::vector<int> w = watchers(b, target);
        CHECK_EQ(w.size(), static_cast<size_t>(2));
        if (w.size() != 2) continue;
        const int survivor = w[1];
        kill32(b, w[0]);
        b.tick();
        CHECK(b.warpFleet(survivor, Vec2{target.x, target.y - 150.0}));  // 視界を保つ
        decide32(b, r);
        const std::vector<int> again = watchers(b, target);
        CHECK_EQ(again.size(), static_cast<size_t>(2));
        CHECK(std::find(again.begin(), again.end(), survivor) != again.end());
    }
}
