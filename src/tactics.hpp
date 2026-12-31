// Hand layout, return plays and bomb timing.
#pragma once
#include "basics.hpp"
#include <unordered_map>

namespace gd {
class Layout {
    struct Group {
        uint64_t counts;
        float cost;
    };
    std::array<std::vector<Group>,16> groups;
    std::unordered_map<uint64_t,float> memo;
    int wc;
    uint64_t key(const Hand& h) const;
    float solve(uint64_t mask);
public:
    Layout(const Hand& own, int level);
    float cost(const Hand& h) {return solve(key(h));}
};

struct Tactic {
    Move reply;
    int contested=0, recovered=0;
    float returnScore=0, bombScore=0, layoutScore=0;
};

Move returnPlay(const Hand& rest, const Move& opened, int level);
float timing(const Table& t, const Move& move, const Hand& rest);
}
