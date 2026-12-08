// winsock2.h は windows.h より前に include する
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include "net.h"

#include <algorithm>
#include <cstdio>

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
    std::vector<std::string> v4, v6, v6temp;
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buf(size);
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG r = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &size);
    if (r == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        r = GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &size);
    }
    if (r != NO_ERROR) return {};
    for (const IP_ADAPTER_ADDRESSES* a = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (const IP_ADAPTER_UNICAST_ADDRESS* ua = a->FirstUnicastAddress; ua; ua = ua->Next) {
            const sockaddr* sa = ua->Address.lpSockaddr;
            if (!sa) continue;
            char text[INET6_ADDRSTRLEN] = {};
            if (sa->sa_family == AF_INET) {
                const sockaddr_in* in4 = reinterpret_cast<const sockaddr_in*>(sa);
                if (!inet_ntop(AF_INET, &in4->sin_addr, text, sizeof(text))) continue;
                const std::string ip = text;
                if (ip.compare(0, 4, "127.") == 0 || ip.compare(0, 8, "169.254.") == 0) continue;
                {
                    // 100.64.0.0/10（仮想LANなど）は、相手に伝えても使えないので出さない
                    unsigned a = 0, b = 0;
                    if (std::sscanf(ip.c_str(), "%u.%u", &a, &b) == 2 && a == 100 && b >= 64 && b <= 127) continue;
                }
                if (std::find(v4.begin(), v4.end(), ip) == v4.end()) v4.push_back(ip);
            } else if (sa->sa_family == AF_INET6) {
                const sockaddr_in6* in6 = reinterpret_cast<const sockaddr_in6*>(sa);
                if ((in6->sin6_addr.s6_addr[0] & 0xE0) != 0x20) continue;  // グローバルユニキャスト（2000::/3）だけ。fe80:: などは除く
                if (ua->DadState != IpDadStatePreferred) continue;
                if (!inet_ntop(AF_INET6, &in6->sin6_addr, text, sizeof(text))) continue;
                const std::string ip = text;
                std::vector<std::string>& dst = ua->SuffixOrigin == IpSuffixOriginRandom ? v6temp : v6;  // 一時アドレス（プライバシー用）は後回し
                if (std::find(dst.begin(), dst.end(), ip) == dst.end()) dst.push_back(ip);
            }
        }
    }
    std::vector<std::string> out;
    for (size_t i = 0; i < v4.size() && i < 2; ++i) out.push_back(v4[i]);
    if (!v6.empty()) out.push_back(v6[0]);
    else if (!v6temp.empty()) out.push_back(v6temp[0]);
    return out;
}

// ---- TcpTransport ----

TcpTransport::TcpTransport(uintptr_t sock) : sock_(sock), lastRecvMs_(GetTickCount64()) {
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
            lastRecvMs_ = GetTickCount64();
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

unsigned long long TcpTransport::idleMs() const { return GetTickCount64() - lastRecvMs_; }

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
    // IPv6 のソケットで IPv4 も受ける（デュアルスタック）。IPv6 が使えない環境では IPv4 だけにする。
    SOCKET s = ::socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP);
    bool dual = s != INVALID_SOCKET;
    if (dual) {
        DWORD off = 0;
        if (setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&off), sizeof(off)) != 0) {
            closesocket(s);
            s = INVALID_SOCKET;
            dual = false;
        }
    }
    if (!dual) s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        error = "通信の準備に失敗しました";
        return false;
    }
    int rc = 0;
    if (dual) {
        sockaddr_in6 addr = {};
        addr.sin6_family = AF_INET6;
        addr.sin6_addr = in6addr_any;
        addr.sin6_port = htons(static_cast<u_short>(port));
        rc = ::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    } else {
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(static_cast<u_short>(port));
        rc = ::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    }
    if (rc != 0 || ::listen(s, 1) != 0) {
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
    hints.ai_family = AF_UNSPEC;  // IPv4・IPv6 のどちらのアドレスも受け付ける（IPv6 は 2400:… の形）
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
