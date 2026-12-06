#pragma once
#include <string>

namespace tdos {

constexpr int kFleetShips = 15000;
constexpr int kSquadronUnit = 500;
constexpr int kMaxFleets = 20;
constexpr int kMinSpeed = 0;
constexpr int kMaxSpeed = 4;  // 旗艦の速度レベルは 0〜4（分隊は通常 5・集合 6 で、旗艦の目盛りの外）
constexpr int kStatusTotal = 100;

struct StatusAllocation {
    int speed;
    int defense;
    int attack;
};

// 3 値とも 0 以上で合計がちょうど kStatusTotal のとき true。
bool isValidAllocation(const StatusAllocation& a);

// side, index は 1 始まり。"1-1" の形式。0 以下は空文字。
std::string fleetLabel(int side, int index);

bool isFlagship(int index);
int clampSpeed(int s);

// 旗艦を除く、分隊に切り出せる最大数。
int maxSquadrons(int totalShips);

}  // namespace tdos
