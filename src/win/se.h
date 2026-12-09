#pragma once
#include <vector>

#include "core/sim.h"
#include "core/sound.h"

namespace tdos {
namespace win {

// events のうち最も優先度の高い音を 1 つ、鳴っている音に重ねて鳴らす（events が空なら何もしない）。
// volumes は種類ごとの大きさ（0〜100。順はミサイル・レーザー・分隊撃破・艦隊撃破）。0 の種類は鳴らさず、その種類を除いて優先度を選ぶ。
// tunes は音の案と調整値（順は volumes と同じ）。
void playBattleSounds(const std::vector<BattleEvent>& events, const int (&volumes)[kSoundKinds], const SoundTune (&tunes)[kSoundKinds]);
// レーザーの音を、on の間だけ繰り返す（毎 tick 呼ぶ）。
void setBeamSound(bool on, int volumePercent, const SoundTune& tune);
// 試聴: 1 回だけ鳴らす。
// 調整前の音（開発画面の波形グラフ用）。
const WavData& soundSample(SoundId id);
void previewSound(SoundId id, int volumePercent, const SoundTune& tune);
void stopSe();

}  // namespace win
}  // namespace tdos
