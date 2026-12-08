#include "core/reliable.h"

#include <algorithm>

namespace tdos {

// ---- LossyDatagramLink ----

LossyDatagramLink::LossyDatagramLink(LossyOptions o) : opt_(o), rng_(o.seed) {
    a_.owner = b_.owner = this;
    a_.peer = &b_;
    b_.peer = &a_;
}

void LossyDatagramLink::enqueue(Side* to, const std::vector<unsigned char>& d) {
    int lo = std::max(0, opt_.minDelayMs), hi = std::max(lo, opt_.maxDelayMs);
    int delay = lo + static_cast<int>(rng_() % static_cast<unsigned>(hi - lo + 1));
    pending_.push_back({now_ + static_cast<unsigned long long>(delay), counter_++, to, d});
}

void LossyDatagramLink::Side::sendDatagram(const std::vector<unsigned char>& d) {
    if (d.size() > kMaxDatagramBytes) return;
    LossyDatagramLink& l = *owner;
    std::uniform_real_distribution<double> u(0.0, 1.0);
    if (u(l.rng_) < l.opt_.loss) return;
    l.enqueue(peer, d);
    if (u(l.rng_) < l.opt_.duplicate) l.enqueue(peer, d);
}

bool LossyDatagramLink::Side::recvDatagram(std::vector<unsigned char>& d) {
    if (inbox.empty()) return false;
    d = std::move(inbox.front());
    inbox.pop_front();
    return true;
}

void LossyDatagramLink::advance(unsigned long long nowMs) {
    if (nowMs > now_) now_ = nowMs;
    std::vector<Pending> ready, rest;
    for (auto& p : pending_) (p.at <= now_ ? ready : rest).push_back(std::move(p));
    pending_ = std::move(rest);
    std::sort(ready.begin(), ready.end(), [](const Pending& x, const Pending& y) {
        return x.at != y.at ? x.at < y.at : x.order < y.order;
    });
    for (auto& p : ready) p.to->inbox.push_back(std::move(p.data));
}

// ---- ReliableChannel ----
// データグラム: DATA = [1][seq u32][最後の断片なら 1][中身]、ACK = [2][次に欲しい番号 u32][その次からの 64 個の受信済みビット u64]。
// ACK は keep-alive も兼ねる。

namespace {
constexpr unsigned char kData = 1, kAck = 2;
constexpr size_t kDataHeader = 6;
constexpr size_t kMaxPayload = kMaxDatagramBytes - kDataHeader;
constexpr uint32_t kWindow = 64;
constexpr unsigned long long kFirstRto = 100, kMaxRto = 1000, kKeepAliveMs = 1000, kDeadMs = 10000;

void put32(std::vector<unsigned char>& v, uint32_t x) {
    for (int i = 3; i >= 0; --i) v.push_back(static_cast<unsigned char>(x >> (8 * i)));
}
uint32_t get32(const unsigned char* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
}  // namespace

void ReliableChannel::send(const std::vector<unsigned char>& message) {
    if (message.size() > kMaxFrameBytes) return;
    size_t pos = 0;
    do {
        const size_t n = std::min(kMaxPayload, message.size() - pos);
        const bool last = pos + n == message.size();
        Out o;
        o.data.push_back(kData);
        put32(o.data, nextSeq_);
        o.data.push_back(last ? 1 : 0);
        o.data.insert(o.data.end(), message.begin() + static_cast<std::ptrdiff_t>(pos),
                      message.begin() + static_cast<std::ptrdiff_t>(pos + n));
        out_[nextSeq_++] = std::move(o);
        pos += n;
    } while (pos < message.size());
}

bool ReliableChannel::receive(std::vector<unsigned char>& message) {
    if (inbox_.empty()) return false;
    message = std::move(inbox_.front());
    inbox_.pop_front();
    return true;
}

void ReliableChannel::transmit(const std::vector<unsigned char>& d, unsigned long long now) {
    link_.sendDatagram(d);
    lastSend_ = now;
}

void ReliableChannel::sendAck(unsigned long long now) {
    std::vector<unsigned char> d;
    d.push_back(kAck);
    put32(d, expected_);
    uint64_t bits = 0;
    for (const auto& kv : in_) {
        const uint32_t off = kv.first - expected_ - 1;  // expected_ 自身は in_ に無い
        if (off < 64) bits |= uint64_t(1) << off;
    }
    put32(d, static_cast<uint32_t>(bits >> 32));
    put32(d, static_cast<uint32_t>(bits));
    transmit(d, now);
}

void ReliableChannel::handle(const std::vector<unsigned char>& d, unsigned long long) {
    if (d.empty()) return;
    if (d[0] == kData && d.size() >= kDataHeader) {
        const uint32_t seq = get32(&d[1]);
        needAck_ = true;
        const uint32_t off = seq - expected_;
        if (off >= kWindow) return;  // 受け取り済み（または遠すぎる）
        if (in_.count(seq)) return;
        In in;
        in.last = d[5] != 0;
        in.payload.assign(d.begin() + kDataHeader, d.end());
        in_[seq] = std::move(in);
        for (auto it = in_.find(expected_); it != in_.end(); it = in_.find(expected_)) {
            cur_.insert(cur_.end(), it->second.payload.begin(), it->second.payload.end());
            if (it->second.last) {
                if (cur_.size() <= kMaxFrameBytes) inbox_.push_back(std::move(cur_));
                cur_.clear();
            }
            in_.erase(it);
            ++expected_;
        }
    } else if (d[0] == kAck && d.size() >= 13) {
        const uint32_t cum = get32(&d[1]);
        const uint64_t bits = (uint64_t(get32(&d[5])) << 32) | get32(&d[9]);
        while (!out_.empty() && static_cast<int32_t>(out_.begin()->first - cum) < 0)
            out_.erase(out_.begin());
        for (int i = 0; i < 64; ++i)
            if (bits >> i & 1) out_.erase(cum + 1 + static_cast<uint32_t>(i));
    }
}

void ReliableChannel::update(unsigned long long now) {
    if (!started_) {
        started_ = true;
        lastRecv_ = lastSend_ = now;
    }
    std::vector<unsigned char> d;
    needAck_ = false;
    while (link_.recvDatagram(d)) {
        lastRecv_ = now;
        handle(d, now);
    }
    if (now - lastRecv_ >= kDeadMs) dead_ = true;
    if (needAck_) sendAck(now);
    if (!out_.empty()) {
        const uint32_t base = out_.begin()->first;
        for (auto& kv : out_) {
            if (kv.first - base >= kWindow) break;
            Out& o = kv.second;
            if (!o.sent) {
                o.sent = true;
            } else if (now - o.sentAt >= o.rto) {
                o.rto = std::min(o.rto * 2, kMaxRto);
            } else {
                continue;
            }
            o.sentAt = now;
            transmit(o.data, now);
        }
    }
    if (now - lastSend_ >= kKeepAliveMs) sendAck(now);
}

}  // namespace tdos
