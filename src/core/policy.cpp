#include "core/policy.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace tdos {

namespace {

constexpr char kMagic[4] = {'T', 'D', 'P', 'L'};
constexpr int32_t kMaxLayers = 16;
constexpr int32_t kMaxLayerSize = 1 << 16;

std::vector<int> fullLayers(const std::vector<int>& hidden, int outputs) {
    std::vector<int> l{kPolicyInput};
    l.insert(l.end(), hidden.begin(), hidden.end());
    l.push_back(outputs);
    return l;
}

int countFor(const std::vector<int>& layers) {
    int n = 0;
    for (size_t i = 1; i < layers.size(); ++i) n += layers[i] * layers[i - 1] + layers[i];
    return n;
}

void put32(std::string& out, int32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((static_cast<uint32_t>(v) >> (8 * i)) & 0xff));
}

int32_t get32(const unsigned char* p) {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
    return static_cast<int32_t>(v);
}

Policy makeWithOutputs(const std::vector<int>& hidden, int outputs, const std::vector<double>& weights) {
    Policy p;
    p.layers = fullLayers(hidden, outputs);
    p.weights.assign(static_cast<size_t>(countFor(p.layers)), 0.0);
    for (size_t i = 0; i < p.weights.size() && i < weights.size(); ++i) p.weights[i] = weights[i];
    return p;
}

}  // namespace

int policyWeightCount(const std::vector<int>& hidden) { return countFor(fullLayers(hidden, kPolicyModes)); }

Policy makePolicy(const std::vector<int>& hidden, const std::vector<double>& weights) {
    return makeWithOutputs(hidden, kPolicyModes, weights);
}

int residualWeightCount(const std::vector<int>& hidden) { return countFor(fullLayers(hidden, kResidualOutputs)); }

Policy makeResidualPolicy(const std::vector<int>& hidden, const std::vector<double>& weights) {
    return makeWithOutputs(hidden, kResidualOutputs, weights);
}

bool isResidualPolicy(const Policy& p) { return !p.layers.empty() && p.layers.back() == kResidualOutputs; }

std::vector<double> policyForward(const Policy& p, const std::vector<double>& input) {
    std::vector<double> x(input);
    x.resize(static_cast<size_t>(p.layers.front()), 0.0);
    size_t off = 0;
    for (size_t l = 1; l < p.layers.size(); ++l) {
        const size_t in = static_cast<size_t>(p.layers[l - 1]), out = static_cast<size_t>(p.layers[l]);
        std::vector<double> y(out);
        for (size_t o = 0; o < out; ++o) {
            double s = p.weights[off + out * in + o];
            for (size_t i = 0; i < in; ++i) s += p.weights[off + o * in + i] * x[i];
            y[o] = l + 1 < p.layers.size() ? std::tanh(s) : s;
        }
        off += out * in + out;
        x = std::move(y);
    }
    return x;
}

int policyMode(const Policy& p, const std::vector<double>& input) {
    const std::vector<double> y = policyForward(p, input);
    int best = 0;
    for (size_t i = 1; i < y.size(); ++i)
        if (y[i] > y[static_cast<size_t>(best)]) best = static_cast<int>(i);
    return best;
}

bool savePolicy(const std::string& path, const Policy& p) {
    std::string out(kMagic, 4);
    put32(out, static_cast<int32_t>(p.layers.size()));
    for (int l : p.layers) put32(out, l);
    for (double w : p.weights) {
        uint64_t u;
        std::memcpy(&u, &w, 8);
        for (int i = 0; i < 8; ++i) out.push_back(static_cast<char>((u >> (8 * i)) & 0xff));
    }
    std::ofstream f(path, std::ios::binary);
    f.write(out.data(), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(f);
}

bool loadPolicy(const std::string& path, Policy& p) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    const std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const unsigned char* d = reinterpret_cast<const unsigned char*>(data.data());
    if (data.size() < 8 || std::memcmp(data.data(), kMagic, 4) != 0) return false;
    const int32_t n = get32(d + 4);
    if (n < 2 || n > kMaxLayers || data.size() < 8 + 4 * static_cast<size_t>(n)) return false;
    Policy q;
    for (int i = 0; i < n; ++i) {
        const int32_t s = get32(d + 8 + 4 * i);
        if (s < 1 || s > kMaxLayerSize) return false;
        q.layers.push_back(s);
    }
    if (q.layers.front() != kPolicyInput || (q.layers.back() != kPolicyModes && !isResidualPolicy(q))) return false;
    const size_t count = static_cast<size_t>(countFor(q.layers));
    const size_t start = 8 + 4 * static_cast<size_t>(n);
    if (data.size() != start + 8 * count) return false;
    q.weights.resize(count);
    for (size_t i = 0; i < count; ++i) {
        uint64_t u = 0;
        for (int k = 0; k < 8; ++k) u |= static_cast<uint64_t>(d[start + 8 * i + static_cast<size_t>(k)]) << (8 * k);
        std::memcpy(&q.weights[i], &u, 8);
    }
    p = std::move(q);
    return true;
}

}  // namespace tdos
