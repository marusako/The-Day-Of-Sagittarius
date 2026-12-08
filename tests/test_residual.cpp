// P2b（行き先をずらす残差の方策）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P2b」。
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/match.h"
#include "core/policy.h"
#include "core/setup.h"
#include "core/sim.h"
#include "core/view.h"
#include "test_main.h"

using namespace tdos;

namespace {

// ---- 方策 ----

// 中間層なしで、重みは 0、出力のバイアスだけを (biasX, biasY) にした残差の方策。
Policy shiftPolicy(double biasX, double biasY) {
    std::vector<double> w(residualWeightCount({}), 0.0);
    w[kPolicyInput * kResidualOutputs + 0] = biasX;
    w[kPolicyInput * kResidualOutputs + 1] = biasY;
    return makeResidualPolicy({}, w);
}

// 決定的な疑似乱数で重みを作る。
std::vector<double> randomWeights(int n, uint32_t seed) {
    std::vector<double> w;
    uint32_t s = seed;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        w.push_back((static_cast<double>(s >> 8) / 16777216.0 - 0.5) * 2.0);
    }
    return w;
}

// ---- 試合 ----

SetupConfig lv4Setup(int choice) {
    SetupConfig sc;
    sc.playersChoice = choice;
    sc.allyAi = 3;
    sc.enemyAi = 3;
    return sc;
}

bool sameCmd(const AiCommand& a, const AiCommand& b) {
    return a.tick == b.tick && a.team == b.team && a.player == b.player && a.fleetId == b.fleetId && a.kind == b.kind && a.x == b.x &&
           a.y == b.y && a.arg == b.arg && a.value == b.value;
}

bool sameLog(const std::vector<AiCommand>& a, const std::vector<AiCommand>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (!sameCmd(a[i], b[i])) return false;
    return true;
}

struct Run {
    std::vector<std::vector<double>> states;  // tick ごとの全艦隊の位置・艦数・生死
    std::vector<AiCommand> log;
};

Run runResidual(int choice, const Policy* p0, const Policy* p1, int ticks) {
    const SetupConfig sc = lv4Setup(choice);
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    Run r;
    runner.setCommandLog(&r.log);
    if (p0) runner.setPolicy(0, p0);
    if (p1) runner.setPolicy(1, p1);
    for (int i = 0; i < ticks && b.winner() == -1; ++i) {
        runner.update(b);
        b.tick();
        std::vector<double> row;
        for (const Fleet& f : b.fleets()) {
            row.push_back(f.pos.x);
            row.push_back(f.pos.y);
            row.push_back(static_cast<double>(f.ships));
            row.push_back(f.alive ? 1.0 : 0.0);
        }
        r.states.push_back(row);
    }
    return r;
}

bool flagshipAlive(const Battle& b, int team, int player) {
    for (const Fleet& f : b.fleets())
        if (f.team == team && f.player == player && f.index == 1) return f.alive;
    return false;
}

// ずらしの対象になる分隊か（team 0 の、生きていて指示中でも追従中でもない分隊）。
bool eligible(const Fleet& f) { return f.team == 0 && f.index != 1 && f.alive && !f.ordered && f.followTarget < 0; }

bool closeTo(double a, double b) { return std::fabs(a - b) < 1e-6; }

// ---- 影の試合との突き合わせ ----
// 判断のたびに、同じ状態の試合と AiRunner を複製し、方策を外して判断させる（= CPU だけの命令と行き先）。
// 本番の命令の記録は「影の記録」に「方策が足した命令」が混ざったものになる。

