// Applies the interception advice.
#pragma once
#include "input.hpp"
#include "intercept_policy.hpp"

namespace intercept {
struct Live {
    Bot bot;
    Policy policy{"core/intercept.txt"};

    Move choose(const Table& t,const Hand& h,const History& log,const Styles& past,int owner) const {
        auto q=base(bot.live,t,h,log,past,owner);
        Offer o;
        Confirm check;
        int j=policy.choose(bot,t,h,log,past,owner,q,o,check);
        return j?o.list[j].m:q.ace;
    }
};
}
