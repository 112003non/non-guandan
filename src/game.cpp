// Rules: comparing plays, turn order, finishing order and move generation.
#include "game.hpp"
#include <algorithm>
#include <stdexcept>

namespace gd {
int Move::strength(int level) const {
    if (kind == Rocket) return 1100;
    if (kind == Flush) return 550 + key;
    if (kind == Bomb) return n * 100 + power(key, level);
    return kind >= Straight ? key : power(key, level);
}

int Move::count(int card) const {
    return int(std::count(cards.begin(), cards.begin() + n, card));
}

bool Move::same(const Move& b) const {
    if (kind != b.kind || key != b.key || aux != b.aux || n != b.n) return false;
    return std::is_permutation(cards.begin(), cards.begin() + n, b.cards.begin());
}

bool beats(const Move& a, const Move& b, int level) {
    if (a.kind == Pass) return false;
    if (b.kind == Pass) return true;
    return (a.kind == b.kind || a.bomb()) && a.strength(level) > b.strength(level);
}

bool Hand::contains(const Hand& subset) const {
    for (int c = 0; c < 54; ++c)
        if (count[c] < subset.count[c]) return false;
    return true;
}

int Table::score(int seat) const {
    if (!resolved()) throw std::logic_error("unresolved hand");
    const int mate = partner(order[0]);
    const int gain = order[1] == mate ? 3 : order[2] == mate ? 2 : 1;
    return ((order[0] ^ seat) & 1) ? -gain : gain;
}

int Table::next(int seat) const {
    do { seat = (seat + 1) % 4; } while (!left[seat]);
    return seat;
}

void Table::apply(const Move& m) {
    ++ply;
    if (m.kind != Pass) {
        if (tribute && received[turn]>=0 && m.count(received[turn])) received[turn]=-1;
        shown.apply(m, 1);
        leader = turn;
        top = m;
        passes = 0;
        left[turn] -= m.n;
        if (left[turn] == 0) {
            order[finished++] = turn;
            if (done()) {
                order[3] = next(turn);
                turn = -1;
                return;
            }
        }
    } else if (++passes == 4 - finished - int(left[leader] > 0)) {
        turn = leader;
        if (!left[turn]) turn = left[partner(turn)] ? partner(turn) : next(turn);
        leader = -1;
        passes = 0;
        top = {};
        ++trick;
        return;
    }
    turn = next(turn);
}

Game deal(uint64_t seed, int level, int first) {
    if (level < 2 || level > 14 || first < 0 || first >= 4)
        throw std::invalid_argument("bad level or first player");
    Random rng{seed};
    int deck[108];
    for (int i = 0; i < 108; ++i) deck[i] = i % 54;
    rng.shuffle(deck, 108);
    Game g;
    g.table.level = level;
    g.table.turn = first;
    for (int i = 0; i < 108; ++i) g.hands[i % 4].add(deck[i]);
    return g;
}

namespace {
struct Generator {
    const Hand& h;
    const int level, wc, nw;
    const Move& top;
    std::array<std::array<uint8_t, 8>, 17> byRank{};
    int size[17]{};
    Moves out;

    Generator(const Hand& hand, int l, const Move& t)
        : h(hand), level(l), wc(wild(l)), nw(h.count[wc]), top(t) {
        out.reserve(top.kind == Pass ? 96 : 16);
        for (int c = 0; c < 54; ++c) {
            if (c == wc) continue;
            int r = rankOf(c);
            for (int k = 0; k < h.count[c]; ++k) byRank[r][size[r]++] = c;
        }
        if (h.n >= 5) protectSuits();
    }

    void protectSuits() {
        int cost[54]{};
        for (int suit = 0; suit < 4; ++suit) {
            for (int high = 5; high <= 14; ++high) {
                int cards[5], missing = 0;
                for (int j = 0; j < 5; ++j) {
                    int c = face(wrapAce(high - j), suit);
                    cards[j] = c;
                    missing += (c == wc || !h.count[c]);
                    if (missing > nw) break;
                }
                if (missing <= nw)
                    for (int c : cards) cost[c] += 3 - missing;
            }
        }
        for (int r = 2; r <= 14; ++r) {
            auto& row = byRank[r];

            int price[8]{};
            for (int i = 0; i < size[r]; ++i)
                if (i + 1 == size[r] || row[i + 1] != row[i]) price[i] = cost[row[i]];
            for (int i = 1; i < size[r]; ++i)
                for (int j = i; j > 0 && price[j] < price[j-1]; --j) {
                    std::swap(price[j], price[j-1]);
                    std::swap(row[j], row[j-1]);
                }
        }
    }

