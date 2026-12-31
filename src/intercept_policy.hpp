// Thresholds for interceptions.
#pragma once
#include "weights.hpp"
#include "intercept_confirm.hpp"
namespace intercept {
struct Policy {
    Model scores;
    int gates[2]{};
    explicit Policy(const std::string& file):scores(file) {
        LocalWeights in(file+".verify");
        if(in) {
            for(int& g:gates)g=choice::number(in,0,2);
            if(!(in>>std::ws).eof())throw std::logic_error("gate settings");
        }
    }
    int choose(const Bot& bot,const Table& t,const Hand& h,const History& log,const Styles& past,
               int owner,const Anchor& q,Offer& o,Confirm& c) const {
        auto role=area(t,h,q.ace,owner,Signal(log,t.next(t.turn),t.level));
        if(role==None || scores.cut[role]>=100)return 0;
        o=bot.propose(t,h,log,owner,q);
        int j=scores.select(o);
        if(j && o.tag<Keep && gates[o.tag]) {
            c=verify(bot,t,h,log,past,owner,o,j);
            if(c.delta<0 || (gates[o.tag]==2 && c.delta<=0))return 0;
        }
        return j;
    }
};
}
