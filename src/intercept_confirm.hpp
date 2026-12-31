// Plays both moves out again before an interception is accepted.
#pragma once
#include "intercept.hpp"
namespace intercept {
struct Confirm {
    int improved=0,worse=0;
    double delta=0;
};
inline bool stopped(sweep::Path path,const escort::Ace& bot,const Styles& past,int owner,Move root,Role role) {
    const auto& t=path.g.table;
    int me=t.turn;
    path.step(root);
    for(int i=0;!t.resolved();++i) {
        if(t.finished && (t.order[0]&1)!=owner)return true;
        const auto& h=path.g.hands[t.turn];
        if(i<(role==Close?12:5) || t.finished>=2) {
            path.step(bot.choose(t,h,path.events,past,owner));
        }else{
            auto legal=candidates(h,t.level,t.top);
            path.step(i<26?sweep::follow(t,h,legal,bot.bot.live.advisor.bot.model.reply):quick(t,h,legal));
        }
    }
    return t.score(me)>=-1;
}
inline Confirm verify(const Bot& bot,const Table& t,const Hand& h,const History& hist,const Styles& past,
                      int owner,const Offer& o,int j) {
    if(!j || o.tag>=Keep)throw std::logic_error("unexpected verification");
    const auto& advisor=bot.live.bot.live.advisor;
    reading::Beliefs beliefs(advisor.readout,t,h,hist);

    auto worlds=sweep::worlds(advisor.bot.model,t,h,hist,24);
    Confirm c;double den=0;
    for(int n=0;n<8;++n) {
        auto& a=worlds.at(16+n);
        double weight=beliefs.weight(a,t);
        bool old=stopped({{t,a},hist},bot.live,past,owner,o.list[0].m,o.tag);
        bool now=stopped({{t,a},hist},bot.live,past,owner,o.list[j].m,o.tag);
        c.improved+=now && !old;c.worse+=old && !now;
        den+=weight;c.delta+=weight*(int(now)-int(old));
    }
    c.delta/=den;
    return c;
}
}
