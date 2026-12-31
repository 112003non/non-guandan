// Simple move preferences and random deals consistent with a player's view.
#include "basics.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gd {
uint64_t viewSeed(const Table& t, const Hand& h) {
    uint64_t v = t.level * 5000 + t.ply * 4 + t.turn;
    for (int c = 0; c < 54; ++c)
        v = (v ^ (3 * t.shown.count[c] + h.count[c])) * 1099511628211ULL;
    return v;
}

struct Context {
    const Table& t;
    const Hand& h;
    const int mate, after, threat, wc, nw;
    const bool lead, ally;
    uint64_t protectedFaces = 0;

    Context(const Table& table, const Hand& own, const Moves& moves)
        : t(table), h(own), mate(partner(t.turn)), after(t.next(t.turn)),
          threat(std::min(t.left[t.turn ^ 1] ? t.left[t.turn ^ 1] : 99,
                          t.left[t.turn ^ 3] ? t.left[t.turn ^ 3] : 99)),
          wc(wild(t.level)), nw(h.count[wc]), lead(t.leader < 0), ally(t.leader == mate) {
        for (const auto& m : moves) if (m.kind == Flush)
            for (int i = 0; i < 5; ++i) protectedFaces |= uint64_t(1) << m.cards[i];
    }

    float prior(const Move& m) const {
        if (m.n == h.n) return 100.f;
        if (!m.n) {
            if (ally) return t.left[mate] <= 5 ? 6.f : 3.4f;
            return (threat <= 2 || (t.leader >= 0 && !t.left[t.leader])) ? -2.5f : 0.f;
        }
        const int remain = h.n - m.n;
        const int p = m.kind >= Straight && m.kind != Bomb ? m.key : power(m.key, t.level);
        const bool pressure = threat <= 3;
        const bool lastSet = remain <= 6 && h.n <= 12 && [&] {
            if (remain == 1) return true;
            Hand rest = h;
            rest.apply(m);
            return !declarations(rest, t.level).empty();
        }();
        float v = lead ? 0.f : 1.4f;
        v += 0.48f * m.n;
        v -= 0.058f * p + 0.15f * std::max(0, p - 11);
        if (m.kind == FullHouse) v -= 0.07f * power(m.aux, t.level);
        if (m.bomb()) {
            v -= 4.7f + 0.002f * m.strength(t.level);
            if (pressure) v += 2.f;
            if (!lead && !ally && !t.left[t.leader]) v += 1.5f;
            if (lastSet) v += 5.4f;
        }
        if (lastSet) v += 2.4f;
        if (ally && !lastSet) v -= 1.7f;
        if (ally && t.left[mate] == 0) v -= 4.f;

        int used[17]{}, w = 0;
        for (int i = 0; i < m.n; ++i) {
            const int c = m.cards[i];
            if (c == wc) { ++w; continue; }
            ++used[rankOf(c)];
            if (!m.bomb() && h.count[c] == 1 && ((protectedFaces >> c) & 1)) v -= 1.2f;
        }
        v -= w * (m.bomb() ? 0.5f : pressure || lastSet ? 0.8f : 2.25f);
        for (int r = 2; r <= 16; ++r) if (used[r]) {
            int n = h.rank[r] - (r == t.level ? nw : 0);
            if (n >= 4 && n - used[r] < 4 && !m.bomb()) v -= 4.7f;
            else if (n > used[r] && n - used[r] < 4) v -= n == 3 ? 1.15f : 0.92f;
            if (n == 1 && power(r, t.level) < 12) v += 0.4f;
        }
        if (after != mate && t.left[after] == m.n && !m.bomb()) {
            v -= p < 12 ? 2.8f : 0.6f;
            v += 0.13f * p;
        }
        if (lead && t.left[mate] == m.n && t.left[mate] <= 3 && p < 10) v += 2.5f;
        return v;
    }
};

float movePrior(const Table& t, const Hand& h, const Moves& moves, const Move& m) {
    return Context(t,h,moves).prior(m);
}

Move quick(const Table& t, const Hand& h, const Moves& moves) {
    if (moves.size() == 1) return moves.front();
    Context ctx(t, h, moves);
    float high = -1e6f;
    Move best;
    for (const auto& m : moves) {
        float score = ctx.prior(m);
        if (score > high) { best = m; high = score; }
        if (score == 100.f) break;
    }
    return best;
}

std::vector<Choice> shortlist(const Table& t, const Hand& h, const Moves& moves, int width) {
    std::vector<Choice> pool;
    Context ctx(t, h, moves);
    pool.reserve(moves.size());
    for (const Move& m : moves) {
        if (m.n == h.n || moves.size() == 1) return {{m}};
        pool.push_back({m, ctx.prior(m)});
    }
    std::stable_sort(pool.begin(), pool.end(), [](const Choice& a, const Choice& b) {
        return a.prior > b.prior;
    });
    std::vector<Choice> keep;

    auto add = [&](const Choice& c) {
        if (int(keep.size()) == width) return;
        for (const auto& a : keep)
            if (a.move.kind == c.move.kind && a.move.key == c.move.key && a.move.n == c.move.n)
                return;
        keep.push_back(c);
    };
    add(pool[0]);
    for (const auto& c : pool) if (!c.move.n) add(c);
    for (const auto& c : pool) if (c.move.bomb()) { add(c); break; }
    for (const auto& c : pool) add(c);
    return keep;
}

Game sampleDeal(const Table& t, const Hand& own, Random& rng) {
    if (t.turn < 0 || t.turn > 4 || own.n != (t.turn==4 ? 0 : t.left[t.turn]))
        throw std::invalid_argument("wrong hand size");
    int pool[108], n = 0;
    for (int c = 0; c < 54; ++c) {
        const int left = 2 - t.shown.count[c] - own.count[c];
        if (left < 0) throw std::invalid_argument("too many copies");
        for (int j = 0; j < left; ++j) pool[n++] = c;
    }
    rng.shuffle(pool, n);
    Game g;
    g.table = t;
    if (t.turn!=4) g.hands[t.turn] = own;
    if (t.tribute) {
        std::array<int,4> seats{0,1,2,3};
        for (int p:seats) if (t.received[p]>=0) {
            int c=t.received[p];
            if (p==t.turn) {
                if (!own.count[c]) throw std::invalid_argument("missing received card");
                continue;
            }
            auto it=std::find(pool,pool+n,c);
            if (it==pool+n || !t.left[p]) throw std::invalid_argument("inconsistent tribute");
            *it=pool[--n];
            g.hands[p].add(c);
        }
        std::sort(seats.begin(),seats.end(),[&](int a,int b) {return t.ceiling[a]<t.ceiling[b];});
        for (int p:seats) if (p!=t.turn) {
            int kept=0;
            for (int j=0;j<n;++j) {
                const int c=pool[j];
                if (g.hands[p].n<t.left[p] &&
                    (c==wild(t.level) || power(rankOf(c),t.level)<=t.ceiling[p]))
                    g.hands[p].add(c);
                else pool[kept++]=c;
            }
            n=kept;
            if (g.hands[p].n!=t.left[p]) throw std::invalid_argument("inconsistent tribute limits");
        }
        if (n) throw std::invalid_argument("inconsistent exchange sizes");
        return g;
    }
    for (int p = 0; p < 4; ++p) if (p != t.turn) {
        if (t.left[p] > n) throw std::invalid_argument("inconsistent hand sizes");
        for (int j = 0; j < t.left[p]; ++j) g.hands[p].add(pool[--n]);
    }
    if (n != 0) throw std::invalid_argument("missing cards");
    return g;
}
}