struct ShadowStats {
    int decisions = 0;
    int checked = 0;           // 行き先を確かめた分隊の延べ数
    int held = 0;              // 前の判断と同じ基準のまま確かめた数（積み重ならないことの確認になる）
    int kept = 0;              // CPU が行き先を変えず、ずらす前の値を基準にした数
    int clamped = 0;           // マップの端で丸めた数
    int noDestBase = 0;        // 行き先が無く、いまの位置を基準にした数
    int extras = 0;            // 方策が足した命令の数
    int orderedSeen = 0;       // 指示中の分隊を確かめた数
    int followSeen = 0;        // 追従中の分隊を確かめた数
    int wrongDest = 0;         // 行き先が「基準 + ずらし」でない
    int badExtra = 0;          // 方策が足した命令が、分隊の行き先でない、または対象外の艦隊へのもの
    int noopExtra = 0;         // 行き先が変わらないのに呼んだ
    int unloggedChange = 0;    // 行き先を変えたのに記録が無い
    int lostCpuCommand = 0;    // CPU の命令が、方策をつけた側の記録に無い
    int excludedChanged = 0;   // 対象外（旗艦・指示中・追従中・相手チーム）の行き先が CPU だけのときと違う
    int outOfMap = 0;
};

void runShadow(int choice, double biasX, double biasY, int ticks, bool giveUserOrders, ShadowStats& s, int level = 3) {
    const Policy p = shiftPolicy(biasX, biasY);
    const double offX = std::tanh(biasX) * kResidualRange;
    const double offY = std::tanh(biasY) * kResidualRange;
    SetupConfig sc = lv4Setup(choice);
    sc.allyAi = level;
    sc.enemyAi = level;
    Battle b(toBattleConfig(sc));
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    std::vector<AiCommand> log;
    runner.setCommandLog(&log);
    runner.setPolicy(0, &p);
    std::map<int, Vec2> base;     // 分隊ごとの、直前の基準の行き先
    std::map<int, Vec2> shifted;  // 分隊ごとの、直前にずらした行き先

    for (int i = 0; i < ticks && b.winner() == -1; ++i) {
        if (b.tickCount() % kAiIntervalTicks != 0) {
            runner.update(b);
            b.tick();
            continue;
        }
        if (giveUserOrders && b.tickCount() % (60 * kAiIntervalTicks) == 0) {
            for (const Fleet& f : b.fleets()) {
                if (!eligible(f)) continue;
                orderMoveFor(b, std::vector<int>{f.id}, Vec2{b.mapW() * 0.1, b.mapH() * 0.1});
                break;
            }
        }
        const Battle before = b;
        Battle sb = b;
        AiRunner shadow = runner;
        std::vector<AiCommand> slog;
        shadow.setCommandLog(&slog);
        shadow.setPolicy(0, nullptr);
        shadow.update(sb);
        const size_t start = log.size();
        runner.update(b);
        ++s.decisions;

        std::vector<AiCommand> extras;
        size_t j = 0;
        for (size_t k = start; k < log.size(); ++k) {
            if (j < slog.size() && sameCmd(log[k], slog[j]))
                ++j;
            else
                extras.push_back(log[k]);
        }
        s.lostCpuCommand += static_cast<int>(slog.size() - j);
        s.extras += static_cast<int>(extras.size());

        for (const AiCommand& c : extras) {
            const Fleet& f = sb.fleets()[static_cast<size_t>(c.fleetId)];
            if (c.kind != AiCommandKind::Destination || c.arg != 0 || c.team != f.team || c.player != f.player || !eligible(f))
                ++s.badExtra;
            else if (f.hasDest && closeTo(c.x, f.dest.x) && closeTo(c.y, f.dest.y))
                ++s.noopExtra;
        }

        for (const Fleet& f : b.fleets()) {
            const Fleet& cpu = sb.fleets()[static_cast<size_t>(f.id)];
            if (!f.alive) continue;
            // 旗艦が沈んだ player の分隊をずらすかは、プランに無いので確かめない
            if (cpu.team == 0 && cpu.index != 1 && !flagshipAlive(sb, cpu.team, cpu.player)) continue;
            if (!eligible(cpu)) {
                if (cpu.team == 0 && cpu.index != 1) {
                    if (cpu.ordered) ++s.orderedSeen;
                    if (cpu.followTarget >= 0) ++s.followSeen;
                }
                if (f.hasDest != cpu.hasDest || (f.hasDest && (!closeTo(f.dest.x, cpu.dest.x) || !closeTo(f.dest.y, cpu.dest.y))) ||
                    f.followTarget != cpu.followTarget)
                    ++s.excludedChanged;
                base.erase(f.id);
                shifted.erase(f.id);
                continue;
            }
            // 基準の行き先を決める
            const bool existed = static_cast<size_t>(f.id) < before.fleets().size();
            Vec2 from = cpu.pos;
            if (!cpu.hasDest) {
                ++s.noDestBase;
            } else {
                from = cpu.dest;
                const auto it = shifted.find(f.id);
                bool unchanged = false;  // CPU が、前の判断でずらした値を変えていない
                if (existed && it != shifted.end()) {
                    const Fleet& old = before.fleets()[static_cast<size_t>(f.id)];
                    unchanged = old.hasDest && closeTo(old.dest.x, it->second.x) && closeTo(old.dest.y, it->second.y) &&
                                closeTo(cpu.dest.x, it->second.x) && closeTo(cpu.dest.y, it->second.y);
                }
                if (unchanged) {
                    from = base[f.id];
                    ++s.kept;
                }
            }
            const Vec2 want{std::clamp(from.x + offX, 0.0, b.mapW()), std::clamp(from.y + offY, 0.0, b.mapH())};
            if (base.count(f.id) && closeTo(base[f.id].x, from.x) && closeTo(base[f.id].y, from.y)) ++s.held;
            if (!closeTo(want.x, from.x + offX) || !closeTo(want.y, from.y + offY)) ++s.clamped;
            base[f.id] = from;
            shifted[f.id] = want;
            ++s.checked;

            // いる場所がそのまま行き先になる場合は、呼ばなくてもよい
            const bool alreadyThere = !cpu.hasDest && closeTo(want.x, cpu.pos.x) && closeTo(want.y, cpu.pos.y);
            if (!alreadyThere && !(f.hasDest && closeTo(f.dest.x, want.x) && closeTo(f.dest.y, want.y))) {
                if (s.wrongDest == 0)
                    std::cerr << "  最初のずれ: tick " << b.tickCount() << " 艦隊 " << f.id << " 行き先 (" << (f.hasDest ? f.dest.x : -1.0) << ", "
                              << (f.hasDest ? f.dest.y : -1.0) << ") 期待 (" << want.x << ", " << want.y << ")\n";
                ++s.wrongDest;
            }
            if (f.hasDest && (!cpu.hasDest || !closeTo(f.dest.x, cpu.dest.x) || !closeTo(f.dest.y, cpu.dest.y))) {
                bool logged = false;
                for (const AiCommand& c : extras)
                    if (c.fleetId == f.id && c.kind == AiCommandKind::Destination && closeTo(c.x, f.dest.x) && closeTo(c.y, f.dest.y))
                        logged = true;
                if (!logged) ++s.unloggedChange;
            }
            if (f.hasDest && (f.dest.x < 0.0 || f.dest.x > b.mapW() || f.dest.y < 0.0 || f.dest.y > b.mapH())) ++s.outOfMap;
        }
        b.tick();
    }
}

