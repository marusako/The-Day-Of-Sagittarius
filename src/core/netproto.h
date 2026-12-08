#pragma once
// 段階 139a: 通信の枠組み。フレーム（長さ + 本体）・握手のメッセージ（Hello / Start / Reject）・OnlineHandshake。
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/lockstep.h"
#include "core/rules.h"
#include "core/sim.h"
#include "core/tuning.h"

namespace tdos {

constexpr size_t kMaxFrameBytes = 65536;

// 長さ（u32 リトルエンディアン）+ 本体。本体が kMaxFrameBytes を超えるときは空の vector を返す。
std::vector<unsigned char> encodeFrame(const std::vector<unsigned char>& payload);

// 流れてくるバイト列からフレームを取り出す。
class FrameReader {
public:
    void append(const unsigned char* data, size_t n);
    bool next(std::vector<unsigned char>& payload);
    bool broken() const { return broken_; }

private:
    void checkLength();
    std::vector<unsigned char> buf_;
    size_t pos_ = 0;
    bool broken_ = false;
};

enum class NetMsgType : unsigned char { Hello = 16, Start = 17, Reject = 18 };

// 画面に出す名前（UTF-8）。艦隊名と軍名。それぞれ 0〜kMaxNameBytes バイト（受け取った側が clampFleetName などで丸める）。
constexpr size_t kMaxNameBytes = 96;
struct PlayerNames {
    std::string fleetName, armyName;
};

struct Hello {
    std::string buildId;  // 0〜64 バイト
    StatusAllocation allocation;
    PlayerNames names;  // 参加側の名前
};

std::vector<unsigned char> encodeHello(const Hello& h);
bool decodeHello(const std::vector<unsigned char>& bytes, Hello& out);
// Start には、主催側の名前を添える（参加側が相手の名前を知るため）。
std::vector<unsigned char> encodeStart(const BattleConfig& c, const PlayerNames& hostNames = PlayerNames());
bool decodeStart(const std::vector<unsigned char>& bytes, BattleConfig& out, PlayerNames* hostNames = nullptr);
std::vector<unsigned char> encodeReject(const std::string& reason);  // reason は 0〜200 バイト
bool decodeReject(const std::vector<unsigned char>& bytes, std::string& reason);

// 握手。host は team 0、guest は team 1。
class OnlineHandshake {
public:
    enum class Role { Host, Guest };
    OnlineHandshake(Role role, const std::string& buildId, const StatusAllocation& myAllocation, const WeaponTuning& tune,
                    const PlayerNames& myNames = PlayerNames());
    void update(Transport& t);
    bool done() const { return done_; }
    bool failed() const { return failed_; }
    std::string failReason() const { return reason_; }
    const BattleConfig& config() const { return config_; }
    // 相手の名前（握手が終わったあとに読める）。
    const PlayerNames& peerNames() const { return peerNames_; }
    int myTeam() const { return role_ == Role::Host ? 0 : 1; }

private:
    void fail(const std::string& reason) {
        failed_ = true;
        reason_ = reason;
    }
    Role role_;
    std::string buildId_;
    StatusAllocation alloc_;
    WeaponTuning tune_;
    PlayerNames myNames_, peerNames_;
    BattleConfig config_;
    bool sentHello_ = false;
    bool done_ = false, failed_ = false;
    std::string reason_;
};

}  // namespace tdos
