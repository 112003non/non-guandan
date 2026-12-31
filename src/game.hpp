// Cards, hands, legal combinations and the state of a deal.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace gd {
constexpr int face(int rank, int suit) { return 4 * (rank - 2) + suit; }
constexpr int rankOf(int c) { return c < 52 ? c / 4 + 2 : c - 37; }
constexpr int wild(int level) { return face(level, 1); }
constexpr int power(int r, int level) { return r > 14 ? r + 1 : r == level ? 15 : r; }
constexpr int partner(int p) { return p ^ 2; }
constexpr int wrapAce(int r) { return r == 1 ? 14 : r; }

struct Random {
    uint64_t state;
    uint64_t next() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    int below(int n) { return int(next() % n); }
    float unit() { return float(next() >> 40) / 16777216.0f; }
    template<class T> void shuffle(T* a, int n) {
        for (int i = n - 1; i > 0; --i) std::swap(a[i], a[below(i + 1)]);
    }
};

enum Kind { Pass, Single, Pair, Triple, FullHouse, Straight, Pairs, Triples,
            Bomb, Flush, Rocket };

struct Move {
    Kind kind = Pass;
    int key = 0;
    int aux = 0;
    int n = 0;
    std::array<uint8_t, 10> cards{};
    bool bomb() const { return kind >= Bomb; }
    int strength(int level) const;
    int count(int card) const;
    bool same(const Move& other) const;
};
bool beats(const Move& a, const Move& b, int level);

struct Hand {
    std::array<uint8_t, 54> count{};
    std::array<uint8_t, 17> rank{};
    int n = 0;
    void add(int c, int by = 1) {
        count[c] += by;
        rank[rankOf(c)] += by;
        n += by;
    }
    void apply(const Move& m, int by = -1) {
        for (int j = 0; j < m.n; ++j) add(m.cards[j], by);
    }
    bool contains(const Hand& subset) const;
};

struct Table {
    int level = 2, turn = 0;
    std::array<int, 4> left{27, 27, 27, 27};
    std::array<int, 4> order{-1, -1, -1, -1};
    int finished = 0, leader = -1, passes = 0, trick = 1, ply = 0;
    Move top;
    Hand shown;

    bool tribute = false;
    std::array<int8_t,4> received{-1,-1,-1,-1}, ceiling{17,17,17,17};
    bool done() const { return finished >= 3; }
    bool resolved() const { return done() || (finished == 2 && partner(order[0]) == order[1]); }
    int score(int seat) const;
    int next(int seat) const;

    void apply(const Move& m);
};
struct Game {
    Table table;
    std::array<Hand, 4> hands;
    void step(const Move& m) {
        hands[table.turn].apply(m);
        table.apply(m);
    }
};
Game deal(uint64_t seed, int level, int first);
using Moves = std::vector<Move>;

Moves candidates(const Hand& h, int level, const Move& top = {});

Moves declarations(const Hand& selected, int level, const Move& top = {});
}