void checkShadowClean(const ShadowStats& s) {
    CHECK(s.checked > 0);
    CHECK(s.extras > 0);
    CHECK_EQ(s.wrongDest, 0);
    CHECK_EQ(s.badExtra, 0);
    CHECK_EQ(s.noopExtra, 0);
    CHECK_EQ(s.unloggedChange, 0);
    CHECK_EQ(s.lostCpuCommand, 0);
    CHECK_EQ(s.excludedChanged, 0);
    CHECK_EQ(s.outOfMap, 0);
}

// ---- ファイル ----

std::string tempFile(const char* name) {
    return (std::filesystem::temp_directory_path() / (std::string("tdos_residual_test_") + name)).string();
}

std::vector<char> fileBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// 形式どおり（TDPL、層の数、各層の大きさ、重み 0）のファイルを作る。
void writeLayersFile(const std::string& path, const std::vector<int>& layers) {
    std::vector<char> bytes = {'T', 'D', 'P', 'L'};
    auto put32 = [&](int32_t v) {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
    };
    put32(static_cast<int32_t>(layers.size()));
    for (int n : layers) put32(n);
    size_t count = 0;
    for (size_t i = 1; i < layers.size(); ++i) count += static_cast<size_t>(layers[i - 1] * layers[i] + layers[i]);
    bytes.insert(bytes.end(), count * 8, 0);
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// ---- runMatch と同じ条件の試合 ----

struct Replay {
    int winner = -1;
    int ticks = 0;
    int alive[2] = {0, 0};
    int ships[2] = {0, 0};
    int sunk = 0;
};

Replay replayMatch(const MatchSpec& spec) {
    SetupConfig sc = lv4Setup(spec.playersChoice);
    BattleConfig bc = toBattleConfig(sc);
    bc.allocation[0] = spec.allocation[0];
    bc.allocation[1] = spec.allocation[1];
    bc.tune = gameDefaultTuning();
    Battle b(bc);
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    while (b.winner() == -1 && b.tickCount() < spec.maxTicks) {
        runner.update(b);
        b.tick();
    }
    Replay r;
    r.winner = b.winner();
    r.ticks = b.tickCount();
    for (const Fleet& f : b.fleets()) {
        if (f.index != 1) continue;
        if (f.alive) {
            ++r.alive[f.team];
            r.ships[f.team] += f.ships;
        } else {
            ++r.sunk;
        }
    }
    return r;
}

}  // namespace

