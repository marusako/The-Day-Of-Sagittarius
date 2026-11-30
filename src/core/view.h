#pragma once
#include <string>

#include "core/sim.h"

namespace tdos {

struct Camera {
    Vec2 center;
    double zoom;
    int viewW;
    int viewH;
};

Vec2 worldToScreen(const Camera& cam, Vec2 w);
Vec2 screenToWorld(const Camera& cam, Vec2 s);
// center をマップ内（0..kMapWidth, 0..kMapHeight）にクランプして設定する。
void centerCamera(Camera& cam, Vec2 target);
// 画面上で (dx, dy) ピクセル分ずらす。結果はマップ内にクランプ。
void panCamera(Camera& cam, double dxPixels, double dyPixels);

// team の生きている艦隊のうち screenPos に最も近く radiusPx 以内のものの id。なければ -1。
int pickFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0);

// pickFleet と同じだが (team, player) の艦隊だけが対象。
int pickPlayerFleet(const Battle& b, int team, int player, const Camera& cam, Vec2 screenPos,
                    double radiusPx = 16.0);

// マップ全体を (0..mmW, 0..mmH) に線形対応させる。上が y=0。
Vec2 worldToMinimap(Vec2 w, int mmW, int mmH);
// 範囲外の入力はミニマップ内にクランプする。
Vec2 minimapToWorld(Vec2 m, int mmW, int mmH);

bool orderTorpid(Battle& b, int fleetId);
int nextFleetId(const Battle& b, int team, int currentId);
// nextFleetId と同じだが (team, player) の生きている艦隊だけを巡回する。いなければ -1。
int nextPlayerFleetId(const Battle& b, int team, int player, int currentId);

// 長門モードの一括命令。戻り値は成功した艦隊の数。
int orderAllDestination(Battle& b, int team, int player, Vec2 dest);
int orderAllSpeed(Battle& b, int team, int player, int level);
int orderAllTorpid(Battle& b, int team, int player);

// 画面の向き（上は y が負、左は x が負）。同じ軸の逆向きが同時なら 0、斜めは長さ 1。
Vec2 panDirection(bool up, bool down, bool left, bool right);
// 主艦隊（旗艦）と分艦隊の操作対象を切り替えた後の艦隊 id。
int toggleMainSquadron(const Battle& b, int team, int player, int currentId, int lastSquadronId);
// 旗艦が生きていればカメラをその位置へ。
void followFlagship(Camera& cam, const Battle& b, int team, int player);
// splitSquadron が成功する条件なら空文字、失敗するなら理由（日本語）。
std::string splitFailureReason(const Battle& b, int fleetId, int shipsEach, int count);

// 4:3 の表示領域（クライアント座標）。
struct Viewport {
    int x;
    int y;
    int w;
    int h;
};

// クライアント領域に収まる最大の 4:3 を中央に置く。W/H が 0 以下なら全 0。
Viewport fitViewport(int clientW, int clientH);
int heightFor43(int w);
int widthFor43(int h);
// x <= px < x+w かつ y <= py < y+h。w か h が 0 なら false。
bool viewportContains(const Viewport& v, double px, double py);
Vec2 clientToViewport(const Viewport& v, double px, double py);

// 文字列はすべて UTF-8。
std::string elapsedText(int seconds);
std::string fleetName(const Fleet& f);
std::string statusLine(const Fleet& f);
std::string conditionRow(const Fleet& f);

}  // namespace tdos
