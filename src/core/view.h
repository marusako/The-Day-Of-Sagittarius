#pragma once
#include <map>
#include <string>
#include <vector>

#include "core/sim.h"

namespace tdos {

struct Camera {
    Vec2 center;
    double zoom;
    int viewW;
    int viewH;
    double mapW = 5000.0;
    double mapH = 10000.0;
};

Vec2 worldToScreen(const Camera& cam, Vec2 w);
// 画面上の線分 1 本。
struct Segment {
    Vec2 a;
    Vec2 b;
};
// ほぼ同じ線の上で重なるレーザーを、gap ずつ横へずらす（1 本目はそのまま、以降は交互に左右へ）。順と本数は変えない。
std::vector<Segment> spreadBeams(const std::vector<Segment>& beams, double gap);
Vec2 screenToWorld(const Camera& cam, Vec2 s);
// center を「画面がマップ内に収まる範囲」にクランプして設定する（収まらない軸はマップ中央）。
void centerCamera(Camera& cam, Vec2 target);
// 画面上で (dx, dy) ピクセル分ずらす。結果は centerCamera と同じ範囲にクランプ。
void panCamera(Camera& cam, double dxPixels, double dyPixels);

// ホイール steps ノッチ分ズームを変える（kZoomStep 刻み、kZoomMin..kZoomMax）。anchorScreen の下のワールド座標が動かないよう center を補正する。
void zoomCamera(Camera& cam, int steps, Vec2 anchorScreen);

// ズームの表示（kDefaultZoom が ×1.0）。UTF-8。
std::string zoomLabel(double zoom);


// team から見える（isVisible）敵艦隊のうち screenPos に最も近く radiusPx 以内のものの id。なければ -1。
int pickEnemyFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0);

// team の生きている艦隊のうち screenPos に最も近く radiusPx 以内のものの id。なければ -1。
int pickFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0);

// pickFleet と同じだが (team, player) の艦隊だけが対象。
int pickPlayerFleet(const Battle& b, int team, int player, const Camera& cam, Vec2 screenPos,
                    double radiusPx = 16.0);

// マップ全体を (0..mmW, 0..mmH) に線形対応させる。上が y=0。
Vec2 worldToMinimap(Vec2 w, int mmW, int mmH, Vec2 mapSize = {5000.0, 10000.0});
// 範囲外の入力はミニマップ内にクランプする。
Vec2 minimapToWorld(Vec2 m, int mmW, int mmH, Vec2 mapSize = {5000.0, 10000.0});

// 撃破エフェクトのコマ。age は撃破からの tick 数。
enum class DestroyPhase { None, Cross, Rays, Dots };
int destroyEffectTicks(bool flagship);  // 表示する tick 数（分隊は短い）
DestroyPhase destroyEffectPhase(int age, bool flagship);
bool orderTorpid(Battle& b, int fleetId);
// ミサイルは分隊だけを撃つ。ロック済み（locked）のうち撃てる分隊の最寄り、無ければ見える敵分隊の最寄り。無ければ撃たず false。
bool orderTorpidAt(Battle& b, int fleetId, const std::vector<int>& locked);
// レーザーは旗艦だけを撃つ。ロック済みのうち射程内の旗艦の最寄り、無ければ射程内の見える敵旗艦の最寄り。無ければ false。
bool orderCannon(Battle& b, int fleetId, const std::vector<int>& locked);
// (team, player) の生きている分艦隊（旗艦以外）のうち id が最大のもの。なければ -1。
int newestSquadronId(const Battle& b, int team, int player);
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
// 生きている fleetId の艦隊がいればカメラをその位置へ。いなければ何もしない。
void followFleet(Camera& cam, const Battle& b, int fleetId);