// ---- 外から見える形 ----

TEST(residual_constants_weight_count_and_make) {
    CHECK_EQ(kResidualOutputs, 2);
    CHECK(kResidualRange == 400.0);
    CHECK_EQ(residualWeightCount({}), 125 * 2 + 2);
    CHECK_EQ(residualWeightCount({16}), 125 * 16 + 16 + 16 * 2 + 2);
    CHECK_EQ(residualWeightCount({8, 4}), 125 * 8 + 8 + 8 * 4 + 4 + 4 * 2 + 2);

    const int n = residualWeightCount({3});
    Policy shortP = makeResidualPolicy({3}, std::vector<double>{1.0, 2.0});
    CHECK((shortP.layers == std::vector<int>{kPolicyInput, 3, 2}));
    CHECK_EQ(static_cast<int>(shortP.weights.size()), n);
    CHECK(shortP.weights[0] == 1.0 && shortP.weights[1] == 2.0);
    CHECK(shortP.weights[2] == 0.0 && shortP.weights[n - 1] == 0.0);
    std::vector<double> longW(n + 5, 3.0);
    longW[n - 1] = 7.0;
    Policy longP = makeResidualPolicy({3}, longW);
    CHECK_EQ(static_cast<int>(longP.weights.size()), n);
    CHECK(longP.weights[n - 1] == 7.0);

    CHECK(isResidualPolicy(shortP));
    CHECK(isResidualPolicy(makeResidualPolicy({}, {})));
    CHECK(!isResidualPolicy(makePolicy({}, {})));
    CHECK(!isResidualPolicy(makePolicy({8}, {})));
}

// ---- 条件 1: 重みが 0 なら方策なしと同じ ----

TEST_HEAVY(residual_zero_weights_match_equals_no_policy) {
    const Policy zero = makeResidualPolicy({}, std::vector<double>(residualWeightCount({}), 0.0));
    const Policy zeroHidden = makeResidualPolicy({8}, std::vector<double>(residualWeightCount({8}), 0.0));
    const Run base1 = runResidual(0, nullptr, nullptr, 6000);
    const Run a = runResidual(0, &zero, &zero, 6000);
    CHECK(!base1.log.empty());
    CHECK(a.states == base1.states);
    CHECK(sameLog(a.log, base1.log));
    const Run base3 = runResidual(1, nullptr, nullptr, 3000);
    const Run b = runResidual(1, &zeroHidden, nullptr, 3000);
    CHECK(b.states == base3.states);
    CHECK(sameLog(b.log, base3.log));
}

