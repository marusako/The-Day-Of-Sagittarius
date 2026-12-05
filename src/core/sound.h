#pragma once
#include <vector>

#include "core/sim.h"

namespace tdos {

enum class SoundId { None, MissileFired, CannonFired, Hit, Destroyed };  // None は無音

SoundId soundForEvent(const BattleEvent& e);
// 大きいほど優先（Destroyed > Hit > CannonFired > MissileFired）。
int soundPriority(SoundId s);
// 効果音を重ねて鳴らすための枠 1 つの状態。order は鳴らし始めた順（小さいほど古い）。
struct VoiceState {
    bool busy;
    int priority;
    unsigned long order;
};
// 次の音に使う枠。空きがあればそれ、無ければ優先度が priority 以下のうち、いちばん低くて古いもの。無ければ -1。
int chooseVoice(const std::vector<VoiceState>& voices, int priority);
// モノラルの短い合成音（-1..1）。長さは秒数で決まり、sampleRate <= 0 なら空。
std::vector<float> synthesizeSound(SoundId s, int sampleRate);
// レーザーが当たっている間に繰り返す「ジジジッ」という焼ける音（0.5 秒。継ぎ目は無音）。sampleRate <= 0 なら空。
std::vector<float> synthesizeBeamLoop(int sampleRate);
// 16bit PCM モノラルの WAV（44 バイトのヘッダー＋データ）。volumePercent は 0..100 に丸める。
std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent);

}  // namespace tdos
