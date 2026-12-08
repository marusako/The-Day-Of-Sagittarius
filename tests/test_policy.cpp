// P2（方策 MLP）の受け入れテスト。仕様は docs/plans/67-deep-learning-ai.md の「P2」。
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ai.h"
#include "core/policy.h"
#include "core/setup.h"
#include "core/sim.h"
#include "sim_test_util.h"
#include "test_main.h"

using namespace tdos;

namespace {

// ---- 試合 ----

struct DestStats {
    int checked = 0;  // 判断のたびの、分隊への最後の Destination の数
    int atFlagship = 0;  // そのうち、自旗艦の位置と一致したもの
};

struct PolicyRun {
    std::vector<std::vector<double>> positions;
    std::vector<AiCommand> log;
    DestStats dest[2];
};

constexpr int kTicks = 9000;  // 300 秒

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

int countKind(const std::vector<AiCommand>& log, int team, AiCommandKind k) {
    int n = 0;
    for (const AiCommand& c : log)
        if (c.team == team && c.kind == k) ++n;
    return n;
}

// 3v3・Lv4 どうし。p0・p1 は team 0・1 につける方策（nullptr なら付けない）。
PolicyRun runPolicy(const Policy* p0, const Policy* p1, int ticks = kTicks) {
    SetupConfig sc;
    sc.playersChoice = 1;
    sc.allyAi = 3;
    sc.enemyAi = 3;
    BattleConfig bc = toBattleConfig(sc);
    Battle b(bc);
    AiRunner runner(sc);
    runner.setAllyLeadCpu(true);
    PolicyRun r;
    runner.setCommandLog(&r.log);
    if (p0) runner.setPolicy(0, p0);
    if (p1) runner.setPolicy(1, p1);
    for (int i = 0; i < ticks && b.winner() == -1; ++i) {
        size_t before = r.log.size();
        runner.update(b);
        // この判断で、分隊ごとの最後の Destination が自旗艦の位置か調べる
        std::vector<int> lastIdx;  // fleetId ごとの最後の Destination の添字
        for (size_t k = before; k < r.log.size(); ++k) {
            if (r.log[k].kind != AiCommandKind::Destination) continue;
            bool found = false;
            for (int& li : lastIdx)
                if (r.log[li].fleetId == r.log[k].fleetId) {
                    li = static_cast<int>(k);
                    found = true;
                }
            if (!found) lastIdx.push_back(static_cast<int>(k));
        }
        for (int li : lastIdx) {
            const AiCommand& c = r.log[li];
            const Fleet* me = nullptr;
            const Fleet* flag = nullptr;
            for (const Fleet& f : b.fleets()) {
                if (f.id == c.fleetId) me = &f;
                if (f.team == c.team && f.player == c.player && f.index == 1) flag = &f;
            }
            if (!me || !flag || me->index == 1 || !flag->alive) continue;
            DestStats& d = r.dest[c.team];
            ++d.checked;
            if (std::fabs(c.x - flag->pos.x) < 1e-6 && std::fabs(c.y - flag->pos.y) < 1e-6) ++d.atFlagship;
        }
        b.tick();
        std::vector<double> row;
        for (const Fleet& f : b.fleets()) {
            row.push_back(f.pos.x);
            row.push_back(f.pos.y);
            row.push_back(f.alive ? 1.0 : 0.0);
        }
        r.positions.push_back(row);
    }
    return r;
}

// ---- 方策 ----

constexpr int kBiasStart = kPolicyInput * kPolicyModes;  // 直結の方策の、出力バイアスの先頭

// 中間層なしで、モード mode のバイアスだけ大きい方策。
Policy biasPolicy(int mode) {
    std::vector<double> w(policyWeightCount({}), 0.0);
    w[kBiasStart + mode] = 10.0;
    return makePolicy({}, w);
}

// 決定的な疑似乱数で重みを作る。
std::vector<double> pseudoWeights(int n, uint32_t seed) {
    std::vector<double> w;
    uint32_t s = seed;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        w.push_back((static_cast<double>(s >> 8) / 16777216.0 - 0.5) * 2.0);
    }
    return w;
}

std::string tempPath(const char* name) {
    return (std::filesystem::temp_directory_path() / (std::string("tdos_policy_test_") + name)).string();
}

