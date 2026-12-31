// Applies the tempo advice.
#pragma once
#include "tempo_policy.hpp"

namespace tempo {
struct Live {
    Player player{"core/count.txt"};
    Policy policy{"core/attack.txt"};
    Live() {
        if(policy.model.cuts[Attack]>=100 || policy.model.cuts[Defense]!=100 ||
           policy.model.cuts[Retain]!=100 || policy.model.cuts[Split]!=100)
            throw std::runtime_error("unexpected attack settings");
    }
    Move choose(const Table& t,const Hand& h,const History& log,const Styles& past,int owner) const {
        auto old=player.base.choose(t,h,log,past,owner);
        if(owner!=(t.turn&1) || t.level!=14 || t.finished)return old;
        Offer o;Evidence e;
        int j=policy.choose(player,t,h,log,past,owner,old,o,e);
        return j?o.moves[j].m:old;
    }
};
}