// 複数の艦隊への一括命令（それぞれ単体版を各艦隊へ適用する）。
void orderMoveFor(Battle& b, const std::vector<int>& fleetIds, Vec2 dest);
void setSpeedFor(Battle& b, const std::vector<int>& fleetIds, int level);
void orderTorpidFor(Battle& b, const std::vector<int>& fleetIds);
// 攻撃 ON の艦隊に撃たせる（毎 tick 呼ぶ）。ロック済みが撃てなければ種類が合う最寄りの見える敵。撃てない艦隊は何もしない。
void autoFireFor(Battle& b, const std::vector<int>& laserFleetIds, const std::vector<int>& missileFleetIds,
                 const std::vector<int>& locked);
void orderCannonFor(Battle& b, const std::vector<int>& fleetIds, const std::vector<int>& locked);
// 主艦隊が含まれていれば同じ team・player の全分隊を、分隊だけならその分隊を集合させる。
void orderGatherFor(Battle& b, const std::vector<int>& fleetIds);
// splitSquadron が成功する条件なら空文字、失敗するなら理由（日本語）。
std::string splitFailureReason(const Battle& b, int fleetId, int count);

// selectedId の team に、操作中の親（同じ player）を除く旗艦があるか（生死は問わない）。selectedId が不正なら false。
bool hasAllyFlagships(const Battle& b, int selectedId);

// CONDITION に並べる id（最大 4）。selectedId の team の、操作中の親を除く旗艦（id 順。轟沈した旗艦も残る）。
// それが無ければ lockIds のうち、生きていて相手の team で視界内のもの（旗艦が先、次に分隊。重複は 1 回）。
// selectedId が不正なら空。
std::vector<int> conditionIds(const Battle& b, int selectedId, const std::vector<int>& lockIds);

// 1v1 の CONDITION に出す敵の情報。
struct EnemyIntel {
    int visibleSquads = 0;  // team から見えている、生きている敵分隊の数
    enum class Flagship { Unknown, Visible, Lost, Destroyed } flagship = Flagship::Unknown;
    int secondsSinceSeen = 0;  // Lost のとき
    std::string direction;     // 自分の旗艦から見た敵旗艦の 8 方位（UTF-8）。分からなければ空
};

// 敵旗艦を最後に見た位置と tick を覚える（セーブはしない）。
class EnemyIntelTracker {
public:
    void update(const Battle& b, int team);  // 毎 tick 呼ぶ。見えている敵旗艦を覚える
    void reset();                            // 新しい対戦・ロードのとき
    // 敵旗艦が複数なら、見えているもの（(team, player) の旗艦に近い順）、無ければ最後に見たのが新しいものを対象にする。
    EnemyIntel intel(const Battle& b, int team, int player) const;

private:
    struct Sighting {
        Vec2 pos;
        int tick;
    };
    std::map<int, Sighting> seen_;  // キーは敵旗艦の id
};

// from から to への 8 方位（UTF-8。上 = -y が北）。同じ点なら空。
std::string compassDirection(Vec2 from, Vec2 to);
// 「12 秒前」「2 分前」（60 秒以上は分、切り捨て）。
std::string enemyIntelAgoText(int seconds);

// 艦隊用の命令の向かう先。id が index 1 ならそのまま、分隊なら同じ team・player の生きている index 1 の id。無効・親が死亡なら -1。
int parentFleetId(const Battle& b, int id);

// ゲーム画面の大きさ（4:3 固定）。標準ウィンドウのクライアント領域・フルスクリーンの解像度。
inline constexpr int kGameScreenWidth = 800;
inline constexpr int kGameScreenHeight = 600;

// 文字列はすべて UTF-8。
std::string elapsedText(int seconds);
std::string fleetName(const Fleet& f);
std::string statusLine(const Fleet& f);
std::string statusLine(const Fleet& f, const std::string& displayName);
// 人間の艦隊（team 0・player 1）は playerName（分隊は「・分隊N」付き）、それ以外は fleetName(f)。
std::string displayFleetName(const Fleet& f, const std::string& playerName);
std::string conditionRow(const Fleet& f);

}  // namespace tdos
