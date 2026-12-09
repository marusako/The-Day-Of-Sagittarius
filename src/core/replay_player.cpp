#include "core/replay_player.h"

#include <algorithm>

#include "core/command.h"
#include "core/lockstep.h"

namespace tdos {

ReplayPlayer::ReplayPlayer(const ReplayData& data, Battle& target) : data_(data), target_(target) {
    if (canPlay(nullptr)) reset();
}

bool ReplayPlayer::canPlay(std::string* why) const {
    if (data_.simVersion == kSimVersion) return true;
    if (why) *why = "ルールの版が違うため、再生できません（記録 " + std::to_string(data_.simVersion) + "、この版 " + std::to_string(kSimVersion) + "）";
    return false;
}

void ReplayPlayer::reset() {
    if (!canPlay(nullptr)) return;
    target_ = Battle(data_.config);
    ai_.reset();
    if (!data_.online) ai_ = std::make_unique<AiRunner>(data_.setup);
    controlled_.clear();
    nextOp_ = nextControl_ = nextCheck_ = 0;
    mismatch_ = -1;
}

bool ReplayPlayer::step() {
    if (!canPlay(nullptr) || atEnd()) return false;
    const int t = target_.tickCount();
    while (nextControl_ < data_.control.size() && data_.control[nextControl_].tick <= t) {
        if (data_.control[nextControl_].tick == t)
            controlled_ = std::set<int>(data_.control[nextControl_].players.begin(), data_.control[nextControl_].players.end());
        ++nextControl_;
    }
    while (nextOp_ < data_.ops.size() && data_.ops[nextOp_].tick <= t) {
        if (data_.ops[nextOp_].tick == t) applyCommand(target_, data_.ops[nextOp_].team, data_.ops[nextOp_].cmd);
        ++nextOp_;
    }
    if (ai_) ai_->update(target_, controlled_);
    target_.tick();
    const int now = target_.tickCount();
    while (nextCheck_ < data_.checks.size() && data_.checks[nextCheck_].tick <= now) {
        if (data_.checks[nextCheck_].tick == now && mismatch_ < 0 && data_.checks[nextCheck_].sum != battleChecksum(target_)) mismatch_ = now;
        ++nextCheck_;
    }
    return true;
}

void ReplayPlayer::seekTo(int tick) {
    if (!canPlay(nullptr)) return;
    tick = std::clamp(tick, 0, totalTicks());
    if (tick < this->tick()) reset();
    while (this->tick() < tick && step()) {
    }
}

}  // namespace tdos
