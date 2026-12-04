#pragma once

// COMMAND の見出し帯のドット絵（ユーザーのデザイン）。1 文字が 1 ドット。
// R = 赤、D = 斜め線の暗い赤、. = 帯の背景色。
namespace headerart {

constexpr int kWidth = 36;
constexpr int kHeight = 18;
constexpr int kStretchColumn = 30;  // 帯が kWidth より長いときに繰り返す列
constexpr int kRightEdge = 2;       // 右端に固定する列の数

constexpr const char* kRows[kHeight] = {
    "RRRRRRRRRRRRRRRRRR........DDRRRRRRRR",
    "RRRRRRRRRRRRRRRRR........DDRRRRRRRRR",
    "RRRRRRRRRRRRRRRR........DD........RR",
    "RRRRRRRRRRRRRRR........DD.........RR",
    "RR.RRRRRRRRRRR........DD..........RR",
    "RR.RRRRRRRRRR........DD...........RR",
    "RR.RRRRRRRRR........DD............RR",
    "RR.RRRRRRRR........DD.............RR",
    "RR.RRRRRRR........DD..............RR",
    "RR.RRRRRRRR......DD...............RR",
    "RR.RRRRR.RRR....DD................RR",
    "RR.RRRR...RR...DD.................RR",
    "RR.RRR........DD..................RR",
    "RR.RR........DD...................RR",
    "RR..........DD....................RR",
    "RR.........DD.....................RR",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR",
};

}  // namespace headerart