// ---- 条件 2: 行き先は基準 + ずらし ----

// 方策が最初に効く判断までは、方策なしの試合と同じ状態なので、そのまま基準の行き先と比べられる。
TEST(residual_first_shift_is_tanh_times_range_from_cpu_destination) {
    const double biasX = 0.5, biasY = -0.25;
    const Policy p = shiftPolicy(biasX, biasY);
    const SetupConfig sc = lv4Setup(0);
    Battle base(toBattleConfig(sc)), with(toBattleConfig(sc));
    AiRunner baseRunner(sc), withRunner(sc);
    baseRunner.setAllyLeadCpu(true);
    withRunner.setAllyLeadCpu(true);
    std::vector<AiCommand> baseLog, withLog;
    baseRunner.setCommandLog(&baseLog);
    withRunner.setCommandLog(&withLog);
    withRunner.setPolicy(0, &p);
    int compared = 0;
    for (int i = 0; i < 100 * kAiIntervalTicks; ++i) {
        baseRunner.update(base);
        withRunner.update(with);
        if (!sameLog(baseLog, withLog)) {
            CHECK_EQ(base.fleets().size(), with.fleets().size());
            for (const Fleet& f : base.fleets()) {
                if (!eligible(f)) continue;
                const Fleet& g = with.fleets()[static_cast<size_t>(f.id)];
                const Vec2 from = f.hasDest ? f.dest : f.pos;
                const double wx = std::clamp(from.x + std::tanh(biasX) * kResidualRange, 0.0, base.mapW());
                const double wy = std::clamp(from.y + std::tanh(biasY) * kResidualRange, 0.0, base.mapH());
                CHECK(g.hasDest);
                CHECK(closeTo(g.dest.x, wx));
                CHECK(closeTo(g.dest.y, wy));
                ++compared;
            }
            break;
        }
        base.tick();
        with.tick();
    }
    CHECK(compared > 0);
}

TEST(residual_large_x_bias_shifts_destination_by_range_without_accumulating) {
    ShadowStats s;
    runShadow(0, 100.0, 0.0, 6000, false, s);  // tanh(100) = 1 なので、ずらしは (+400, 0)
    checkShadowClean(s);
    CHECK(s.decisions > 100);
    CHECK(s.held > 0);  // 同じ基準のまま何回も判断した場面がある
}

TEST(residual_shift_is_clamped_inside_map) {
    const double dirs[4][2] = {{100.0, 0.0}, {-100.0, 0.0}, {0.0, 100.0}, {0.0, -100.0}};
    int clamped = 0;
    for (const auto& d : dirs) {
        ShadowStats s;
        runShadow(0, d[0], d[1], 3000, false, s);
        checkShadowClean(s);
        clamped += s.clamped;
    }
    CHECK(clamped > 0);  // 丸めが必要な場面を実際に通っている
}

// Lv1 の CPU は分隊に毎回は命令しないので、「前の判断でずらした値のまま CPU が変えていない」場面を通る。
TEST(residual_shift_does_not_accumulate_when_cpu_keeps_destination) {
    ShadowStats s;
    runShadow(0, 100.0, 0.0, 6000, false, s, 0);
    checkShadowClean(s);
    CHECK(s.kept > 0);
}

// ---- 条件 3: 旗艦と対象外の艦隊には効かない ----

TEST_HEAVY(residual_does_not_touch_flagship_ordered_or_following_squads) {
    ShadowStats s;
    runShadow(1, 100.0, 100.0, 9000, true, s);  // 3v3。CPU の追従は後半に現れる
    checkShadowClean(s);  // 旗艦への命令は CPU のものだけ（足された命令は対象の分隊の行き先だけ）
    CHECK(s.orderedSeen > 0);
    CHECK(s.followSeen > 0);
}

// ---- 条件 4: 保存と読み込み ----

