// Applies the Ace-level advice.
#pragma once
#include "escort.hpp"
namespace escort {
struct Ace {
    Advisor bot{"core/pressure.txt"};
    Fit scores{"core/ace-only.txt"};
    Move choose(const Table& t,const Hand& h,const History& log,const Styles& past,int owner) const {
        auto q=bot.live.advisor.decision(t,h,log,past,owner,true);
        auto m=bot.live.choose(t,h,q);
        if(owner<0 || t.level!=14 || scene(t,h,q,m,owner)>=PairCost)return m;
        auto o=bot.propose(t,h,log,q,m,owner);
        int i=scores.select(o);
        return i?o.options[i].m:m;
    }
};
}
