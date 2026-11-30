#pragma once

namespace tdos {
namespace win {

// exe のフォルダの bgm.wav をループ再生する（別スレッド）。ファイルが無い・読めない・再生できないときは何もしない。
// 既に再生中なら何もしない。percent は 0..100。
void startBgm(int percent);
void stopBgm();
void setBgmVolume(int percent);  // 0..100。次のバッファから反映

}  // namespace win
}  // namespace tdos
