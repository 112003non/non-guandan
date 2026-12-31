// A few plain descriptions of a play, used as ranking features.
#pragma once
#include "basics.hpp"

namespace gd {
using Habits=std::array<float,7>;
inline Habits habits(const Table& t,const Hand& h,const Move& m) {
    const bool lead=t.leader<0, ally=t.leader==partner(t.turn);
    const int mate=t.left[partner(t.turn)];
    const bool canInterrupt=!lead && !ally;
    const bool low=!m.bomb() && m.strength(t.level)<=10;
    return {float(lead && m.n>=5 && !m.bomb()),
            float(lead && low && mate && mate<=3 && mate==m.n),
            float(ally && !m.n),
            float(canInterrupt && !m.n),
            float(canInterrupt && m.bomb() && t.left[t.leader]>5),
            float(canInterrupt && m.bomb() && t.left[t.leader]<=5),
            float(h.n>10 && m.count(wild(t.level))>0)};
}
}
