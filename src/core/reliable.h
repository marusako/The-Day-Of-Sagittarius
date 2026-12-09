#pragma once
// 段階 146: 信頼できる UDP の層。DatagramLink（UDP 1 通ずつ）の上に、順序つき・再送つきのメッセージ通信（ReliableChannel）を作る。
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <random>
#include <vector>

#include "core/lockstep.h"
#include "core/netproto.h"  // kMaxFrameBytes（メッセージの大きさの上限）

namespace tdos {

constexpr size_t kMaxDatagramBytes = 1200;  // UDP 1 通の最大（ヘッダ込み）

// 順序・到達の保証がない、1 通ずつの通り道。
class DatagramLink {
public:
    virtual ~DatagramLink() = default;
    virtual void sendDatagram(const std::vector<unsigned char>& d) = 0;  // 1200 バイトを超えるものは捨てる
    virtual bool recvDatagram(std::vector<unsigned char>& d) = 0;        // 届いていれば 1 通取り出して true
};

struct LossyOptions {
    double loss = 0, duplicate = 0;  // 0〜1 の確率
    int minDelayMs = 0, maxDelayMs = 0;
    unsigned seed = 1;
};

// テスト用: 互いにつながった 2 つの DatagramLink。落とす・重複させる・遅らせる（結果として順序が入れ替わる）。
class LossyDatagramLink {
public:
    explicit LossyDatagramLink(LossyOptions o);
    LossyDatagramLink(const LossyDatagramLink&) = delete;
    LossyDatagramLink& operator=(const LossyDatagramLink&) = delete;
    DatagramLink& a() { return a_; }
    DatagramLink& b() { return b_; }
    void advance(unsigned long long nowMs);

private:
    struct Side : DatagramLink {
        LossyDatagramLink* owner = nullptr;
        Side* peer = nullptr;
        std::deque<std::vector<unsigned char>> inbox;
        void sendDatagram(const std::vector<unsigned char>& d) override;
        bool recvDatagram(std::vector<unsigned char>& d) override;
    };
    struct Pending {
        unsigned long long at;
        unsigned long long order;
        Side* to;
        std::vector<unsigned char> data;
    };
    void enqueue(Side* to, const std::vector<unsigned char>& d);

    LossyOptions opt_;
    std::mt19937 rng_;
    unsigned long long now_ = 0, counter_ = 0;
    std::vector<Pending> pending_;
    Side a_, b_;
};

// 順序つき・再送つき・メッセージ単位の通信。
class ReliableChannel : public Transport {
public:
    explicit ReliableChannel(DatagramLink& link) : link_(link) {}
    void send(const std::vector<unsigned char>& message) override;  // kMaxFrameBytes を超えるものは無視。送信は次の update で行う
    bool receive(std::vector<unsigned char>& message) override;
    void update(unsigned long long nowMs);
    bool alive() const { return !dead_; }

private:
    struct Out {
        std::vector<unsigned char> data;  // 送るデータグラム（ヘッダ込み）
        bool sent = false;
        unsigned long long sentAt = 0;
        unsigned long long rto = 100;
    };
    struct In {
        bool last;
        std::vector<unsigned char> payload;
    };
    void handle(const std::vector<unsigned char>& d, unsigned long long now);
    void sendAck(unsigned long long now);
    void transmit(const std::vector<unsigned char>& d, unsigned long long now);

    DatagramLink& link_;
    bool started_ = false, dead_ = false;
    unsigned long long lastRecv_ = 0, lastSend_ = 0;
    uint32_t nextSeq_ = 0;
    std::map<uint32_t, Out> out_;      // 未確認の断片
    uint32_t expected_ = 0;            // 次に受け取るべき断片の番号
    std::map<uint32_t, In> in_;        // 先に届いた断片
    std::vector<unsigned char> cur_;   // 組み立て中のメッセージ
    std::deque<std::vector<unsigned char>> inbox_;
    bool needAck_ = false;
};

}  // namespace tdos
