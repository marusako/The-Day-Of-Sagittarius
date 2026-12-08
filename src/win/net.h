#pragma once
// ONLINE 対戦の通信（Winsock の TCP）。windows.h は含めない（ソケットは uintptr_t で持つ）。
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/lockstep.h"
#include "core/netproto.h"

namespace tdos {
namespace win {

constexpr int kDefaultOnlinePort = 47000;

// 実行ファイルのビルド ID（updater と同じ値。相手と同じビルドでないと接続を断る）。
std::string onlineBuildId();

// このPCのアドレス（相手に伝えるために画面へ出す）。IPv4 は最大 2 つ（127.* と 169.254.*、100.64.0.0/10 を除く）、グローバルな IPv6 は 1 つ。
std::vector<std::string> localIpAddresses();

// 切断を調べられる Transport（TCP の接続も、あとの ICE の接続も、これを実装する）。
class LinkTransport : public Transport {
public:
    virtual bool alive() const = 0;
    // 最後に相手から何かが届いてからの時間（ミリ秒。つながった直後は、つながってからの時間）。通信待ち・タイムアウトの判定に使う。
    virtual unsigned long long idleMs() const = 0;
};

// つながった TCP を、メッセージ単位の Transport として使う（ノンブロッキング）。
class TcpTransport : public LinkTransport {
public:
    explicit TcpTransport(uintptr_t sock);  // 所有する。ノンブロッキングにして TCP_NODELAY を付ける
    ~TcpTransport() override;
    TcpTransport(const TcpTransport&) = delete;
    TcpTransport& operator=(const TcpTransport&) = delete;

    void send(const std::vector<unsigned char>& message) override;
    bool receive(std::vector<unsigned char>& message) override;
    bool alive() const override { return alive_; }
    unsigned long long idleMs() const override;

private:
    void pump();  // 送れるだけ送り、読めるだけ読む
    uintptr_t sock_;
    bool alive_ = true;
    unsigned long long lastRecvMs_ = 0;  // 最後に受け取った時刻（GetTickCount64）
    std::vector<unsigned char> out_;
    FrameReader reader_;
};

// 主催側: 待ち受け。
class TcpListener {
public:
    TcpListener() = default;
    ~TcpListener();
    TcpListener(const TcpListener&) = delete;
    TcpListener& operator=(const TcpListener&) = delete;
    bool start(int port, std::string& error);      // 失敗したら error に日本語の理由
    std::unique_ptr<TcpTransport> accept();         // 来ていなければ nullptr
private:
    uintptr_t sock_ = ~static_cast<uintptr_t>(0);
};

// 参加側: 非同期の接続。
class TcpConnector {
public:
    enum class State { Idle, Connecting, Connected, Failed };
    TcpConnector() = default;
    ~TcpConnector();
    TcpConnector(const TcpConnector&) = delete;
    TcpConnector& operator=(const TcpConnector&) = delete;
    bool start(const std::string& host, int port, std::string& error);
    State poll();                                    // 10 秒でタイムアウト（Failed）
    std::unique_ptr<TcpTransport> take();            // Connected のとき 1 回だけ取り出せる
    const std::string& error() const { return error_; }
private:
    void closeSocket();
    uintptr_t sock_ = ~static_cast<uintptr_t>(0);
    State state_ = State::Idle;
    unsigned long long startedMs_ = 0;
    std::string error_;
};

class IceTransport;  // ice.h

// ONLINE 対戦の実行時の状態（出撃準備で作り、対戦が終わる・タイトルへ戻ると破棄する）。
struct OnlineRuntime {
    std::unique_ptr<TcpListener> listener;
    std::unique_ptr<TcpConnector> connector;
    std::unique_ptr<LinkTransport> link;
    IceTransport* ice = nullptr;  // かんたん接続のとき、link の実体（link が持つ。つながって握手に入ったら使わない）
    bool codeShown = false;       // 自分のコードを画面へ出した
    int icePhaseShown = -1;       // 状況の文を出した段階（同じ文を毎回書き直さない）
    std::unique_ptr<OnlineHandshake> handshake;
    std::unique_ptr<LockstepSession> session;
    int myTeam = 0;
};

}  // namespace win
}  // namespace tdos
