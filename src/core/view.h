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
    double mapW = mapWidthFor(1);   // 対戦の開始時に Battle の大きさへ合わせる（win の startBattle）
    double mapH = mapHeightFor(1);
    // true なら画面を 180 度回転して描く（ONLINE の参加者の画面。段階 144）。worldToScreen / screenToWorld は中心からのずれの符号を両軸で反転する。
    // panCamera・zoomCamera も「画面上の見え方」の意味を保つ。既定は false（今までと同じ）。
    bool flipped = false;
};

// 画面に描く向き（ラジアン）。flipped なら heading + π、そうでなければ heading（正規化しない）。
double screenHeading(const Camera& cam, double heading);
Vec2 worldToScreen(const Camera& cam, Vec2 w);
// 画面上の線分 1 本。
struct Segment {
    Vec2 a;
    Vec2 b;
};
// 別の team の線と、ほぼ同じ線の上（横のずれが gap 未満）で gap より長く重なっている線に 1、そうでない線に 0（beams と同じ順）。
// teams は beams と同じ並びの team 番号。
std::vector<char> overlappingOpposingBeams(const std::vector<Segment>& beams, const std::vector<int>& teams, double gap);
Vec2 screenToWorld(const Camera& cam, Vec2 s);
// center を「画面がマップ内に収まる範囲」にクランプして設定する（収まらない軸はマップ中央）。
void centerCamera(Camera& cam, Vec2 target);
// 画面上で (dx, dy) ピクセル分ずらす。結果は centerCamera と同じ範囲にクランプ。
void panCamera(Camera& cam, double dxPixels, double dyPixels);

// ホイール steps ノッチ分ズームを変える（kZoomStep 刻み、kZoomMin..kZoomMax）。anchorScreen の下のワールド座標が動かないよう center を補正する。
void zoomCamera(Camera& cam, int steps, Vec2 anchorScreen);

// ズームの表示（kDefaultZoom が ×1.0）。UTF-8。
std::string zoomLabel(double zoom);


// team から見える（isVisible）敵の艦隊（旗艦だけ。敵の分隊はクリックの対象にしない）のうち screenPos に最も近く radiusPx 以内のものの id。なければ -1。
int pickEnemyFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0);

// MAP の左クリックの意味（段階 136。Windows 側の判断を core に寄せた）。
// 敵の艦隊（旗艦）と味方の艦隊・分隊が両方クリックの範囲に入っているときは、クリック位置に近いほう。敵の分隊は対象にしない。
// kind = LockEnemy（id は敵旗艦）／SelectAlly（id は味方）／Move（id は -1。空き地への移動指示）。
enum class MapClickKind { Move, LockEnemy, SelectAlly };
struct MapClick {
    MapClickKind kind;
    int id;
};
MapClick resolveMapClick(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0);

// ロックの切り替え後の一覧。すでに入っていれば外す。入っていなければ、敵艦隊（旗艦）だけをロックし（1 つまで。入れ替える）、
// 分隊・範囲外の id は一覧を変えない。
std::vector<int> toggledLockIds(const Battle& b, const std::vector<int>& lockIds, int enemyId);

// team の生きている艦隊のうち screenPos に最も近く radiusPx 以内のものの id。なければ -1。
int pickFleet(const Battle& b, int team, const Camera& cam, Vec2 screenPos, double radiusPx = 16.0);

// pickFleet と同じだが (team, player) の艦隊だけが対象。
int pickPlayerFleet(const Battle& b, int team, int player, const Camera& cam, Vec2 screenPos,
                    double radiusPx = 16.0);

// マップ全体を (0..mmW, 0..mmH) に線形対応させる。上が y=0。
// マップを縦横 4 等分する線の位置（i = 1..3 の x と y。MAP とミニマップで同じ区切りを引く）。
struct QuarterLines {
    double x[3];
    double y[3];
};
QuarterLines quarterLines(Vec2 mapSize);

// flipped なら (mmW - x, mmH - y) の点対称（画面の 180 度回転に合わせる）。
Vec2 worldToMinimap(Vec2 w, int mmW, int mmH, Vec2 mapSize = {5000.0, 10000.0}, bool flipped = false);
// 範囲外の入力はミニマップ内にクランプする。flipped なら点対称に戻してから世界座標にする。
Vec2 minimapToWorld(Vec2 m, int mmW, int mmH, Vec2 mapSize = {5000.0, 10000.0}, bool flipped = false);

