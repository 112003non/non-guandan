// Evidence about hidden hands from plays and passes.
#pragma once
#include "basics.hpp"

namespace gd {
struct Event {
    int seat, leader;
    bool closing, leaderOut;
    Move target, played;
    Event(const Table& t, const Move& m) :
        seat(t.turn), leader(t.leader),
        closing(t.leader >= 0 && t.passes+1 == 4-t.finished-int(t.left[t.leader]>0)),
        leaderOut(t.leader >= 0 && !t.left[t.leader]), target(t.top), played(m) {}
};
using History = std::vector<Event>;
using Evidence = std::array<float, 48>;
using Allocation = std::array<Hand,4>;
enum class Signal { All, Plays, Passes };

template<size_t N> double dot(const std::array<float,N>& a, const std::array<float,N>& b) {
    double s = 0;
    for (size_t i = 0; i < N; ++i) s += a[i] * b[i];
    return s;
}
Evidence evidence(const Table& t, const History& history, Allocation hands,
                  Signal signal = Signal::All);

struct Particles {
    std::vector<Allocation> hands;
    std::vector<double> prob;

    std::vector<int> draw(int n, Random& rng) const;
};
Particles infer(const Table& t, const Hand& own, const History& history,
                const Evidence& weights, int count, Random& rng,
                Signal signal = Signal::All);

}