std::vector<char> readAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void writeAll(const std::string& path, const std::vector<char>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

bool near(double a, double b) { return std::fabs(a - b) < 1e-12; }

}  // namespace

// ---- 条件 1: 重みが 0 の方策は、方策なしと同じ試合 ----

TEST_HEAVY(policy_zero_weights_match_equals_no_policy) {
    Policy zero = makePolicy({}, std::vector<double>(policyWeightCount({}), 0.0));
    Policy zeroHidden = makePolicy({8}, std::vector<double>(policyWeightCount({8}), 0.0));
    PolicyRun base = runPolicy(nullptr, nullptr);
    PolicyRun a = runPolicy(&zero, &zero);
    PolicyRun b = runPolicy(&zeroHidden, nullptr);
    CHECK(!base.positions.empty());
    CHECK(!base.log.empty());
    CHECK(a.positions == base.positions);
    CHECK(sameLog(a.log, base.log));
    CHECK(b.positions == base.positions);
    CHECK(sameLog(b.log, base.log));
}

// ---- 条件 2: policyForward ----

TEST(policy_constants_and_weight_count) {
    CHECK_EQ(kSquadFeatures, 4);
    CHECK_EQ(kPolicyModes, 4);
    CHECK_EQ(kPolicyInput, kObservationSize + 4);
    CHECK_EQ(kPolicyInput, 125);
    CHECK_EQ(policyWeightCount({}), 125 * 4 + 4);
    CHECK_EQ(policyWeightCount({2}), 125 * 2 + 2 + 2 * 4 + 4);
    CHECK_EQ(policyWeightCount({16, 8}), 125 * 16 + 16 + 16 * 8 + 8 + 8 * 4 + 4);
}

TEST(policy_make_pads_and_truncates_weights) {
    int n = policyWeightCount({2});
    Policy shortP = makePolicy({2}, std::vector<double>{1.0, 2.0, 3.0});
    CHECK_EQ(static_cast<int>(shortP.weights.size()), n);
    CHECK(shortP.weights[0] == 1.0 && shortP.weights[2] == 3.0);
    CHECK(shortP.weights[3] == 0.0 && shortP.weights[n - 1] == 0.0);
    std::vector<double> longW(n + 10, 5.0);
    longW[n - 1] = 7.0;
    Policy longP = makePolicy({2}, longW);
    CHECK_EQ(static_cast<int>(longP.weights.size()), n);
    CHECK(longP.weights[n - 1] == 7.0);
    CHECK((longP.layers == std::vector<int>{kPolicyInput, 2, kPolicyModes}));
    Policy direct = makePolicy({}, {});
    CHECK((direct.layers == std::vector<int>{kPolicyInput, kPolicyModes}));
}

TEST(policy_forward_direct_matches_hand_calculation) {
    std::vector<double> w(policyWeightCount({}), 0.0);
    w[0 * kPolicyInput + 0] = 2.0;  // 出力 0 の行: x0 に 2、x1 に -1
    w[0 * kPolicyInput + 1] = -1.0;
    w[1 * kPolicyInput + 1] = 3.0;  // 出力 1 の行: x1 に 3
    w[kBiasStart + 0] = 0.5;
    w[kBiasStart + 1] = -0.5;
    w[kBiasStart + 3] = 1.0;
    Policy p = makePolicy({}, w);
    std::vector<double> x(kPolicyInput, 0.0);
    x[0] = 1.0;
    x[1] = 2.0;
    std::vector<double> y = policyForward(p, x);
    CHECK_EQ(static_cast<int>(y.size()), kPolicyModes);
    CHECK(near(y[0], 2.0 * 1.0 - 1.0 * 2.0 + 0.5));  // 0.5
    CHECK(near(y[1], 3.0 * 2.0 - 0.5));              // 5.5
    CHECK(near(y[2], 0.0));
    CHECK(near(y[3], 1.0));
    CHECK_EQ(policyMode(p, x), 1);
    CHECK(policyForward(p, x) == y);  // 決定的
}

