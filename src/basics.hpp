// Simple move preferences and random deals consistent with a player's view.
#pragma once
#include "estimate.hpp"

namespace gd {
struct Options {
    int samples = 12, depth = 12, width = 5;
};
struct Choice {
    Move move;
    float prior = 0, mean = 0, score = 0;
};
struct Decision {
    std::vector<Choice> choices;
    int samples = 0;
    const Move& best() const { return choices.front().move; }
};

uint64_t viewSeed(const Table& t, const Hand& own);
float movePrior(const Table& t, const Hand& h, const Moves& moves, const Move& m);
Move quick(const Table& t, const Hand& h, const Moves& moves);
std::vector<Choice> shortlist(const Table& t, const Hand& h, const Moves& moves, int width);
Game sampleDeal(const Table& t, const Hand& own, Random& rng);
}
