// Plays both moves out again before a tempo change is accepted.
#pragma once
#include "weights.hpp"
#include "tempo.hpp"

namespace tempo {
struct Evidence {
    double gain=0,head=0,convert=0;
    bool accept(int gate) const {
        switch(gate) {
            case 0:return true;
            case 1:return gain>=0;
            case 2:return gain>0 && head>=0 && convert>=0;
            default:throw std::invalid_argument("invalid confirmation rule");
        }
    }
};
inline int simulate(sweep::Path path,const Player& agent,const Styles& past,int owner,Move m) {
    auto& t=path.g.table;
    int p=t.turn;
    path.step(m);
    for(int i=0;!t.resolved();++i) {
        auto& h=path.g.hands[t.turn];
        if(i<4 && !t.finished)path.step(agent.base.choose(t,h,path.events,past,owner));
        else {
            auto legal=candidates(h,t.level,t.top);
            path.step(i<28?sweep::follow(t,h,legal,agent.prior().reply):quick(t,h,legal));
        }
    }
    return t.score(p);
}

inline Evidence verify(const Player& agent,const Table& t,const Hand& h,const History& hist,
                       const Styles& past,int owner,const Offer& o,int j) {
    if(!j || o.tag>=Retain)throw std::logic_error("unexpected verification");
    reading::Beliefs beliefs(agent.base.bot.live.bot.live.advisor.readout,t,h,hist);
    auto worlds=sweep::worlds(agent.prior(),t,h,hist,24);
    Evidence e;
    double total=0;
    for(int i=16;i<24;++i) {
        const auto& a=worlds.at(i);
        double w=beliefs.weight(a,t);
        int before=simulate({{t,a},hist},agent,past,owner,o.moves[0].m);
        int after=simulate({{t,a},hist},agent,past,owner,o.moves[j].m);
        total+=w;
        e.gain+=w*(utility(o.tag,after)-utility(o.tag,before));
        e.head+=w*((after>0)-(before>0));
        int threshold=o.tag==Attack?2:-1;
        e.convert+=w*((after>=threshold)-(before>=threshold));
    }
    e.gain/=total;e.head/=total;e.convert/=total;
    return e;
}
struct Policy {
    Model model;
    int gate[2]{};
    explicit Policy(const std::string& file):model(file) {
        LocalWeights in(file+".verify");
        for(auto& g:gate)g=choice::number(in,0,2);
        if(!(in>>std::ws).eof())throw std::logic_error("gate file");
    }
    int choose(const Player& agent,const Table& t,const Hand& h,const History& hist,
               const Styles& past,int owner,const Move& before,Offer& o,Evidence& e) const {
        auto tag=area(t,h,owner,before);
        if(tag==Skip || model.cuts[tag]>=100)return 0;
        o=agent.propose(t,h,hist,owner,before);
        int j=model.best(o);
        if(j && o.tag<Retain && gate[o.tag]) {
            e=verify(agent,t,h,hist,past,owner,o,j);
            if(!e.accept(gate[o.tag]))return 0;
        }
        return j;
    }
};
}