    bool want(Kind k) const { return top.kind == Pass || top.kind == k; }
    void emit(const Move& m) {
        if (beats(m, top, level)) out.push_back(m);
    }

    void fill(Move& m, const int* ranks, const int* sizes, int groups, int remaining) {
        if (groups == 0) {
            if (m.kind == Straight && remaining == nw) {
                int suit = m.cards[0] % 4;
                bool suited = true;
                for (int i = 1; i < 5; ++i) suited &= m.cards[i] % 4 == suit;
                if (suited) {
                    for (int i = 0; i < 5; ++i) {
                        int r = rankOf(m.cards[i]);
                        for (int j = 1; j < size[r]; ++j) {
                            if (byRank[r][j] % 4 == suit) continue;
                            Move alt = m;
                            alt.cards[i] = byRank[r][j];
                            emit(alt);
                            return;
                        }
                    }
                    return;
                }
            }
            emit(m);
            return;
        }
        const int r = ranks[0], need = sizes[0];
        const int minWild = std::max(0, need - size[r]);
        const int maxWild = r > 14 ? 0 : std::min(need, remaining);
        const int start = m.n;
        for (int w = minWild; w <= maxWild; ++w) {
            if ((m.kind == Single || m.kind == Pair) && w == need && r != level) continue;
            for (int i = 0; i < need - w; ++i) m.cards[m.n++] = byRank[r][i];
            for (int i = 0; i < w; ++i) m.cards[m.n++] = wc;
            fill(m, ranks + 1, sizes + 1, groups - 1, remaining - w);
            m.n = start;
        }
    }

    void group(Kind k, int r, int n) {
        Move m{k, r};
        fill(m, &r, &n, 1, nw);
    }

    void runs(Kind k, int groups, int copies) {
        if (!want(k) || h.n < groups * copies) return;
        for (int high = groups; high <= 14; ++high) {
            int ranks[5], sizes[5], missing = 0;
            for (int i = 0; i < groups; ++i) {
                ranks[i] = wrapAce(high - i);
                sizes[i] = copies;
                missing += std::max(0, copies - size[ranks[i]]);
            }
            if (missing <= nw) {
                Move m{k, high};
                fill(m, ranks, sizes, groups, nw);
            }
        }
    }

    void flushes(Move& m, int remaining) {
        if (m.n == 5) { emit(m); return; }
        const int c = face(wrapAce(m.key - m.n), m.aux);
        if (c != wc && h.count[c]) {
            m.cards[m.n++] = c;
            flushes(m, remaining);
            --m.n;
        }
        if (remaining) {
            m.cards[m.n++] = wc;
            flushes(m, remaining - 1);
            --m.n;
        }
    }

    Moves generate() {
        if (top.kind != Pass) out.push_back({});
        if (top.kind == Rocket) return std::move(out);
        for (int r = 2; r <= 16; ++r) {
            if (want(Single)) group(Single, r, 1);
            if (want(Pair)) group(Pair, r, 2);
            if (r > 14) continue;
            if (want(Triple)) group(Triple, r, 3);
            for (int n = 4; n <= size[r] + nw; ++n) group(Bomb, r, n);
            if (want(FullHouse) && h.n >= 5 && size[r] + nw >= 3) {
                for (int p = 2; p <= 16; ++p) {
                    if (r == p || size[p] + nw < 2) continue;
                    const int ranks[]{r, p}, sizes[]{3, 2};
                    Move m{FullHouse, r, p};
                    fill(m, ranks, sizes, 2, nw);
                }
            }
        }
        runs(Straight, 5, 1);
        runs(Pairs, 3, 2);
        runs(Triples, 2, 3);
        if (h.n >= 5) {
            for (int high = 5; high <= 14; ++high)
                for (int suit = 0; suit < 4; ++suit) {
                    Move m{Flush, high, suit};
                    flushes(m, nw);
                }
        }
        if (size[15] == 2 && size[16] == 2)
            emit(Move{Rocket, 16, 0, 4, {52, 52, 53, 53}});
        return std::move(out);
    }
};
}

Moves candidates(const Hand& h, int level, const Move& top) {
    return Generator(h, level, top).generate();
}

Moves declarations(const Hand& selected, int level, const Move& top) {
    Moves out;
    if (selected.n > 10) return out;
    for (const auto& m : candidates(selected, level, top))
        if (m.n == selected.n) out.push_back(m);
    return out;
}
}
