#include "bgm.h"

#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "core/wav.h"

namespace tdos {
namespace win {

namespace {

constexpr int kBufferCount = 4;
constexpr double kBufferSeconds = 0.25;
constexpr DWORD kMaxFileBytes = 256u * 1024u * 1024u;

// 再生スレッド 1 本ぶんの状態。stopBgm は止めるのを待たずに返れるように（読み込み中は止まらない）、スレッドごとに持つ。
struct Job {
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};  // スレッドの処理が終わった（装置も閉じた）
};
std::shared_ptr<Job> g_job;
std::atomic<int> g_volume{100};

std::wstring bgmPath() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return L"bgm.wav";
    std::wstring path(buf, n);
    size_t slash = path.find_last_of(L"\\/");
    path = (slash == std::wstring::npos) ? std::wstring() : path.substr(0, slash + 1);
    return path + L"bgm.wav";
}

bool readFile(const std::wstring& path, std::vector<unsigned char>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart <= kMaxFileBytes;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        size_t done = 0;
        while (ok && done < out.size()) {
            DWORD got = 0;
            DWORD want = static_cast<DWORD>(std::min<size_t>(out.size() - done, 1u << 20));
            ok = ReadFile(h, out.data() + done, want, &got, nullptr) && got > 0;
            done += got;
        }
    }
    CloseHandle(h);
    return ok;
}

struct DoneGuard {
    Job& job;
    ~DoneGuard() { job.done = true; }
};

void playLoop(std::shared_ptr<Job> jobPtr, int initialPercent) {
    Job& job = *jobPtr;
    DoneGuard guard{job};
    // 大きな bgm.wav の読み込み・加工で CPU を使い切って、操作を受け付ける側（メイン）を遅らせないようにする
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    g_volume = initialPercent;
    std::vector<unsigned char> bytes;
    if (!readFile(bgmPath(), bytes) || job.stop) return;
    WavData w;
    if (!parseWav(bytes, w, nullptr)) return;
    bytes = std::vector<unsigned char>();
    trimSilence(w, 0.01);  // -40dB
    double gain = peakGain(w, 0.7);  // 約 -3dB
    for (float& s : w.samples) s = static_cast<float>(s * gain);
    makeLoopable(w, 1.5);
    if (w.samples.empty() || job.stop) return;

    std::vector<int16_t> pcm(w.samples.size());
    for (size_t i = 0; i < pcm.size(); ++i) {
        double v = std::max(-1.0, std::min(1.0, static_cast<double>(w.samples[i])));
        pcm[i] = static_cast<int16_t>(std::lround(v * 32767.0));
    }
    const int ch = w.channels;
    const size_t frameCount = pcm.size() / ch;
    const size_t bufFrames = std::max<size_t>(1, static_cast<size_t>(w.sampleRate * kBufferSeconds));

    WAVEFORMATEX fmt = {};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = static_cast<WORD>(ch);
    fmt.nSamplesPerSec = static_cast<DWORD>(w.sampleRate);
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = static_cast<WORD>(ch * 2);
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;

    HWAVEOUT dev = nullptr;
    if (waveOutOpen(&dev, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return;

    std::vector<int16_t> data[kBufferCount];
    WAVEHDR hdr[kBufferCount] = {};
    bool prepared[kBufferCount] = {};
    size_t pos = 0;  // フレーム位置
    for (int i = 0; i < kBufferCount; ++i) data[i].resize(bufFrames * ch);

    auto fill = [&](int i) {
        const int vol = std::max(0, std::min(100, g_volume.load()));
        for (size_t f = 0; f < bufFrames; ++f) {
            for (int c = 0; c < ch; ++c) data[i][f * ch + c] = static_cast<int16_t>(pcm[pos * ch + c] * vol / 100);
            if (++pos >= frameCount) pos = 0;
        }
        hdr[i].lpData = reinterpret_cast<LPSTR>(data[i].data());
        hdr[i].dwBufferLength = static_cast<DWORD>(data[i].size() * sizeof(int16_t));
        if (!prepared[i]) {
            if (waveOutPrepareHeader(dev, &hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return false;
            prepared[i] = true;
        }
        return waveOutWrite(dev, &hdr[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR;
    };

    bool ok = true;
    for (int i = 0; i < kBufferCount && ok; ++i) ok = fill(i);
    while (ok && !job.stop) {
        for (int i = 0; i < kBufferCount && ok; ++i)
            if (hdr[i].dwFlags & WHDR_DONE) ok = fill(i);
        Sleep(20);
    }

    waveOutReset(dev);
    for (int i = 0; i < kBufferCount; ++i)
        if (prepared[i]) waveOutUnprepareHeader(dev, &hdr[i], sizeof(WAVEHDR));
    waveOutClose(dev);
}

}  // namespace

void startBgm(int percent) {
    if (g_job && !g_job->stop) return;  // 再生中（読み込み中を含む）は何もしない
    g_job = std::make_shared<Job>();
    std::thread(playLoop, g_job, percent).detach();
}

// 止める合図を出して、少しだけ（普通の再生中なら十分な時間）終わるのを待つ。大きなファイルを読み込み中のときは待たずに返る
// （待つと、出撃の直後に操作したとき、読み込みが終わるまで画面が固まる）。スレッドは自分で終わって装置を閉じる。
void stopBgm() {
    if (!g_job) return;
    g_job->stop = true;
    for (int i = 0; i < 40 && !g_job->done; ++i) Sleep(5);
    g_job.reset();
}

void setBgmVolume(int percent) { g_volume = percent; }

}  // namespace win
}  // namespace tdos