// 撃破エフェクトのコマ。age は撃破からの tick 数。
enum class DestroyPhase { None, Cross, Rays, Dots };
int destroyEffectTicks(bool flagship);  // 表示する tick 数（分隊は短い）
DestroyPhase destroyEffectPhase(int age, bool flagship);
bool orderTorpid(Battle& b, int fleetId);
// ミサイルは分隊だけを撃つ。ロック済み（locked）のうち撃てる分隊の最寄り、無ければ見える敵分隊の最寄り。無ければ撃たず false。
bool orderTorpidAt(Battle& b, int fleetId, const std::vector<int>& locked);  // ロックなしの自動選びは、射程内の見える敵分隊すべて
// レーザーは旗艦だけを撃つ。ロック済みのうち射程内の旗艦の最寄り、無ければ射程内の見える敵旗艦の最寄り。無ければ false。
// fleetId の team から見える（isVisible）敵の旗艦が 1 つでもいるか。射程は問わない。レーザー ON の自動解除に使う。
bool hasVisibleEnemyFlagship(const Battle& b, int fleetId);
bool orderCannon(Battle& b, int fleetId, const std::vector<int>& locked);
// (team, player) の生きている分艦隊（旗艦以外）のうち id が最大のもの。なければ -1。
int newestSquadronId(const Battle& b, int team, int player);
int nextFleetId(const Battle& b, int team, int currentId);
// nextFleetId と同じだが (team, player) の生きている艦隊だけを巡回する。いなければ -1。
int nextPlayerFleetId(const Battle& b, int team, int player, int currentId);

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
// 集合のトグル。対象の分隊がすべて集合中ならキャンセルして集合前の指示・行動に戻し（false）、そうでなければ全員を集合させる（true）。
bool toggleGatherFor(Battle& b, const std::vector<int>& fleetIds);
// splitSquadron が成功する条件なら空文字、失敗するなら理由（日本語）。
// fleetId の艦隊・分隊（同じ team・player）が、艦隊の総数の上限 kMaxFleets までに、あと何隻の分隊を出せるか。fleetId が不正・死亡なら 0。
int launchLimit(const Battle& b, int fleetId);
std::string splitFailureReason(const Battle& b, int fleetId, int count);

// selectedId の team に、操作中の親（同じ player）を除く旗艦があるか（生死は問わない）。selectedId が不正なら false。
bool hasAllyFlagships(const Battle& b, int selectedId);

// CONDITION に並べる id（最大 4）。selectedId の team の、操作中の親を除く旗艦（id 順。轟沈した旗艦も残る）。
// それが無ければ lockIds のうち、生きていて相手の team で視界内のもの（旗艦が先、次に分隊。重複は 1 回）。
// selectedId が不正なら空。
std::vector<int> conditionIds(const Battle& b, int selectedId, const std::vector<int>& lockIds);

// レーザーの状態（0 = OFF、1 = ON、2 = 固定 ON）。Q（lock=false）は ON/OFF の切り替えで、固定も OFF にする。
// Shift+右クリック（lock=true）はどの状態からでも固定 ON にする。
int toggledLaserState(int current, bool lock);
// 敵の旗艦が見えなくなったとき、自動で OFF にしてよい状態か（通常の ON だけ。固定は OFF にしない）。
bool laserAutoOffAllowed(int state);

// 艦隊用の命令の向かう先。id が index 1 ならそのまま、分隊なら同じ team・player の生きている index 1 の id。無効・親が死亡なら -1。
int parentFleetId(const Battle& b, int id);

// 左上の「(発艦中)/(発艦中 + 発艦可能)」用の数（段階 135）。fleetId の艦隊（分隊なら親の艦隊）の team・player で数える。
// deployed = 生きている艦隊 + 分隊（旗艦を含む）、available = launchLimit（撃破の直後で戻っていない枠は含まない）。fleetId が不正なら両方 0。
struct SlotCounts {
    int deployed;
    int available;
};
SlotCounts slotCounts(const Battle& b, int fleetId);

// 操作中の艦隊（主選択 + 複数操作の追加分）。group が空でなければ複数操作。複数操作の対象は分隊だけで、艦隊と同時には操作しない。
struct Selection {
    int main = -1;
    std::vector<int> group;
};
// Shift + 左クリックで味方 clickedId を選びに加える・外す。艦隊（旗艦）は無視、分隊は
// 主選択が艦隊なら艦隊を外してその分隊を主選択に、主選択が分隊なら追加・解除（主選択を外したら残りの先頭が主選択）。
// 死んだ・無効・味方でない id は無視。
Selection shiftClickSelect(const Battle& b, const Selection& cur, int clickedId);
// 複数操作・発艦直後の分隊が命令を 1 つ出したあとに操作を戻す先（親の艦隊）。親がいなければ -1。
int releaseTarget(const Battle& b, int selected);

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
// 両チームの人間プレイヤーの名前（team ごと。空なら、その team には名前がなく、従来の「味方／敵 第N艦隊」「主艦隊」を使う）。
// OFFLINE は {自分の艦隊名, ""}、ONLINE は自分の team に自分の名前、相手の team に相手の名前。
struct TeamNames {
    std::string fleet[2];
    std::string army[2];
};
// 上の 3 つの名前の関数の、TeamNames 版。player 1 の艦隊（とその分隊）は、その team の名前を使う（空なら従来の名前）。
std::string displayFleetName(const Fleet& f, const TeamNames& n);
std::string conditionFleetName(const Fleet& f, const TeamNames& n);
std::string mapFleetName(const Fleet& f, const TeamNames& n);
// 軍名（player 1 の艦隊だけ。それ以外・未入力は空）。
std::string armyNameOf(const Fleet& f, const TeamNames& n);

// CONDITION に出す名前。displayFleetName から先頭の「味方」を除く（「第2艦隊」「第2艦隊・分隊1」）。
std::string conditionFleetName(const Fleet& f, const std::string& playerName);
// MAP の旗艦に出す名前。人間の旗艦は playerName（設定の名前）、ほかは「味方第N艦隊」「敵第N艦隊」。
// player 1 の艦隊（味方・敵とも第 1 艦隊）は先頭に★。
std::string mapFleetName(const Fleet& f, const std::string& playerName);
std::string conditionRow(const Fleet& f);

}  // namespace tdos
