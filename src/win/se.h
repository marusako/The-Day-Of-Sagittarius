#pragma once
#include <vector>

#include "core/sim.h"

namespace tdos {
namespace win {

// events のうち最も優先度の高い音を 1 つ、鳴っている音に重ねて鳴らす（volumePercent が 0 以下・events が空なら何もしない）。
void playBattleSounds(const std::vector<BattleEvent>& events, int volumePercent);
void stopSe();

}  // namespace win
}  // namespace tdos
