// winsock2.h は windows.h より前に include する
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "net.h"

#include <algorithm>

#ifndef TDOS_BUILD_ID
#define TDOS_BUILD_ID "dev"
#endif

namespace tdos {
namespace win {

namespace {

constexpr uintptr_t kInvalidSock = ~static_cast<uintptr_t>(0);
constexpr unsigned long long kConnectTimeoutMs = 10000;

bool ensureWinsock() {
    static bool started = false;
    static bool ok = false;
    if (!started) {
        started = true;
        WSADATA wsa;
        ok = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }
    return ok;
}

SOCKET asSocket(uintptr_t s) { return static_cast<SOCKET>(s); }

void setNonBlocking(SOCKET s) {
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
}

void closeSock(uintptr_t& s) {
    if (s != kInvalidSock) closesocket(asSocket(s));
    s = kInvalidSock;
}

}  // namespace

std::string onlineBuildId() { return TDOS_BUILD_ID; }

std::vector<std::string> localIpAddresses() {
    std::vector<std::string> ips;
    if (!ensureWinsock()) return ips;
    char host[256] = {};
    if (gethostname(host, sizeof(host) - 1) != 0) return ips;
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) return ips;
    for (const addrinfo* p = res; p; p = p->ai_next) {
        const sockaddr_in* sa = reinterpret_cast<const sockaddr_in*>(p->ai_addr);
        char buf[INET_ADDRSTRLEN] = {};
        if (!inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof(buf))) continue;
        const std::string ip = buf;
        if (ip.compare(0, 4, "127.") == 0 || ip.compare(0, 8, "169.254.") == 0) continue;
        if (std::find(ips.begin(), ips.end(), ip) == ips.end()) ips.push_back(ip);
    }
    freeaddrinfo(res);
    std::stable_partition(ips.begin(), ips.end(), [](const std::string& s) { return s.compare(0, 4, "100.") == 0; });
    return ips;
}

// ---- TcpTransport ----

TcpTransport::TcpTransport(uintptr_t sock) : sock_(sock) {
    const SOCKET s = asSocket(sock_);
    setNonBlocking(s);
    BOOL nodelay = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));
}

TcpTransport::~TcpTransport() { closeSock(sock_); }

void TcpTransport::pump() {
    if (sock_ == kInvalidSock) return;
    const SOCKET s = asSocket(sock_);
    // 送る
    while (alive_ && !out_.empty()) {
        const int n = ::send(s, reinterpret_cast<const char*>(out_.data()), static_cast<int>(std::min<size_t>(out_.size(), 65536)), 0);
        if (n > 0) {
            out_.erase(out_.begin(), out_.begin() + n);
        } else {
            if (WSAGetLastError() != WSAEWOULDBLOCK) alive_ = false;
            break;
        }
    }
    // 読む
    unsigned char buf[4096];
    while (alive_) {
        const int n = ::recv(s, reinterpret_cast<char*>(buf), static_cast<int>(sizeof(buf)), 0);
        if (n > 0) {
            reader_.append(buf, static_cast<size_t>(n));
        } else if (n == 0) {
            alive_ = false;  // 相手が閉じた
        } else {
            if (WSAGetLastError() != WSAEWOULDBLOCK) alive_ = false;
            break;
        }
    }
    if (reader_.broken()) alive_ = false;
}

void TcpTransport::send(const std::vector<unsigned char>& message) {
    if (!alive_) return;
    const std::vector<unsigned char> frame = encodeFrame(message);
    if (frame.empty()) {  // 大きすぎるメッセージ（起きないはず）
        alive_ = false;
        return;
    }
    out_.insert(out_.end(), frame.begin(), frame.end());
    pump();
    if (out_.size() > (1u << 20)) alive_ = false;  // 相手が読まないまま 1MB たまったら切る
}

bool TcpTransport::receive(std::vector<unsigned char>& message) {
    pump();
    return reader_.next(message);  // 切断後も、すでに届いた分は取り出せる
}

// ---- TcpListener ----

TcpListener::~TcpListener() { closeSock(sock_); }

bool TcpListener::start(int port, std::string& error) {
    if (!ensureWinsock()) {
        error = "通信を初期化できませんでした";
        return false;
    }
    closeSock(sock_);
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        error = "通信の準備に失敗しました";
        return false;
    }
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<u_short>(port));
    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(s, 1) != 0) {
        error = "このポートは使えません（ほかで使われている可能性があります）";
        closesocket(s);
        return false;
    }
    setNonBlocking(s);
    sock_ = static_cast<uintptr_t>(s);
    return true;
}

std::unique_ptr<TcpTransport> TcpListener::accept() {
    if (sock_ == kInvalidSock) return nullptr;
    const SOCKET c = ::accept(asSocket(sock_), nullptr, nullptr);
    if (c == INVALID_SOCKET) return nullptr;
    return std::make_unique<TcpTransport>(static_cast<uintptr_t>(c));
}

// ---- TcpConnector ----

TcpConnector::~TcpConnector() { closeSock(sock_); }

void TcpConnector::closeSocket() { closeSock(sock_); }

bool TcpConnector::start(const std::string& host, int port, std::string& error) {
    closeSocket();
    state_ = State::Idle;
    if (!ensureWinsock()) {
        error = "通信を初期化できませんでした";
        return false;
    }
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) {
        error = "相手のアドレスが正しくありません";
        return false;
    }
    SOCKET s = ::socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == INVALID_SOCKET) {
        freeaddrinfo(res);
        error = "通信の準備に失敗しました";
        return false;
    }
    setNonBlocking(s);
    const int r = ::connect(s, res->ai_addr, static_cast<int>(res->ai_addrlen));
    freeaddrinfo(res);
    if (r != 0 && WSAGetLastError() != WSAEWOULDBLOCK) {
        closesocket(s);
        error = "接続できませんでした";
        return false;
    }
    sock_ = static_cast<uintptr_t>(s);
    state_ = State::Connecting;
    startedMs_ = GetTickCount64();
    return true;
}

TcpConnector::State TcpConnector::poll() {
    if (state_ != State::Connecting) return state_;
    const SOCKET s = asSocket(sock_);
    fd_set wr, ex;
    FD_ZERO(&wr);
    FD_ZERO(&ex);
    FD_SET(s, &wr);
    FD_SET(s, &ex);
    timeval tv = {0, 0};
    const int n = ::select(0, nullptr, &wr, &ex, &tv);
    if (n > 0) {
        int err = 0;
        int len = sizeof(err);
        getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len);
        if (FD_ISSET(s, &ex) || err != 0) {
            error_ = "接続できませんでした（相手が待ち受けていないか、通信が遮られています）";
            closeSocket();
            state_ = State::Failed;
        } else {
            state_ = State::Connected;
        }
    } else if (GetTickCount64() - startedMs_ > kConnectTimeoutMs) {
        error_ = "接続がタイムアウトしました（相手のファイアウォールの許可と、同じネットワークにいるかを確認してください）";
        closeSocket();
        state_ = State::Failed;
    }
    return state_;
}

std::unique_ptr<TcpTransport> TcpConnector::take() {
    if (state_ != State::Connected || sock_ == kInvalidSock) return nullptr;
    auto t = std::make_unique<TcpTransport>(sock_);
    sock_ = kInvalidSock;  // 所有は TcpTransport へ移った
    state_ = State::Idle;
    return t;
}

}  // namespace win
}  // namespace tdos
