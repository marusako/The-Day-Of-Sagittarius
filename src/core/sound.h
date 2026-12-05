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
// 音 1 種類の調整値（波の言葉でそろえる）。初期値はどれも「何もしない」。
struct SoundTune {
    int wavelength = 100;  // 波長（50〜200%。延ばすと低く、長くなる）
    int volume = 100;      // 振幅（0〜200%）
    int start = 0;         // 再生する範囲の始まり（元の素材の 0〜99%）
    int end = 100;         // 再生する範囲の終わり（1〜100%。始まりより後）
    int lowCut = 0;        // この高さより低い成分を削る（0〜2000Hz。0 はなし）
    int highCut = 20000;   // この高さより高い成分を削る（200〜20000Hz。20000 はなし）
    int wobbleRate = 0;    // 振幅の揺れの速さ（1 秒あたり 0〜30 回）
    int wobbleDepth = 0;   // 振幅の揺れの深さ（0〜100%）
};
bool operator==(const SoundTune& a, const SoundTune& b);
SoundTune clampSoundTune(const SoundTune& t);
SoundTune defaultSoundTune(SoundId s);
// 素材（assets/se/*.bin）は、そのままでは再生できないように固定の値と XOR してある。もう一度かけると元に戻る。
std::vector<unsigned char> unscrambleAudio(const std::vector<unsigned char>& bytes);
// 隠した素材を波形にする（元の素材のまま。周波数とチャンネル数も変えない）。読めなければ空。
WavData decodeSample(const std::vector<unsigned char>& hidden);
// 素材を調整値で作り直す。
WavData shapeSample(const WavData& source, const SoundTune& tune);  // 初期値なら元のまま
// 波形グラフの横 1 列分の最小と最大。
struct WavePeak {
    float lo;
    float hi;
};
// totalFrames を columns 列に分けた波形（全チャンネルをまとめる）。データの先は無音。
std::vector<WavePeak> waveformPeaks(const WavData& w, int columns, size_t totalFrames);
// 16bit PCM の WAV（44 バイトのヘッダー＋データ）。samples はチャンネル順に交互。volumePercent は 0..100 に丸める。
std::vector<unsigned char> makeWavBytes(const std::vector<float>& samples, int sampleRate, int volumePercent, int channels = 1);

}  // namespace tdos
