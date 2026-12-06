#pragma once
#include <vector>

#include "core/sim.h"
#include "core/sound.h"

namespace tdos {
namespace win {

// events のうち最も優先度の高い音を 1 つ、鳴っている音に重ねて鳴らす（volumePercent が 0 以下・events が空なら何もしない）。
// tunes は音の案と調整値（順はTORPID・レーザー・命中・撃破）。
void playBattleSounds(const std::vector<BattleEvent>& events, int volumePercent, const SoundTune (&tunes)[kSoundKinds]);
// レーザーの音を、on の間だけ繰り返す（毎 tick 呼ぶ）。
void setBeamSound(bool on, int volumePercent, const SoundTune& tune);
// 試聴: 1 回だけ鳴らす。
// 調整前の音（開発画面の波形グラフ用）。
const WavData& soundSample(SoundId id);
void previewSound(SoundId id, int volumePercent, const SoundTune& tune);
void stopSe();

}  // namespace win
}  // namespace tdos
