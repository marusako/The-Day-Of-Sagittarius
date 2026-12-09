#pragma once
// ONLINE 対戦の「かんたん接続」: libjuice（ICE）で UDP の穴あけをし、接続コードを交換した相手と信頼できる通信（ReliableChannel）でつなぐ。
// windows.h は含めない。TURN（中継）は使わないので、穴あけに失敗する回線ではつながらない。
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/reliable.h"
#include "net.h"

struct juice_agent;

namespace tdos {
namespace win {

// 既定の STUN サーバー（自分の外側のアドレスを知るためだけに使う。通信の中身は通らない）。
constexpr const char* kDefaultStunHost = "stun.l.google.com";
constexpr int kDefaultStunPort = 19302;

class IceTransport : public LinkTransport {
public:
    enum class Phase {
        Idle,        // start 前
        Gathering,   // 自分の候補（接続の手がかり）を集めている
        Ready,       // 自分のコードができた。相手のコードを待っている
        Connecting,  // 相手のコードを渡して、接続確認中
        Connected,   // つながった（Transport として使える）
        Failed,      // 失敗（failReason に日本語の理由）
    };

    IceTransport();
    ~IceTransport() override;
    IceTransport(const IceTransport&) = delete;
    IceTransport& operator=(const IceTransport&) = delete;

    // 候補の収集を始める。失敗したら false と日本語の理由。
    bool start(const std::string& stunHost, int stunPort, std::string& error);
    Phase phase();
    const std::string& failReason() const { return failReason_; }
    // Ready 以降: 自分の接続コード（相手に送る文字列）。まだなら空。
    std::string localCode();
    // 相手の接続コードを渡して接続確認を始める（Ready になってから）。失敗したら false と日本語の理由。
    bool setRemoteCode(const std::string& text, std::string& error);

    // Transport（Connected のあとに使う。内部で ReliableChannel を動かす）
    void send(const std::vector<unsigned char>& message) override;
    bool receive(std::vector<unsigned char>& message) override;
    bool alive() const override;
    unsigned long long idleMs() const override;

    // libjuice のコールバック（別スレッドから呼ばれる）。内部用。
    void onState(int state);
    void onGatheringDone();
    void onRecv(const char* data, size_t size);

private:
    class Link;  // juice の送受信を DatagramLink にしたもの
    void pump();
    static unsigned long long nowMs();

    juice_agent* agent_ = nullptr;
    std::mutex mutex_;
    std::vector<std::vector<unsigned char>> inbox_;  // コールバックが入れ、メインスレッドが取り出す
    std::atomic<int> state_{0};
    std::atomic<bool> gatherDone_{false};
    std::atomic<unsigned long long> lastRecvMs_{0};
    bool remoteSet_ = false;
    unsigned long long startedMs_ = 0, remoteSetMs_ = 0, connectedMs_ = 0;
    std::string failReason_;
    std::unique_ptr<Link> link_;
    std::unique_ptr<ReliableChannel> channel_;
};

// 接続確認のあいだ、画面へ出す案内（失敗のときの案内文）。
std::string iceFailureGuidance();

}  // namespace win
}  // namespace tdos
