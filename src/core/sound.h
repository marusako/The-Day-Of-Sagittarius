#pragma once
#include <vector>

#include "core/sim.h"
#include "core/wav.h"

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
// 隠した素材を波形にする（元の素材のまま。周波数とチャンネル数も変えない）。読めなければ空。
WavData decodeSample(const std::vector<unsigned char>& hidden);
// 素材を調整値で作り直す。
WavData shapeSample(const WavData& source, const SoundTune& tune);  // どれも 100% なら元のまま
// 16bit PCM の WAV（44 バイトのヘッダー＋データ）。samples はチャンネル順に交互。volumePercent は 0..100 に丸める。
std::vector<unsigned char> makeWavBytes(const std::vector<float>& samples, int sampleRate, int volumePercent, int channels = 1);

}  // namespace tdos
