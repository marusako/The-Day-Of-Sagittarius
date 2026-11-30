# 08 修正 4（戦闘の調整・砲撃・リスタート・視点・BGM）

全体は PLAN.md、設計は承認済みの修正プラン 4 を参照。段階 16（戦闘調整・砲撃など）と 17（BGM）を順に進める。この文書は core の外から見える形（テスト対象）を書く。

## 段階 16: 戦闘調整・砲撃・リスタート・視点・起動時ウィンドウ

### tuning.h（namespace tdos、`inline constexpr`）
- `kShellSpeed = 400.0`（/秒）、`kShellRange = 350.0`、`kShellHitRadius = 10.0`、`kShellBaseDamage = 200`、`kCannonIntervalTicks = 15`、`kDefaultMissileIntervalTicks = 60`（kMissileSpeed=200 より kShellSpeed が大きいこと）

### sim.h
- `BattleConfig::missileIntervalTicks`（int、既定 `kDefaultMissileIntervalTicks`）。0 以下は「間隔なし」（クールダウン 0 と同じ扱い）
- `Fleet` に `int missileCooldown`、`int cannonCooldown`（tick 数、初期 0）を追加。`Battle::tick()` ごとに、生きている艦隊のこれらを 1 減らす（0 未満にならない）
- `bool Battle::fireMissile(...)`: 従来の条件に加え、`missileCooldown > 0` なら false（何も変えない）。成功したら `missileCooldown = max(0, config.missileIntervalTicks)` を設定する
- `struct Shell { int team; Vec2 pos; Vec2 dir; double travelled; bool alive; }`。`const std::vector<Shell>& Battle::shells() const`
- `bool Battle::fireCannon(int fleetId, int targetFleetId)`: 撃つ艦隊が生きていて、対象が生きた敵（別 team）で、`isVisible(撃つ側の team, targetFleetId)` が真、撃つ艦隊との距離が `kShellRange` 以下、`cannonCooldown == 0` のとき true。成功で `cannonCooldown = kCannonIntervalTicks`、撃つ艦隊の位置から対象の現在位置へ向かう単位ベクトルを `dir` とする Shell（`team`=撃った側、`travelled`=0、`alive`=true）を `shells()` に追加。弾数（`missiles`）は変えない。失敗時は何も変えない（距離 0 のときは dir=(0,-1) で撃てる）
- `Battle::tick()`: 各 Shell を `dir × kShellSpeed / kTicksPerSec` だけ直進させ `travelled` を加算。移動後、自分と違う team の生きた艦隊で距離が `kShellHitRadius` 以下のものがあれば（複数なら最も近いもの）、その艦隊の `ships` を `shellDamage(撃った側の攻撃配分, 被弾側の防御配分)` 減らし（0 未満にならない。0 になれば `alive=false`）、Shell は消す。`travelled >= kShellRange` になった Shell も消す。消えた Shell は `shells()` から取り除かれる（`alive=false` のまま残さない）。マップ外へ出た Shell も消す
- `int shellDamage(int attackStat, int defenseStat)`: `max(1, kShellBaseDamage × (50+attack) / (50+defense))`（整数、`missileDamage` と同じ丸め方）
- `BattleSnapshot` に `std::vector<Shell> shells` を追加。`snapshot()` / `fromSnapshot` が Shell・各艦隊のクールダウン・`config.missileIntervalTicks` を往復する。`fromSnapshot` は、クールダウンが負・Shell の座標や dir が NaN/無限・`travelled` が負の入力を false（out は変えない）にする

### ai.h
- `void runAutoFire(Battle& b, int team, int player)`: (team, player) の生きている艦隊（旗艦・分隊すべて）について、移動の命令は出さず、`runAi` の発射部分と同じ優先順位（旗艦は敵の旗艦だけ狙い弾を温存、分隊は大将→旗艦→最寄りの見える敵）で `fireMissile` を試す。クールダウン中・弾切れ・見える敵がいない・射程外なら撃たない。艦隊の目的地・速度は変えない
- `runAi` の発射も `fireMissile` を使うので、クールダウンに従う（変更なし）

