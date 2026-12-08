#include "ice.h"

#include <juice/juice.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <sstream>

#include "core/connect_code.h"

namespace tdos {
namespace win {

namespace {

constexpr unsigned long long kGatherTimeoutMs = 15000;   // 候補が集まらない（STUN に届かない）
constexpr unsigned long long kConnectTimeoutMs = 20000;  // 相手のコードを渡してから、つながるまで
constexpr size_t kMaxCodeCandidates = 8;

void cbState(juice_agent_t*, juice_state_t state, void* user) { static_cast<IceTransport*>(user)->onState(static_cast<int>(state)); }
void cbGatheringDone(juice_agent_t*, void* user) { static_cast<IceTransport*>(user)->onGatheringDone(); }
void cbRecv(juice_agent_t*, const char* data, size_t size, void* user) { static_cast<IceTransport*>(user)->onRecv(data, size); }

const char* typeName(int t) {
    switch (t) {
        case 1: return "srflx";
        case 2: return "prflx";
        case 3: return "relay";
        default: return "host";
    }
}

int typeFromName(const std::string& s) {
    if (s == "srflx") return 1;
    if (s == "prflx") return 2;
    if (s == "relay") return 3;
    return 0;
}

bool startsWith(const std::string& s, const char* p) { return s.compare(0, std::char_traits<char>::length(p), p) == 0; }

// libjuice の自分の説明（SDP）→ ConnectCode。UDP の候補だけを、優先度の高い順に最大 8 個。リンクローカルは相手に届かないので除く。
ConnectCode codeFromSdp(const std::string& sdp) {
    ConnectCode code;
    std::istringstream in(sdp);
    std::string line;
    std::vector<IceCandidate> all;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (startsWith(line, "a=ice-ufrag:")) code.ufrag = line.substr(12);
        else if (startsWith(line, "a=ice-pwd:")) code.pwd = line.substr(10);
        else if (startsWith(line, "a=candidate:")) {
            std::istringstream t(line.substr(12));
            std::string foundation, transport, ip, typ, typeWord;
            int component = 0, port = 0;
            unsigned long long priority = 0;
            if (!(t >> foundation >> component >> transport >> priority >> ip >> port >> typ >> typeWord)) continue;
            if (typ != "typ" || (transport != "UDP" && transport != "udp")) continue;
            if (ip.compare(0, 4, "fe80") == 0 || ip.compare(0, 8, "169.254.") == 0 || ip.find('%') != std::string::npos) continue;
            IceCandidate c;
            c.ip = ip;
            c.port = port;
            c.type = typeFromName(typeWord);
            c.priority = static_cast<unsigned>(priority);
            ConnectCode probe;
            probe.candidates.push_back(c);
            if (encodeConnectCode(probe).empty()) continue;  // コードにできない形（変わった表記）は使わない
            all.push_back(c);
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const IceCandidate& a, const IceCandidate& b) { return a.priority > b.priority; });
    if (all.size() > kMaxCodeCandidates) all.resize(kMaxCodeCandidates);
    code.candidates = all;
    return code;
}

// ConnectCode → libjuice に渡す相手の説明（SDP）。
std::string sdpFromCode(const ConnectCode& c) {
    std::string s = "a=ice-ufrag:" + c.ufrag + "\r\na=ice-pwd:" + c.pwd + "\r\n";
    int i = 1;
    for (const IceCandidate& k : c.candidates) {
        s += "a=candidate:" + std::to_string(i++) + " 1 UDP " + std::to_string(k.priority) + " " + k.ip + " " + std::to_string(k.port) +
             " typ " + typeName(k.type) + "\r\n";
    }
    return s;
}

}  // namespace

// juice の送受信を DatagramLink にする。受信は、コールバックが inbox_ に入れたものを取り出す。
class IceTransport::Link : public DatagramLink {
public:
    explicit Link(IceTransport& owner) : o_(owner) {}
    void sendDatagram(const std::vector<unsigned char>& d) override {
        if (d.empty() || d.size() > kMaxDatagramBytes || !o_.agent_) return;
        juice_send(o_.agent_, reinterpret_cast<const char*>(d.data()), d.size());  // 失敗（バッファ満杯など）は再送に任せる
    }
    bool recvDatagram(std::vector<unsigned char>& d) override {
        std::lock_guard<std::mutex> lock(o_.mutex_);
        if (o_.inbox_.empty()) return false;
        d = std::move(o_.inbox_.front());
        o_.inbox_.erase(o_.inbox_.begin());
        return true;
    }

private:
    IceTransport& o_;
};

IceTransport::IceTransport() = default;

IceTransport::~IceTransport() {
    if (agent_) juice_destroy(agent_);  // コールバックのスレッドを止めてから、メンバーが消える
    agent_ = nullptr;
}

unsigned long long IceTransport::nowMs() {
    return static_cast<unsigned long long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool IceTransport::start(const std::string& stunHost, int stunPort, std::string& error) {
    if (agent_) {
        error = "すでに開始しています";
        return false;
    }
    juice_config_t cfg = {};
    cfg.concurrency_mode = JUICE_CONCURRENCY_MODE_POLL;
    cfg.stun_server_host = stunHost.c_str();
    cfg.stun_server_port = static_cast<uint16_t>(stunPort);
    cfg.cb_state_changed = cbState;
    cfg.cb_gathering_done = cbGatheringDone;
    cfg.cb_recv = cbRecv;
    cfg.user_ptr = this;
    agent_ = juice_create(&cfg);
    if (!agent_) {
        error = "接続の準備に失敗しました";
        return false;
    }
    link_ = std::make_unique<Link>(*this);
    channel_ = std::make_unique<ReliableChannel>(*link_);
    startedMs_ = nowMs();
    lastRecvMs_ = startedMs_;
    if (juice_gather_candidates(agent_) != JUICE_ERR_SUCCESS) {
        error = "自分の接続情報を集められませんでした（ネットワークにつながっているか確認してください）";
        juice_destroy(agent_);
        agent_ = nullptr;
        return false;
    }
    return true;
}

void IceTransport::onState(int state) { state_ = state; }
void IceTransport::onGatheringDone() { gatherDone_ = true; }
void IceTransport::onRecv(const char* data, size_t size) {
    if (size == 0) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        inbox_.emplace_back(reinterpret_cast<const unsigned char*>(data), reinterpret_cast<const unsigned char*>(data) + size);
    }
    lastRecvMs_ = nowMs();
}

IceTransport::Phase IceTransport::phase() {
    if (!agent_) return failReason_.empty() ? Phase::Idle : Phase::Failed;
    if (!failReason_.empty()) return Phase::Failed;
    const unsigned long long now = nowMs();
    const int st = state_.load();
    if (st == JUICE_STATE_FAILED) {
        failReason_ = "つながりませんでした。" + iceFailureGuidance();
        return Phase::Failed;
    }
    if (!remoteSet_) {
        if (gatherDone_) return Phase::Ready;
        if (now - startedMs_ > kGatherTimeoutMs) {
            failReason_ = "自分の接続情報を集められませんでした（ネットワークにつながっているか、STUN サーバーに届くか確認してください）";
            return Phase::Failed;
        }
        return Phase::Gathering;
    }
    if (st == JUICE_STATE_CONNECTED || st == JUICE_STATE_COMPLETED) {
        if (connectedMs_ == 0) {
            connectedMs_ = now;
            lastRecvMs_ = now;  // つながった時点を、通信待ちの起点にする
        }
        // 通信が切れたら Failed にはしない（alive() が false になる）。
        return Phase::Connected;
    }
    if (now - remoteSetMs_ > kConnectTimeoutMs) {
        failReason_ = "つながりませんでした。" + iceFailureGuidance();
        return Phase::Failed;
    }
    return Phase::Connecting;
}

std::string IceTransport::localCode() {
    if (!agent_ || !gatherDone_) return std::string();
    char buf[JUICE_MAX_SDP_STRING_LEN] = {};
    if (juice_get_local_description(agent_, buf, sizeof buf) != JUICE_ERR_SUCCESS) return std::string();
    const ConnectCode code = codeFromSdp(buf);
    if (code.ufrag.empty() || code.pwd.empty() || code.candidates.empty()) return std::string();
    return encodeConnectCode(code);
}

bool IceTransport::setRemoteCode(const std::string& text, std::string& error) {
    if (!agent_ || remoteSet_) {
        error = "接続の準備ができていません";
        return false;
    }
    ConnectCode code;
    if (!decodeConnectCode(text, code, error)) return false;
    if (code.candidates.empty() || code.ufrag.empty() || code.pwd.empty()) {
        error = "接続コードに接続情報が入っていません";
        return false;
    }
    if (juice_set_remote_description(agent_, sdpFromCode(code).c_str()) != JUICE_ERR_SUCCESS) {
        error = "相手の接続コードを受け付けられませんでした";
        return false;
    }
    juice_set_remote_gathering_done(agent_);
    remoteSet_ = true;
    remoteSetMs_ = nowMs();
    return true;
}

void IceTransport::pump() {
    if (channel_) channel_->update(nowMs());
}

void IceTransport::send(const std::vector<unsigned char>& message) {
    if (!channel_) return;
    channel_->send(message);
    pump();
}

bool IceTransport::receive(std::vector<unsigned char>& message) {
    if (!channel_) return false;
    pump();
    return channel_->receive(message);
}

bool IceTransport::alive() const {
    if (!channel_ || !agent_) return false;
    if (state_.load() == JUICE_STATE_FAILED) return false;
    return channel_->alive();
}

unsigned long long IceTransport::idleMs() const {
    const unsigned long long last = lastRecvMs_.load();
    const unsigned long long now = nowMs();
    return now > last ? now - last : 0;
}

std::string iceFailureGuidance() {
    return "回線の種類によっては、この方式でつながらないことがあります。IPv6 が使える場合は IPv6 の直接接続を、"
           "同じ Wi-Fi の相手には家庭内のIPアドレスでの直接接続を試してください。";
}

}  // namespace win
}  // namespace tdos
