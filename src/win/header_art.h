#pragma once

// COMMAND の見出し帯のドット絵（ユーザーのデザイン、96×24）。1 文字が 1 ドットで、等倍で描く。
// R = 赤、D = 文字欄の縁の暗い赤、. = 帯の背景色。
namespace headerart {

constexpr int kWidth = 96;
constexpr int kHeight = 24;           // layout.h の kHeaderHeight と同じ
constexpr int kStretchColumn = 60;    // 帯が kWidth より長いときに繰り返す列
constexpr int kRightEdge = 4;         // 文字の右に空ける幅（右の縁）

constexpr const char* kRows[kHeight] = {
    "RRR.RRRRRRRRRRRRRRRRRRRRRRRR..........RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRR..........RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR",
    "RRRRRRRRRRRRRRRRRRRRRRRRRR..........RRRDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDRRR",
    "RRRRRRRRRRRRRRRRRRRRRRRRR..........RRRD......................................................DRR",
    "RRR.RRRRRRRRRRRRRRRRRRRR..........RRRD.......................................................DRR",
    "RRR.RRRRRRRRRRRRRRRRRRR..........RRRD........................................................DRR",
    "RRR.RRRRRRRRRRRRRRRRRR..........RRRD.........................................................DRR",
    "RRR.RRRRRRRRRRRRRRRRR..........RRRD..........................................................DRR",
    "RRR.RRRRRRRRRRRRRRRR..........RRRD...........................................................DRR",
    "RRR.RRRRRRRRRRRRRRR..........RRRD............................................................DRR",
    "RRR.RRRRRRRRRRRRRR..........RRRD.............................................................DRR",
    "RRR.RRRRRRRRRRRRR..........RRRD..............................................................DRR",
    "RRR.RRRRRRRRRRRRRRR.......RRRD...............................................................DRR",
    "RRR.RRRRRRRRRRRRRRRRR....RRRD................................................................DRR",
    "RRR.RRRRRRRRRR..RRRRR...RRRD.................................................................DRR",
    "RRR.RRRRRRRRR.....RR...RRRD..................................................................DRR",
    "RRR.RRRRRRRR..........RRRD...................................................................DRR",
    "RRR.RRRRRRR..........RRRD....................................................................DRR",
    "RRR.RRRRRR..........RRRD.....................................................................DRR",
    "RRR................RRRD......................................................................DRR",
    "RRR...............RRRD.......................................................................DRR",
    "RRRRRRRRRRRRRRRRRRRRRRDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDRRR",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR",
};

}  // namespace headerart
