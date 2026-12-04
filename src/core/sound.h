#pragma once
#include <vector>

#include "core/sim.h"

namespace tdos {

enum class SoundId { None, MissileFired, CannonFired, Hit, Destroyed };  // None は無音

SoundId soundForEvent(const BattleEvent& e);
// 大きいほど優先（Destroyed > Hit > CannonFired > MissileFired）。
int soundPriority(SoundId s);
// モノラルの短い合成音（-1..1）。長さは秒数で決まり、sampleRate <= 0 なら空。
std::vector<float> synthesizeSound(SoundId s, int sampleRate);
// 16bit PCM モノラルの WAV（44 バイトのヘッダー＋データ）。volumePercent は 0..100 に丸める。
std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent);

}  // namespace tdos
