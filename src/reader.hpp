// Applies the special-situation advice.
#pragma once
#include <numeric>
#include "reading_advice.hpp"
#include "duel.hpp"

namespace reading {
struct Live {
    Advisor advisor;
    Adjust scores;
    explicit Live(const std::string& dir):advisor(dir,dir+"/read.txt") {
        scores.load(dir+"/strategy.txt");
    }
    Move choose(const Table& t,const Hand& h,const Query& q) const {
        if(q.scene==Duel && scores.solve)return LastTwo{}.choose(t,h,q.original);
        int i=q.choose(scores);
        return i?q.candidates.at(i).m:q.original;
    }
};
}
