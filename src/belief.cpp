// Evidence about hidden hands from plays and passes.
#include "belief.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gd {
namespace {
int natural(const Hand& h, int r, int level) {
    return h.rank[r] - (r == level ? h.count[wild(level)] : 0);
}

struct Alternatives {
    bool intact = false, split = false, cheap = false, premium = false;
    bool withWild = false, bomb = false, canFinish = false;
};
Alternatives alternatives(const Hand& h, int level, const Move& top, int ceiling) {
    Alternatives a;
    const int w = h.count[wild(level)];
    const int low = top.strength(level);
    const int n = top.kind == Pair ? 2 : top.kind == Single ? 1 : 3;
    const bool simple = top.kind <= FullHouse;
    for (int r = 2; r <= 16; ++r) {
        const int k = natural(h, r, level), p = power(r, level);
        if (r <= 14 && k + w >= 4 && (!top.bomb() || (k+w)*100+p > low))
            a.bomb = true;
        if (!simple || p <= low || p >= ceiling || (r > 14 && n > 2)) continue;
        if (k >= n) {
            a.split |= k > n;
            a.intact |= k == n;
            a.cheap |= k == n && p <= 13;
            a.premium |= p >= 14;
        } else if (r <= 14 && k+w >= n && (r == level || (k && n > 1)))
            a.withWild = true;
    }
    if (top.kind >= Straight && top.kind <= Triples && h.n >= top.n) {
        int size = top.kind == Straight ? 1 : top.kind == Pairs ? 2 : 3;
        for (int hi = top.key+1; hi <= 14 && hi < ceiling; ++hi) {
            int missing = 0;
            for (int j = 0; j < top.n/size; ++j)
                missing += std::max(0, size-natural(h,wrapAce(hi-j),level));
            if (!missing) a.intact = true;
            else if (missing <= w) a.withWild = true;
        }
    }
    if (h.n == top.n && h.n <= 3) a.canFinish = a.intact || a.withWild;
    return a;
}

void passEvidence(Evidence& x, const Event& e, const Hand& before, int level) {
    const bool ally = e.leader == partner(e.seat);
    const auto a = alternatives(before,level,e.target,2000);
    const int base = ally ? 8 : 0;
    x[base] += a.intact;
    x[base+1] += a.cheap;
    x[base+2] += !a.intact && a.split;
    x[base+3] += a.premium;
    x[base+4] += a.withWild;
    x[base+5] += a.bomb;
    x[base+6] += a.canFinish;
    x[base+7] += a.intact && e.closing;
    if (!ally) {
        x[16] += e.leaderOut && a.bomb;
        x[17] += before.n <= 6 && a.intact;
        x[18] += e.target.kind == Single && a.intact;
        x[19] += e.target.kind == Pair && a.intact;
        x[20] += before.n <= 5 && a.bomb;
        x[21] += e.leaderOut && a.intact;
    }
}

void playEvidence(Evidence& x, const Event& e, const Hand& after, int level) {
    const Move& m = e.played;
    const bool lead = e.leader == -1;
    const int w = wild(level);
    const int index = lead ? 22 : 28;
    const int rest = natural(after,m.key,level);
    if (m.kind <= FullHouse) {
        x[index] += m.kind == Single && rest > 0;
        x[index+1] += m.kind == Pair && rest > 0;
        x[index+2] += m.kind >= Triple && rest > 0;
        x[index+3] += m.kind == FullHouse && natural(after,m.aux,level) > 0;
        x[index+4] += rest > 0 && m.count(w) > 0;
        x[index+5] += rest >= 2;
    }
    if (m.kind == Straight || m.kind == Pairs || m.kind == Triples) {
        for (int i=0; i<m.n; ++i)
            if (m.cards[i] != w && natural(after,rankOf(m.cards[i]),level)) x[34] += .25f;
    }
    if (!m.bomb() && m.kind <= FullHouse) {
        const Move low = lead ? Move{m.kind,0} : e.target;
        const auto a = alternatives(after, level, low, m.strength(level));
        x[35 + 2*lead] += a.intact;
        x[36 + 2*lead] += a.cheap;
        x[39] += !lead && a.split;
    }
    if (m.bomb() && !lead) {
        const auto a = alternatives(after, level, e.target, 2000);
        x[40] += a.intact;
        x[41] += a.bomb;
    }
    x[42] += m.count(w) && after.count[w];
    if (after.n >= 2 && after.n <= 3) {
        bool runOut = false;
        for (int r=2; r<=16; ++r)
            runOut |= natural(after,r,level) + (r <= 14 ? after.count[w] : 0) == after.n;
        x[43] += runOut;
        x[44] += runOut && m.bomb();
    }
}
}

Evidence evidence(const Table& t, const History& history, Allocation hands, Signal signal) {
    Evidence x{};
    bool played[4]{};

    for (auto it = history.rbegin(); it != history.rend(); ++it) {
        const Event& e = *it;
        if (e.seat == t.turn || !t.left[e.seat]) continue;
        Hand& h = hands[e.seat];
        if (e.played.n) {
            played[e.seat] = true;
            if (signal != Signal::Passes) playEvidence(x, e, h, t.level);
            h.apply(e.played,1);
        } else if (signal != Signal::Plays) {
            passEvidence(x, e, h, t.level);
        }
    }

    if (signal != Signal::Passes && !history.empty()) {
        for (int p=0; p<4; ++p) if (played[p]) {
            for (int r=2; r<=14; ++r) {
                const int n = natural(hands[p],r,t.level);
                x[45] += n >= 4;
                x[46] += n == 3;
            }
            x[47] += hands[p].count[wild(t.level)] == 2;
        }
    }
    return x;
}

Particles infer(const Table& t, const Hand& own, const History& history,
                const Evidence& weights, int count, Random& rng, Signal signal) {
    if (count <= 0 || int(history.size()) != t.ply)
        throw std::invalid_argument("missing history or no particles");
    Particles result;
    result.hands.reserve(count);
    result.prob.reserve(count);
    for (int i=0; i<count; ++i) {
        result.hands.push_back(sampleDeal(t,own,rng).hands);
        result.prob.push_back(dot(weights,evidence(t,history,result.hands.back(),signal)));
    }

    const double peak = *std::max_element(result.prob.begin(), result.prob.end());
    double sum = 0;
    for (double& w : result.prob) sum += w = std::exp(.80 * (w-peak));
    for (double& w : result.prob) w = .10/count + .90*w/sum;
    return result;
}

std::vector<int> Particles::draw(int n, Random& rng) const {
    if (n <= 0 || n > int(prob.size())) throw std::invalid_argument("bad draw size");

    std::vector<double> take(prob);
    double remaining = n, mass = 1;
    for (;;) {
        bool capped = false;
        for (size_t i=0; i<take.size(); ++i) {
            if (take[i] < 0 || prob[i]*remaining <= mass) continue;
            take[i] = -1;
            mass -= prob[i];
            --remaining;
            capped = true;
        }
        if (!capped || remaining==0) break;
    }
    std::vector<int> ids;
    double next = rng.unit(), cdf = 0;
    for (size_t i=0; i<take.size(); ++i) {
        cdf += take[i]<0 ? 1 : take[i]*remaining/mass;
        if (next < cdf || int(take.size()-i) == n-int(ids.size())) {
            ids.push_back(int(i));
            next += 1;
        }
    }
    return ids;
}
}
