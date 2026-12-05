#include "se.h"

#include <windows.h>
#include <mmsystem.h>

#include <utility>
#include <vector>

#include "core/sound.h"

namespace tdos {
namespace win {

namespace {

constexpr int kVoiceCount = 4;  // 同時に鳴らせる数
constexpr int kSampleRate = 44100;  // 素材の周波数とチャンネル数（そのまま再生する）
constexpr int kChannels = 2;
constexpr size_t kWavHeaderBytes = 44;  // makeWavBytes のヘッダー。その後ろが 16bit のデータ
constexpr int kMinGap = 3;  // 同じ音は、この呼び出し回数（≒ tick 数）より短い間隔では重ねない

// 1 枠 = 再生装置 1 つ。bytes は鳴り終えるまで（解放するまで）書き換えない。
struct Voice {
    HWAVEOUT device = nullptr;
    WAVEHDR header = {};
    std::vector<unsigned char> bytes;
    bool prepared = false;
    int priority = 0;
    unsigned long order = 0;
};

Voice g_voices[kVoiceCount];
Voice g_beam;  // レーザーの繰り返し専用
int g_beamVolume = 0;
SoundTune g_beamTune;

bool sameTune(const SoundTune& a, const SoundTune& b) {
    return a.pitch == b.pitch && a.length == b.length && a.volume == b.volume;
}
int g_callCount = 0;
int g_lastPlayed[5] = {-1000, -1000, -1000, -1000, -1000};  // SoundId ごと
unsigned long g_order = 0;

// 鳴っていれば止めて、データを手放せる状態にする。
void release(Voice& v) {
    if (!v.prepared) return;
    waveOutReset(v.device);
    waveOutUnprepareHeader(v.device, &v.header, sizeof(v.header));
    v.prepared = false;
}

bool start(Voice& v, std::vector<unsigned char> bytes, bool loop = false) {
    release(v);
    if (!v.device) {
        WAVEFORMATEX format = {};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = kChannels;
        format.nSamplesPerSec = kSampleRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2 * kChannels;
        format.nAvgBytesPerSec = kSampleRate * 2 * kChannels;
        if (waveOutOpen(&v.device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            v.device = nullptr;
            return false;
        }
    }
    v.bytes = std::move(bytes);
    if (v.bytes.size() <= kWavHeaderBytes) return false;
    v.header = {};
    v.header.lpData = reinterpret_cast<LPSTR>(v.bytes.data() + kWavHeaderBytes);
    v.header.dwBufferLength = static_cast<DWORD>(v.bytes.size() - kWavHeaderBytes);
    if (waveOutPrepareHeader(v.device, &v.header, sizeof(v.header)) != MMSYSERR_NOERROR) return false;
    v.prepared = true;
    if (loop) {
        v.header.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP;
        v.header.dwLoops = 100000;  // 実質、止めるまで
    }
    return waveOutWrite(v.device, &v.header, sizeof(v.header)) == MMSYSERR_NOERROR;
}

}  // namespace

namespace {
// exe に埋め込んだ素材（app.rc の 101〜103）を、初めて使うときに読み込む。命中は撃破と同じ素材。
const WavData& sampleOf(SoundId id) {
    static WavData samples[3];  // ミサイル・レーザー・撃破
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        for (int i = 0; i < 3; ++i) {
            HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(101 + i), RT_RCDATA);
            HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
            const unsigned char* p = data ? static_cast<const unsigned char*>(LockResource(data)) : nullptr;
            if (p) samples[i] = decodeSample(std::vector<unsigned char>(p, p + SizeofResource(nullptr, res)));
        }
    }
    return samples[id == SoundId::MissileFired ? 0 : id == SoundId::CannonFired ? 1 : 2];
}

std::vector<unsigned char> wavFor(SoundId id, int volumePercent, const SoundTune& tune) {
    const WavData w = shapeSample(sampleOf(id), tune);
    return makeWavBytes(w.samples, w.sampleRate, volumePercent, w.channels);
}

// 空いている枠（なければ優先度の低い音の枠）で 1 回鳴らす。
bool playOnce(SoundId id, int volumePercent, const SoundTune& tune) {
    std::vector<VoiceState> states;
    for (const Voice& v : g_voices)
        states.push_back({v.prepared && !(v.header.dwFlags & WHDR_DONE), v.priority, v.order});
    const int index = chooseVoice(states, soundPriority(id));
    if (index < 0) return false;
    Voice& v = g_voices[index];
    if (!start(v, wavFor(id, volumePercent, tune))) return false;
    v.priority = soundPriority(id);
    v.order = ++g_order;
    return true;
}
}  // namespace

void previewSound(SoundId id, int volumePercent, const SoundTune& tune) { playOnce(id, volumePercent, tune); }

void playBattleSounds(const std::vector<BattleEvent>& events, int volumePercent, const SoundTune (&tunes)[kSoundKinds]) {
    ++g_callCount;
    if (events.empty() || volumePercent <= 0) return;
    SoundId best = SoundId::None;
    for (const BattleEvent& e : events) {
        SoundId s = soundForEvent(e);
        if (s != SoundId::CannonFired && soundPriority(s) > soundPriority(best)) best = s;
    }
    if (best == SoundId::None) return;  // 音のない出来事だけの tick（レーザーは setBeamSound が鳴らす）
    int& last = g_lastPlayed[static_cast<int>(best)];
    if (g_callCount - last < kMinGap) return;

    if (playOnce(best, volumePercent, tunes[static_cast<int>(best) - 1])) last = g_callCount;
}

void setBeamSound(bool on, int volumePercent, const SoundTune& tune) {
    if (!on || volumePercent <= 0) {
        release(g_beam);
        return;
    }
    if (g_beam.prepared && g_beamVolume == volumePercent && sameTune(g_beamTune, tune)) return;  // 鳴っている
    g_beamVolume = volumePercent;
    g_beamTune = tune;
    start(g_beam, wavFor(SoundId::CannonFired, volumePercent, tune), true);
}

namespace {
void close(Voice& v) {
    release(v);
    if (v.device) waveOutClose(v.device);
    v.device = nullptr;
}
}  // namespace

void stopSe() {
    for (Voice& v : g_voices) close(v);
    close(g_beam);
}

}  // namespace win
}  // namespace tdos