TEST(residual_save_load_roundtrip_is_exact) {
    std::vector<double> w = randomWeights(residualWeightCount({6, 3}), 42);
    w[0] = 0.1 / 3.0;
    w[1] = -1e-300;
    w[2] = 1e300;
    w[3] = -0.0;
    const Policy p = makeResidualPolicy({6, 3}, w);
    const std::string path = tempFile("roundtrip.bin");
    CHECK(savePolicy(path, p));
    Policy q;
    CHECK(loadPolicy(path, q));
    CHECK(q.layers == p.layers);
    CHECK(q.weights == p.weights);
    CHECK(isResidualPolicy(q));
    const std::vector<char> first = fileBytes(path);
    CHECK(savePolicy(path, q));
    CHECK(fileBytes(path) == first);  // -0.0 の符号まで同じ
    std::remove(path.c_str());
}

TEST(residual_load_accepts_two_or_four_outputs_only) {
    const std::string path = tempFile("layers.bin");
    for (int outputs : {2, 4}) {
        writeLayersFile(path, {kPolicyInput, outputs});
        Policy q;
        CHECK(loadPolicy(path, q));
        CHECK((q.layers == std::vector<int>{kPolicyInput, outputs}));
    }
    for (int outputs : {1, 3, 5}) {
        writeLayersFile(path, {kPolicyInput, outputs});
        const Policy before = makeResidualPolicy({2}, randomWeights(residualWeightCount({2}), 9));
        Policy t = before;
        CHECK(!loadPolicy(path, t));
        CHECK(t.layers == before.layers);
        CHECK(t.weights == before.weights);
    }
    std::remove(path.c_str());
}

// ---- 条件 5: 決定的 ----

TEST_HEAVY(residual_match_with_policy_is_deterministic) {
    const Policy p = makeResidualPolicy({8}, randomWeights(residualWeightCount({8}), 1234));
    const Policy q = makeResidualPolicy({}, randomWeights(residualWeightCount({}), 77));
    const Run base = runResidual(1, nullptr, nullptr, 3000);
    const Run a = runResidual(1, &p, &q, 3000);
    const Run b = runResidual(1, &p, &q, 3000);
    CHECK(a.states == b.states);
    CHECK(sameLog(a.log, b.log));
    CHECK(a.states != base.states);  // 方策が実際に効いている
}

// ---- 条件 6: MatchResult::flagshipShips ----

TEST(residual_flagship_ships_at_start) {
    for (int choice = 0; choice < 2; ++choice) {
        MatchSpec s;
        s.playersChoice = choice;
        s.maxTicks = 0;
        const MatchResult r = runMatch(s);
        const Battle b(toBattleConfig(lv4Setup(choice)));
        int want[2] = {0, 0};
        for (const Fleet& f : b.fleets())
            if (f.index == 1 && f.alive) want[f.team] += f.ships;
        CHECK(want[0] > 0);
        CHECK_EQ(r.flagshipShips[0], want[0]);
        CHECK_EQ(r.flagshipShips[1], want[1]);
    }
}

TEST_HEAVY(residual_flagship_ships_is_sum_of_alive_flagships) {
    int sunk = 0;
    for (int choice = 0; choice < 2; ++choice) {
        MatchSpec s;
        s.playersChoice = choice;
        const MatchResult r = runMatch(s);
        const Replay x = replayMatch(s);
        // 同じ試合を再現できていることを先に確かめる
        CHECK_EQ(r.winner, x.winner);
        CHECK_EQ(r.ticks, x.ticks);
        CHECK_EQ(r.flagshipsAlive[0], x.alive[0]);
        CHECK_EQ(r.flagshipsAlive[1], x.alive[1]);
        CHECK_EQ(r.flagshipShips[0], x.ships[0]);
        CHECK_EQ(r.flagshipShips[1], x.ships[1]);
        sunk += x.sunk;
    }
    CHECK(sunk > 0);  // 沈んだ旗艦（0 と数える）がある場面を通っている
}
