// A small position estimate from one hand and the public table.
#include "weights.hpp"
#include "estimate.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace gd {
Features observe(const Table& t, const Hand& h, int me) {
    Features x{};
    int j = 0;
    for (int d = 0; d < 4; ++d) {
        const int p = (me + d) % 4;
        x[j++] = t.left[p] / 27.f;
        x[j++] = 1.f / (1 + t.left[p]);
        x[j++] = (t.leader == p);
        x[j++] = (t.turn == p);
        x[j++] = (t.order[0] == p);
        x[j++] = (t.order[1] == p);
    }
    x[24] = t.top.strength(t.level) / (t.top.bomb() ? 800.f : 17.f);
    x[25] = t.top.kind == Pass;
    x[26] = t.top.kind == Single;
    x[27] = t.top.kind == Pair;
    x[28] = t.top.bomb();
    x[29] = t.top.n / 6.f;
    x[30] = t.passes / 2.f;
    x[31] = t.shown.n / 108.f;

    const int nw = h.count[wild(t.level)];
    int groups = 0, pairs = 0, triples = 0;
    int longest = 0, run = 0, highest = 0, lowest = 17;
    for (int r = 1; r <= 16; ++r) {
        int rank = wrapAce(r);
        int n = h.rank[rank] - (rank == t.level ? nw : 0);
        if (r <= 14) {
            run = n ? run + 1 : 0;
            longest = std::max(longest, run);
        }
        if (r == 1 || !n) continue;
        const int p = power(r, t.level);
        lowest = std::min(lowest, p);
        highest = std::max(highest, p);
        ++groups;
        pairs += n == 2;
        triples += n == 3;

        const int bucket = (std::min(n, 4) - 1) * 3 + (p >= 13 ? 2 : p >= 9);
        x[32 + bucket] += 0.4f;
    }
    x[44] = nw / 2.f;
    x[45] = longest / 8.f;
    x[46] = highest / 17.f;
    x[47] = lowest / 17.f;
    x[48] = (groups - std::min(pairs, triples)) / 10.f;
    x[49] = (h.rank[15] + h.rank[16]) / 3.f;
    x[50] = (4 - t.shown.rank[15] - t.shown.rank[16] - h.rank[15] - h.rank[16]) / 4.f;
    x[51] = (2 - t.shown.count[wild(t.level)] - nw) / 2.f;
    return x;
}

float Model::forward(const Features& x, Layer& z) const {
    z = bias;
    for (int i = 0; i < Inputs; ++i) {
        if (x[i] == 0) continue;
        for (int k = 0; k < Hidden; ++k) z[k] += x[i] * w[i][k];
    }
    float y = intercept;
    for (int k = 0; k < Hidden; ++k) y += head[k] * std::max(0.f, z[k]);
    return y;
}

float Model::value(const Table& t, const Hand& h, int seat) const {
    if (t.resolved()) return float(t.score(seat));
    Layer z;
    return 3 * std::clamp(forward(observe(t, h, seat), z), -1.f, 1.f);
}

Model Model::load(const std::string& path) {
    Model m;
    LocalWeights f(path);
    std::string id;
    int in, hidden;
    if (!(f >> id >> in >> hidden) || id != "GDV1" || in != Inputs || hidden != Hidden)
        throw std::runtime_error("missing or incompatible model: " + path);
    auto read = [&](float& v) {
        if (!(f >> v) || !std::isfinite(v)) throw std::runtime_error("bad model weights");
    };
    for (auto& row : m.w) for (float& v : row) read(v);
    for (auto& v : m.bias) read(v);
    for (auto& v : m.head) read(v);
    read(m.intercept);
    return m;
}

namespace {
}
}
