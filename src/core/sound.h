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
constexpr int kSoundKinds = 4;          // ミサイル・レーザー・命中・撃破（SoundId の 1〜4 の順）
constexpr int kSampleSoundRate = 22050;  // 素材のサンプリング周波数（モノラル）
// 音 1 種類の調整値（百分率）。
struct SoundTune {
    int pitch = 100;   // 高さ（50〜200。下げると長くもなる）
    int length = 100;  // 長さ（10〜100。残す割合）
    int volume = 100;  // 音量（0〜200）
};
SoundTune clampSoundTune(const SoundTune& t);
SoundTune defaultSoundTune(SoundId s);
// 素材（assets/se/*.bin）は、そのままでは再生できないように固定の値と XOR してある。もう一度かけると元に戻る。
std::vector<unsigned char> unscrambleAudio(const std::vector<unsigned char>& bytes);
// 隠した素材をモノラルの波形にする（前後の無音を除き、loop なら繰り返しの継ぎ目をなめらかにする）。読めなければ空。
std::vector<float> decodeSample(const std::vector<unsigned char>& hidden, bool loop);
// 素材を調整値で作り直す。
std::vector<float> shapeSample(const std::vector<float>& source, const SoundTune& tune);
// 16bit PCM モノラルの WAV（44 バイトのヘッダー＋データ）。volumePercent は 0..100 に丸める。
std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent);

}  // namespace tdos