### view.h
- `centerCamera` / `panCamera` / `zoomCamera` の center を「画面がマップ内に収まる範囲」へクランプ: x は `[viewW/2/zoom, kMapWidth - viewW/2/zoom]`、y は `[viewH/2/zoom, kMapHeight - viewH/2/zoom]`。範囲が成立しない（`viewW/zoom >= kMapWidth` など、下限が上限を超える）軸は、マップ中央（x=kMapWidth/2、y=kMapHeight/2）に固定。その結果、ズームしても画面の端がマップ外に出ない（収まる軸では `screenToWorld` で画面の四隅がすべてマップ内）。`zoomCamera` は従来どおり anchor の下のワールド座標が動かないよう補正するが、クランプが効く場合は center がクランプされる（zoom の範囲・丸めは従来どおり）
- `int newestSquadronId(const Battle& b, int team, int player)`: (team, player) の生きている艦隊のうち index が 1（旗艦）でないものから id が最大のもの。なければ -1
- `bool orderCannon(Battle& b, int fleetId, int targetId)`: `b.fireCannon(fleetId, targetId)` が成功すれば true。失敗（targetId が不正・不可視・射程外など、-1 も含む）なら、`fleetId` の team から見える敵のうち、`kShellRange` 以内で最も近いものへ `fireCannon` を試し、その結果を返す（なければ false）

### settings.h
- `Action` に `Cannon` を末尾に追加、`kActionCount = 16`。既定キーは Cannon = G(0x47)、SwitchMain = Tab(0x09)、NextFleet = Q(0x51)。それ以外は従来どおり。重複なし。`actionLabel(Action::Cannon)` は「砲撃」
- `Settings` に `int missileInterval`（10 分の 1 秒単位。既定 20）。`serializeSettings` に `combat.missileInterval=<値>` を出す。`parseSettings` は 5〜100 に丸める（数字でない・無い場合は既定 20）。format によらず読む
- `serializeSettings` の先頭行は `format=4`。`parseSettings` は `format=4` の行があるときだけキー割り当てを読み、それ以外（1・2・3・無し）は旧形式扱いでキーを既定（新配置）にする。その他の規則は従来の format=3 と同じ

### save.h
- 先頭行は `TDOS-SAVE 2`。Shell・各艦隊の `missileCooldown`/`cannonCooldown`・`config.missileIntervalTicks` を書き、読んで同じ状態に戻る（`serializeSave` → `parseSave` → `serializeSave` が同一文字列）。`TDOS-SAVE 1` は `parseSave` が false を返し、error に「旧形式」を含む日本語の理由を入れる

### 補足（tester の確認で決めたこと）
- 「大将」は敵 player 1 の旗艦、「旗艦」は敵の他 player の旗艦（index 1）。複数見えるときの選び方は `runAi` の既存の動作に合わせる
- `Shell` は集成体初期化できる並び `{team, pos, dir, travelled, alive}`。クールダウンは発射成功の直後に `missileIntervalTicks`（0 以下なら 0）になり、次の tick から 1 ずつ減る
- 砲撃の射程判定・命中判定は「以下」。`parseSave` も `fromSnapshot` と同じ基準で不正値を拒否する。`runAutoFire` は呼び出しごとに各艦隊が最大 1 発
- `orderCannon` は射手が不正・死亡なら false。`toBattleConfig` は変えない（アプリ側が `missileIntervalTicks` を設定値から入れる）
- 既存テストの `makeConfig` は `missileIntervalTicks = 0`（連射する既存テストの意味を保つため。`tests/sim_test_util.h` は tester が更新済み）