TEST(policy_forward_one_hidden_layer_matches_hand_calculation) {
    // 中間層 2 つ。W1 は 2×125（行優先）、b1、W2 は 4×2、b2 の順。
    std::vector<double> w(policyWeightCount({2}), 0.0);
    const int w1 = 0, b1 = 2 * kPolicyInput, w2 = b1 + 2, b2 = w2 + 4 * 2;
    w[w1 + 0 * kPolicyInput + 0] = 1.0;   // h0 = tanh(x0 + 0.1)
    w[w1 + 1 * kPolicyInput + 1] = -1.0;  // h1 = tanh(-x1 + 0.2)
    w[b1 + 0] = 0.1;
    w[b1 + 1] = 0.2;
    w[w2 + 0 * 2 + 0] = 1.0;  // y0 = h0 + 2 h1 + 0.3
    w[w2 + 0 * 2 + 1] = 2.0;
    w[w2 + 1 * 2 + 0] = -1.0;  // y1 = -h0 + 0.5 h1
    w[w2 + 1 * 2 + 1] = 0.5;
    w[w2 + 3 * 2 + 1] = 4.0;  // y3 = 4 h1 - 0.7
    w[b2 + 0] = 0.3;
    w[b2 + 3] = -0.7;
    Policy p = makePolicy({2}, w);
    std::vector<double> x(kPolicyInput, 0.0);
    x[0] = 0.5;
    x[1] = 0.25;
    double h0 = std::tanh(0.5 + 0.1), h1 = std::tanh(-0.25 + 0.2);
    std::vector<double> y = policyForward(p, x);
    CHECK_EQ(static_cast<int>(y.size()), kPolicyModes);
    CHECK(near(y[0], h0 + 2.0 * h1 + 0.3));
    CHECK(near(y[1], -h0 + 0.5 * h1));
    CHECK(near(y[2], 0.0));
    CHECK(near(y[3], 4.0 * h1 - 0.7));
    CHECK(policyForward(p, x) == y);
    // 出力は線形（tanh をかけない）: 大きな入力でも 1 を超えうる
    x[0] = 100.0;
    x[1] = -100.0;  // h0 = h1 = 1 なので y0 = 1 + 2 + 0.3
    CHECK(policyForward(p, x)[0] > 1.5);
}

TEST(policy_forward_pads_or_cuts_input_length) {
    Policy p = makePolicy({4}, pseudoWeights(policyWeightCount({4}), 7));
    std::vector<double> full(kPolicyInput, 0.0);
    full[0] = 0.3;
    full[1] = -0.6;
    std::vector<double> shortIn = {0.3, -0.6};
    CHECK(policyForward(p, shortIn) == policyForward(p, full));
    std::vector<double> longIn = full;
    longIn.push_back(9.0);
    longIn.push_back(-9.0);
    CHECK(policyForward(p, longIn) == policyForward(p, full));
}

TEST(policy_mode_is_argmax_with_ties_to_smaller_index) {
    std::vector<double> x(kPolicyInput, 0.0);
    for (int m = 0; m < kPolicyModes; ++m) CHECK_EQ(policyMode(biasPolicy(m), x), m);
    Policy zero = makePolicy({}, {});
    CHECK_EQ(policyMode(zero, x), 0);  // 全部同点
    std::vector<double> w(policyWeightCount({}), 0.0);
    w[kBiasStart + 1] = 2.0;
    w[kBiasStart + 2] = 2.0;  // 1 と 2 が同点で最大
    CHECK_EQ(policyMode(makePolicy({}, w), x), 1);
}

// ---- 条件 3: 保存と読み込み ----

TEST(policy_save_load_roundtrip_is_exact) {
    std::vector<double> w = pseudoWeights(policyWeightCount({6, 3}), 42);
    w[0] = 0.1 / 3.0;
    w[1] = -1e-300;
    w[2] = 1e300;
    w[3] = -0.0;
    Policy p = makePolicy({6, 3}, w);
    std::string path = tempPath("roundtrip.bin");
    CHECK(savePolicy(path, p));
    Policy q;
    CHECK(loadPolicy(path, q));
    CHECK(q.layers == p.layers);
    CHECK_EQ(q.weights.size(), p.weights.size());
    CHECK(q.weights == p.weights);
    std::vector<char> bytes = readAll(path);
    CHECK(bytes.size() > 4);
    CHECK(bytes[0] == 'T' && bytes[1] == 'D' && bytes[2] == 'P' && bytes[3] == 'L');
    std::remove(path.c_str());
}

