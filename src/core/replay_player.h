#pragma once
// 段階 155: リプレイの再生の core。記録から対戦をもう一度動かす。
#include <memory>
#include <set>
#include <string>

#include "core/ai.h"
#include "core/replay.h"
#include "core/sim.h"

namespace tdos {

class ReplayPlayer {
public:
    // data と target は、再生が終わるまで生きていること。target は reset のたびに Battle(data.config) へ作り直す。
    ReplayPlayer(const ReplayData& data, Battle& target);
    // simVersion が kSimVersion と同じなら true。違えば false と理由（日本語）を why に入れる（why は null 可）。
    bool canPlay(std::string* why) const;
    void reset();
    // 1 tick 進める。進めたら true。終わり（atEnd）か再生できないときは何もせず false。step は takeEvents を呼ばない。
    bool step();
    // tick へ進める。今より前なら reset してから進める。負は 0、totalTicks() を超える値は totalTicks()（決着が先ならそこ）。
    void seekTo(int tick);
    int tick() const { return target_.tickCount(); }
    int totalTicks() const { return data_.ticks; }
    bool atEnd() const { return target_.winner() != -1 || tick() >= totalTicks(); }
    int mismatchTick() const { return mismatch_; }

private:
    const ReplayData& data_;
    Battle& target_;
    std::unique_ptr<AiRunner> ai_;
    std::set<int> controlled_;
    size_t nextOp_ = 0;
    size_t nextControl_ = 0;
    size_t nextCheck_ = 0;
    int mismatch_ = -1;
};

}  // namespace tdos
