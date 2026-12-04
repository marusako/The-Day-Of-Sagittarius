#include "se.h"

#include <windows.h>
#include <mmsystem.h>

#include <vector>

#include "core/sound.h"

namespace tdos {
namespace win {

namespace {
std::vector<unsigned char> g_bytes;  // SND_ASYNC のため、鳴らし終えるまで保持する
int g_callCount = 0;                 // playBattleSounds の呼び出し回数（≒ tick 数）
int g_lastPlayed = -1000;
int g_lastPriority = 0;
const int kMinGap = 3;  // この呼び出し回数より短い間隔では、より優先度が高いときだけ鳴らす
}  // namespace

void playBattleSounds(const std::vector<BattleEvent>& events, int volumePercent) {
    ++g_callCount;
    if (events.empty() || volumePercent <= 0) return;
    SoundId best = soundForEvent(events[0]);
    for (const BattleEvent& e : events) {
        SoundId s = soundForEvent(e);
        if (soundPriority(s) > soundPriority(best)) best = s;
    }
    if (best == SoundId::None) return;  // 音のない出来事だけの tick
    const int pri = soundPriority(best);
    if (g_callCount - g_lastPlayed < kMinGap && pri <= g_lastPriority) return;
    g_bytes = makeWavBytes(synthesizeSound(best, 22050), 22050, volumePercent);
    if (PlaySoundW(reinterpret_cast<LPCWSTR>(g_bytes.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) {
        g_lastPlayed = g_callCount;
        g_lastPriority = pri;
    }
}

void stopSe() { PlaySoundW(nullptr, nullptr, 0); }

}  // namespace win
}  // namespace tdos