### Windows 側（テスト対象外。実機確認）
- パン速度 20px/tick、メニュー「リスタート(&R)」（確認ダイアログ、同じ出撃設定で最初から）、F 後の `lastSquadronId` 更新、人間の自動ミサイル（AI と同じ間隔、一時停止中は呼ばない）、G で砲撃、索敵円は選択中の艦隊の外側 1 本のみ、Shell の描画、設定「その他」に攻撃間隔スライダー、起動時は常に標準ウィンドウ

## 段階 17: BGM（手元の `bgm.wav`）

### core の外から見える形（新規 `src/core/wav.h/.cpp`、namespace tdos）
- `struct WavData { int sampleRate = 0; int channels = 0; std::vector<float> samples; };`（samples はインターリーブ、-1..1）
- `bool parseWav(const std::vector<unsigned char>& bytes, WavData& out, std::string* error)`: RIFF/WAVE。`fmt ` と `data` を探し、他のチャンクは読み飛ばす（奇数サイズのチャンクは 1 バイトの詰め物を飛ばす）。対応: PCM 16bit・24bit・32bit（format 1）、IEEE float 32bit（format 3）、WAVE_FORMAT_EXTENSIBLE（0xFFFE）でも中身が上記なら可。チャンネルは 1 か 2。それ以外・壊れたデータ・data が無い・data の長さがファイルより長い（切れている）ものは false で out は変えず、error に日本語の理由。data の長さがフレームの整数倍でないときは端数を捨てる
- `void trimSilence(WavData& w, double thresholdRelPeak)`: 全体のピーク絶対値 × thresholdRelPeak を閾値として、先頭・末尾の、閾値未満のフレーム（全チャンネルの絶対値が閾値未満）が続く範囲を切る。すべて無音なら何もしない。フレーム単位で切る（チャンネルがずれない）
- `double peakGain(const WavData& w, double targetPeak)`: `targetPeak / ピーク`。ピークが 0（無音・空）なら 1.0
- `void makeLoopable(WavData& w, double crossfadeSeconds)`: 長さが crossfade 区間（frames = round(秒 × sampleRate)）の 2 倍未満なら何もしない。そうでなければ、末尾の区間 T（frames 個）を先頭の区間 H へ「先頭 H のサンプル × sin(位相) ＋ 末尾 T のサンプル × cos(位相)」（位相は 0→π/2 に線形、等パワー）で重ね合わせて H を置き換え、末尾 T を取り除く（長さは frames 減る）。結果をそのままループさせたとき、最後のフレームから最初のフレームへの振幅差は、元の曲の隣り合うフレームの振幅差と同程度（元の曲の最大フレーム間差の 2 倍以下）になる。frames が 0 なら何もしない
- 合成した WAV（正弦波など）で、解析・無音の切り詰め・ゲイン・ループの継ぎ目を確かめる

### Windows 側（実機確認。テスト対象外）
- `src/win/bgm.h/.cpp`: exe のフォルダの `bgm.wav` を読み、`parseWav` → `trimSilence(-40dB)` → `peakGain(約 -3dB)` → `makeLoopable(1.5 秒)` → 16bit にして winmm の `waveOut` でループ再生。音量は設定の `effectiveVolumePercent(マスター, BGM)`。対戦開始で再生、タイトルへ戻る・終了で停止。ファイルが無い・読めないときは何もしない。`.gitignore` に `bgm.wav`（音源はリポジトリ・配布物に入れない）

## 段階 18: 仕上げ（艦隊名の表示・ミニマップのドラッグ・SE の仕組みと仮の効果音）

### core の外から見える形
- `view.h`
  - `std::string displayFleetName(const Fleet& f, const std::string& playerName)`: `f.team == 0 && f.player == 1`（人間の艦隊）なら `playerName`（`index >= 2` のときは `playerName + "・分隊" + std::to_string(index - 1)`）、それ以外は従来の `fleetName(f)`
  - `std::string statusLine(const Fleet& f, const std::string& displayName)`: 従来の `statusLine(f)` の `fleetName(f)` の部分を `displayName` に置き換えた文字列。`statusLine(f)` は `statusLine(f, fleetName(f))` と同じ結果