TEST(policy_load_rejects_broken_files_and_keeps_argument) {
    Policy good = makePolicy({4}, pseudoWeights(policyWeightCount({4}), 3));
    std::string goodPath = tempPath("good.bin");
    CHECK(savePolicy(goodPath, good));
    std::vector<char> bytes = readAll(goodPath);
    CHECK(bytes.size() > 20);

    Policy keep = makePolicy({2}, pseudoWeights(policyWeightCount({2}), 9));
    const Policy before = keep;
    auto expectRejected = [&](const std::vector<char>& data) {
        std::string path = tempPath("broken.bin");
        writeAll(path, data);
        Policy t = before;
        CHECK(!loadPolicy(path, t));
        CHECK(t.layers == before.layers);
        CHECK(t.weights == before.weights);
        std::remove(path.c_str());
    };
    expectRejected({});                                                         // 空
    expectRejected(std::vector<char>(bytes.begin(), bytes.begin() + 3));       // 印の途中
    expectRejected(std::vector<char>(bytes.begin(), bytes.begin() + 20));      // 重みが足りない
    expectRejected(std::vector<char>(bytes.begin(), bytes.end() - 1));         // 1 バイト足りない
    std::vector<char> badMagic = bytes;
    badMagic[0] = 'X';
    expectRejected(badMagic);  // 印が違う

    // 層が合わない（入力の大きさが kPolicyInput でない）。ヘッダは 32 ビット整数のリトルエンディアンと仮定。
    std::vector<char> mism = {'T', 'D', 'P', 'L'};
    auto put32 = [&](int32_t v) {
        for (int i = 0; i < 4; ++i) mism.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
    };
    put32(2);
    put32(5);
    put32(kPolicyModes);
    for (int i = 0; i < 5 * kPolicyModes + kPolicyModes; ++i)
        for (int k = 0; k < 8; ++k) mism.push_back(0);
    expectRejected(mism);

    // 存在しないファイル
    Policy t = before;
    CHECK(!loadPolicy(tempPath("does_not_exist.bin"), t));
    CHECK(t.weights == before.weights);
    std::remove(goodPath.c_str());
}

// ---- 条件 4: モードを固定した方策で命令が変わる ----

TEST_HEAVY(policy_mode1_increases_follow_commands) {
    Policy p = biasPolicy(1);
    PolicyRun base = runPolicy(nullptr, nullptr);
    PolicyRun r = runPolicy(&p, nullptr);
    int baseFollow = countKind(base.log, 0, AiCommandKind::Follow);
    int follow = countKind(r.log, 0, AiCommandKind::Follow);
    if (follow <= baseFollow) std::cerr << "  Follow: 方策なし " << baseFollow << " / モード 1 " << follow << "\n";
    CHECK(follow > baseFollow);
    // 方策をつけていない team 1 は、team 0 の方策の影響で動きは変わっても、Follow を勝手に増やす仕組みは持たない
    CHECK(r.log.size() > 0);
}

TEST_HEAVY(policy_mode3_sends_squads_to_own_flagship_position) {
    Policy p = biasPolicy(3);
    PolicyRun r = runPolicy(&p, nullptr);
    if (r.dest[0].checked == 0 || r.dest[0].atFlagship != r.dest[0].checked)
        std::cerr << "  team 0 の分隊の行き先: 自旗艦と一致 " << r.dest[0].atFlagship << " / " << r.dest[0].checked << "\n";
    CHECK(r.dest[0].checked > 0);
    CHECK_EQ(r.dest[0].atFlagship, r.dest[0].checked);
    // 方策をつけていない team 1 は、同じ仕組みで旗艦へ戻されてはいない
    CHECK(r.dest[1].checked > 0);
    CHECK(r.dest[1].atFlagship < r.dest[1].checked);
}

// ---- 条件 5: 決定的 ----

TEST_HEAVY(policy_match_with_policy_is_deterministic) {
    Policy p = makePolicy({8}, pseudoWeights(policyWeightCount({8}), 1234));
    PolicyRun a = runPolicy(&p, nullptr);
    PolicyRun b = runPolicy(&p, nullptr);
    CHECK(!a.positions.empty());
    CHECK(a.positions == b.positions);
    CHECK(sameLog(a.log, b.log));
    Policy q = biasPolicy(2);
    PolicyRun c = runPolicy(&q, &p);
    PolicyRun d = runPolicy(&q, &p);
    CHECK(c.positions == d.positions);
    CHECK(sameLog(c.log, d.log));
}
