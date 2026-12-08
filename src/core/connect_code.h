#pragma once
// 段階 146: 接続コード。ICE の ufrag・pwd・候補を、コピーしやすい短い文字列にする。
#include <string>
#include <vector>

namespace tdos {

struct IceCandidate {
    std::string ip;  // IPv4 の点区切り、または IPv6（小文字・RFC 5952 の圧縮形）
    int port = 0;
    int type = 0;  // 0=host 1=srflx 2=prflx 3=relay
    unsigned priority = 0;
};

struct ConnectCode {
    std::string ufrag, pwd;
    std::vector<IceCandidate> candidates;
};

// 作れないとき（候補 9 個以上、ufrag・pwd が 255 バイト超、ip・port・type の不正）は空文字。
std::string encodeConnectCode(const ConnectCode& c);
// 失敗で false と、日本語の理由（error）。
bool decodeConnectCode(const std::string& text, ConnectCode& out, std::string& error);

}  // namespace tdos
