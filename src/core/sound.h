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
constexpr int kSoundKinds = 4;     // ミサイル・レーザー・命中・撃破（SoundId の 1〜4 の順）
constexpr int kSoundVariants = 3;  // 音ごとのベースの案の数
// 音 1 種類の調整値。variant はベースの案、ほかは百分率（100 が案のまま）。
struct SoundTune {
    int variant = 0;
    int pitch = 100;   // 高さ（50〜200）
    int length = 100;  // 長さ（50〜200）
    int noise = 100;   // 雑音の量（0〜200）
    int rate = 100;    // 刻みの速さ（50〜200）
    int volume = 100;  // 音量（0〜200）
};
SoundTune clampSoundTune(const SoundTune& t);
// 案の日本語名（UTF-8）。範囲外は空。
const char* soundVariantName(SoundId s, int variant);
// モノラルの合成音（-1..1）。レーザー（CannonFired）は当たっている間に繰り返す音（継ぎ目は無音）。None と sampleRate <= 0 は空。
std::vector<float> synthesizeSound(SoundId s, int sampleRate, const SoundTune& tune = SoundTune{});
// 16bit PCM モノラルの WAV（44 バイトのヘッダー＋データ）。volumePercent は 0..100 に丸める。
std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent);

}  // namespace tdos
