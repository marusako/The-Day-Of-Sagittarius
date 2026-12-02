#pragma once
#include "app.h"

namespace tdos {
namespace win {

// 2 つの FilterSet が同じ値か（キャッシュの作り直し判定用）。
inline bool filterEqual(const FilterSet& a, const FilterSet& b) {
    return a.enabled == b.enabled && a.master == b.master && a.blur == b.blur && a.shift == b.shift &&
           a.block == b.block && a.grain == b.grain && a.dirt == b.dirt && a.scan == b.scan &&
           a.vignette == b.vignette && a.highlight == b.highlight;
}

// 上から下へ並んだ 32 ビット（0x00RRGGBB）の DIB セクションを作る。bits に画素の先頭が入る。
HBITMAP createDibSection32(HDC ref, int w, int h, void** bits);

// タイトル用: 平成初期のディスプレイをカメラで撮ったような質感を、1 回だけ丁寧にかける。
// px は 0x00RRGGBB の W×H。強さは f の各項目に全体（master）を掛けた実効値。f.enabled が false なら何もしない。強さ 0 の項目は何もしない。ハイライトは使わない。
void applyTitleFilter(unsigned int* px, int W, int H, const FilterSet& f);

// 戦闘画面用: 毎フレーム呼ぶ軽い版。画素ごとに決まる層（ざらつき・汚れ・走査線・四隅の暗がり）は、
// 画面の大きさか f の該当項目が変わったときだけ作り直して使い回す。
void applyBattleFilter(unsigned int* px, int W, int H, const FilterSet& f);

}  // namespace win
}  // namespace tdos
