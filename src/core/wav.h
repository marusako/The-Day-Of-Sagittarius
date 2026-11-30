#pragma once

#include <string>
#include <vector>

namespace tdos {

// 読み込んだ WAV。samples はインターリーブ済みで -1..1。
struct WavData {
    int sampleRate = 0;
    int channels = 0;
    std::vector<float> samples;
};

// RIFF/WAVE を解析する。対応は PCM 16/24/32bit・float 32bit（EXTENSIBLE 可）、1〜2 チャンネル。
// 失敗時は false を返し、out は変えず、error（nullptr 可）に理由を入れる。
bool parseWav(const std::vector<unsigned char>& bytes, WavData& out, std::string* error);

// 先頭・末尾の無音フレーム（全チャンネルの絶対値が 全体ピーク × thresholdRelPeak 未満）を切る。すべて無音なら何もしない。
void trimSilence(WavData& w, double thresholdRelPeak);

// targetPeak / ピーク。ピークが 0（無音・空）なら 1.0。
double peakGain(const WavData& w, double targetPeak);

// 末尾 crossfadeSeconds 分を先頭へ等パワーで重ねて取り除き、ループの継ぎ目をなめらかにする。
// 長さが crossfade 区間の 2 倍未満、または区間が 0 フレームなら何もしない。
void makeLoopable(WavData& w, double crossfadeSeconds);

}  // namespace tdos