- `sim.h`（namespace tdos）
  - `enum class BattleEventType { MissileFired, CannonFired, Hit, Destroyed };`、`struct BattleEvent { BattleEventType type; int team; int fleetId; };`
  - `std::vector<BattleEvent> Battle::takeEvents()`: 前回の `takeEvents` 以降に起きたイベントを発生順に返し、中身を空にする（`const` ではない）。イベントは snapshot に含めず、`fromSnapshot` で作った Battle は空から始まる
  - 発生: `fireMissile` 成功で `MissileFired`（team=撃った側の team、fleetId=撃った艦隊）、`fireCannon` 成功で `CannonFired`（同じ）。`tick()` 中にミサイルまたは Shell が敵艦隊へ命中して隻数が減ったとき `Hit`（team=被弾側の team、fleetId=被弾した艦隊）。艦隊の隻数が 0 になって `alive=false` になったとき、その `Hit` の直後に `Destroyed`（team・fleetId は同じ）。失敗した発射・命中しなかった弾ではイベントは増えない。`splitSquadron`・`warpFleet`・`setDestination` ではイベントは増えない
- 新規 `src/core/sound.h/.cpp`（namespace tdos）
  - `enum class SoundId { MissileFired, CannonFired, Hit, Destroyed };`
  - `SoundId soundForEvent(const BattleEvent& e)`: 種類の対応そのまま
  - `int soundPriority(SoundId s)`: Destroyed > Hit > CannonFired > MissileFired（大きいほど優先。値は異なる整数）
  - `std::vector<float> synthesizeSound(SoundId s, int sampleRate)`: モノラルの短い合成音（-1..1）。長さは MissileFired 0.12〜0.3 秒、CannonFired 0.1〜0.3 秒、Hit 0.1〜0.3 秒、Destroyed 0.3〜0.8 秒（sampleRate=22050 のとき）。ピークの絶対値は 0.1 以上 1.0 以下。先頭と末尾のサンプルの絶対値は 0.02 以下（クリックノイズを避ける）。同じ入力から同じ列が返る。`sampleRate <= 0` なら空
  - `std::vector<unsigned char> makeWavBytes(const std::vector<float>& mono, int sampleRate, int volumePercent)`: 16bit PCM モノラルの WAV バイト列（44 バイトのヘッダー＋データ）。サンプルに `volumePercent/100`（0..100 に丸める）を掛け、-32767..32767 に丸める。`parseWav` で読み戻せる（`channels=1`、`sampleRate` 一致、サンプル数一致、値は誤差 1e-3 以内で `mono × volume/100`）

### Windows 側（実機確認。テスト対象外）
- 艦隊名: 左上の情報行・STATUS・CONDITION の艦隊名を `displayFleetName(f, settings.fleetName)` に置き換える（人間の艦隊だけ設定の艦隊名になる）
- ミニマップのドラッグ: ミニマップを左ボタンで押したまま動かすと、押している間の位置へ移動先が追従する（ミニマップの外へ出ても `minimapToWorld` のクランプで内側に収まる）。マップ上の長押しと同じ仕組み
- SE: 毎 tick のあとで `takeEvents()` を取り出し、そのフレームの中で `soundPriority` が最大のものを `PlaySoundW`（`SND_MEMORY | SND_ASYNC | SND_NODEFAULT`）で鳴らす（`synthesizeSound(id, 22050)` → `makeWavBytes(音量 = effectiveVolumePercent(master, se))`。音量 0 なら鳴らさない）。一時停止中・戦闘外は鳴らさない。合成した WAV はメモリに保持して鳴らし終えるまで解放しない（SND_ASYNC のため、最後に鳴らした分を static に持つ）。最初の 1 回は仮の音で、のちに差し替える
