// ONLINE で艦隊名・軍名を相手と交換して、画面に出す名前に反映する（握手 + core/view.h の TeamNames 版）。
#include <string>
#include <vector>
#include "core/lockstep.h"
#include "core/netproto.h"
#include "core/sim.h"
#include "core/view.h"
#include "test_main.h"

using namespace tdos;

namespace {

const StatusAllocation kAlloc = {34, 33, 33};

void pumpAll(OnlineHandshake& host, OnlineHandshake& guest, MemoryLink& link) {
    for (int i = 0; i < 10; ++i) {
        guest.update(link.a());
        host.update(link.b());
    }
}

Fleet flagshipOf(Battle& b, int team) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == 1 && f.index == 1) return f;
    return Fleet();
}

}  // namespace

TEST(hello_carries_names) {
    Hello h{"build", kAlloc, PlayerNames{"ゆうしゃ", "ぐんたい"}};
    Hello out;
    CHECK(decodeHello(encodeHello(h), out));
    CHECK_EQ(out.names.fleetName, std::string("ゆうしゃ"));
    CHECK_EQ(out.names.armyName, std::string("ぐんたい"));
}

TEST(start_carries_host_names) {
    BattleConfig c;
    c.playersPerTeam = 1;
    PlayerNames in{"しゅさい", ""}, out;
    BattleConfig got;
    CHECK(decodeStart(encodeStart(c, in), got, &out));
    CHECK_EQ(out.fleetName, std::string("しゅさい"));
    CHECK_EQ(out.armyName, std::string(""));
    CHECK(decodeStart(encodeStart(c), got));  // 名前なしでも読める（既存の呼び方）
}

TEST(handshake_exchanges_names_both_ways) {
    MemoryLink link;
    OnlineHandshake host(OnlineHandshake::Role::Host, "b", kAlloc, WeaponTuning{}, PlayerNames{"ホスト艦隊", "ホスト軍"});
    OnlineHandshake guest(OnlineHandshake::Role::Guest, "b", kAlloc, WeaponTuning{}, PlayerNames{"ゲスト艦隊", "ゲスト軍"});
    pumpAll(host, guest, link);
    CHECK(host.done() && guest.done());
    CHECK_EQ(host.peerNames().fleetName, std::string("ゲスト艦隊"));
    CHECK_EQ(host.peerNames().armyName, std::string("ゲスト軍"));
    CHECK_EQ(guest.peerNames().fleetName, std::string("ホスト艦隊"));
    CHECK_EQ(guest.peerNames().armyName, std::string("ホスト軍"));
}

TEST(display_names_use_each_teams_name) {
    Battle b(BattleConfig{});
    TeamNames n;
    n.fleet[0] = "赤の艦隊";
    n.fleet[1] = "青の艦隊";
    n.army[0] = "赤軍";
    n.army[1] = "青軍";
    const Fleet a = flagshipOf(b, 0), e = flagshipOf(b, 1);
    CHECK_EQ(displayFleetName(a, n), std::string("赤の艦隊"));
    CHECK_EQ(displayFleetName(e, n), std::string("青の艦隊"));
    CHECK_EQ(conditionFleetName(e, n), std::string("青の艦隊"));
    CHECK_EQ(mapFleetName(e, n), std::string("★青の艦隊"));
    CHECK_EQ(armyNameOf(a, n), std::string("赤軍"));
    CHECK_EQ(armyNameOf(e, n), std::string("青軍"));
}

TEST(display_names_fall_back_when_team_has_no_name) {
    Battle b(BattleConfig{});
    TeamNames n;  // OFFLINE: team 0 だけに名前
    n.fleet[0] = "じぶん";
    n.army[0] = "じぶん軍";
    const Fleet e = flagshipOf(b, 1);
    CHECK_EQ(displayFleetName(e, n), fleetName(e));
    CHECK_EQ(armyNameOf(e, n), std::string(""));
    CHECK_EQ(displayFleetName(flagshipOf(b, 0), n), std::string("じぶん"));
}
