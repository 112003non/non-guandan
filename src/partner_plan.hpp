// Whether partner can take over, return the lead or go out.
#pragma once
#include "weights.hpp"
#include "partnership.hpp"

namespace partnership {
constexpr int D=36;
using Vector=std::array<double,D>;
using Inputs=std::array<float,D>;
struct Action {
    Inputs x{};
    double base=0;
    Move move{};
};
struct Trace {
    double mateOut=0, mateNext=0, advance=0, enemyOut=0, control=0, over=0;
    double retake=0, cheap=0, lost=0, rivalWind=0;

    void add(Game g,const Move& root) {
        const auto& t=g.table;
        const int me=t.turn,mate=partner(me),n=t.left[mate],trick=t.trick;
        const int first=t.finished;
        const bool wind=area(t)==Wind;
        const int receiver=wind?partner(t.leader):-1;
        bool contested=false,back=false,spent=false;
        g.step(root);
        for (int k=0;k<16 && !t.resolved() && t.trick==trick;++k) {
            const auto& h=g.hands[t.turn];
            const auto m=quick(t,h,candidates(h,t.level,t.top));
            if (m.n && ((t.turn^me)&1)) contested=true;
            if (t.turn==me && m.n && contested) {back=true;spent|=m.bomb();}
            g.step(m);
        }
        const bool changed=t.trick!=trick && !t.resolved();
        const bool allyLead=changed && t.turn==mate;
        const bool ownLead=changed && t.turn==me;
        mateOut+=n && !t.left[mate];
        mateNext+=allyLead;
        advance+=std::min(1.,(n-t.left[mate])/4.);
        enemyOut+=!first && t.finished && ((me^t.order[0])&1);
        control+=ownLead || allyLead;
        over+=contested;
        retake+=back && ownLead;
        cheap+=back && ownLead && !spent;
        lost+=contested && changed && !ownLead && !allyLead;
        rivalWind+=wind && changed && t.turn==receiver;
    }
};

inline std::vector<Action> evaluatePlan(const Agent& base,const Weights& w,const Table& t,
                                       const Hand& h,const History& log,Plan& p) {
    auto scores=base.rank(t,h,p);
    if (scores.empty()) return {{{},0,p.decision.best()}};
    const int me=t.turn, mate=partner(me), left=t.left[mate], next=t.next(me);
    const auto group=area(t);
    const bool opening=group==Feed, ally=group==Ally, wind=group==Wind;
    const bool assist=left && left<=7;
    const bool close=t.leader>=0 && t.passes+1==4-t.finished-int(t.left[t.leader]>0);
    const int danger=std::min(t.left[me^1]?t.left[me^1]:99,t.left[me^3]?t.left[me^3]:99);

    int n=(assist || wind || danger<=5)?20:10;
    Random rng{viewSeed(t,h)^0x2173a45bb38ULL};
    std::vector<Allocation> samples;
    if (!log.empty() || t.tribute) {
        auto dist=infer(t,h,log,base.team.inference,n*4,rng);
        for (int k:dist.draw(n,rng)) samples.push_back(dist.hands[k]);
    } else for (int k=0;k<n;++k) samples.push_back(sampleDeal(t,h,rng).hands);
    std::vector<Action> actions;
    for (size_t j=0;j<scores.size();++j) {
        const auto& c=p.decision.choices[j];
        const auto& m=c.move;
        const auto& e=p.effects[j];
        const auto state=context(t,h,m);
        const double prior=std::clamp(linear(w,state),-2.5,2.5);
        Action a;
        a.move=m;a.base=scores[j];
        auto& x=a.x;
        Trace q;
        for (const auto& alloc:samples) q.add({t,alloc},m);
        const double count=p.decision.samples;
        if (left || ally) {
            x[0]=ally*prior;
            x[1]=opening*prior;
            x[2]=q.mateOut/n;
            x[3]=q.mateNext/n;
            x[4]=q.advance/n;
            x[5]=assist*e.mateOut/count;
            x[6]=assist*e.mateLead/count;
            x[7]=assist*q.mateNext/n;
            x[8]=ally && !m.n && close;
            x[9]=ally && !m.n && !left;
            x[10]=ally && !m.n && danger>5;
            x[11]=ally && m.bomb();
            x[12]=opening && left==m.n && left<=6 && !m.bomb();
            x[13]=x[12]*std::clamp((16-m.strength(t.level))/12.,0.,1.);
            x[14]=!m.bomb() && m.n && next!=mate && t.left[next]==m.n;
            x[15]=m.n && !m.bomb()?std::clamp(p.paths.signals[mate][m.kind],-1.f,1.f):0;
        }
        if (wind) {
            const int receiver=t.left[partner(t.leader)];
            x[16]=prior;
            x[17]=q.rivalWind/n;
            x[18]=x[17]*(receiver<=6);
            x[19]=m.bomb();
            x[20]=m.bomb() && receiver<=6;
            x[21]=m.bomb() && next==mate && !close;
            x[22]=!m.n && close;
            x[23]=state[31];
        }
        x[24]=q.control/n;
        x[25]=q.retake/n;
        x[26]=q.cheap/n;
        x[27]=q.lost/n;
        x[28]=q.enemyOut/n;
        x[29]=opening && e.tactic.reply.n;
        x[30]=opening?e.tactic.recovered/count:0;
        x[31]=opening?e.tactic.contested/count:0;
        x[32]=opening && m.bomb();
        x[33]=group==Rival?prior:0;
        x[34]=group==Rival && m.bomb() && danger>6;
        x[35]=group==Rival && m.bomb() && danger<=6;
        actions.push_back(a);
    }
    return actions;
}

inline Vector load(const std::string& name) {
    if (name=="-") return {};
    LocalWeights f(name);
    std::string tag;
    Vector w;
    if (!(f>>tag) || tag!="GDP1") throw std::runtime_error("bad cooperation policy");
    for (auto& x:w)
        if (!(f>>x) || !std::isfinite(x) || std::abs(x)>1.) throw std::runtime_error("bad cooperation coefficient");
    if (f>>tag) throw std::runtime_error("unexpected cooperation fields");
    return w;
}
inline double score(const Action& a,const Vector& w) {
    const double v=std::inner_product(w.begin(),w.end(),a.x.begin(),0.);
    return a.base+std::clamp(v,-.56,.56);
}
inline int best(const std::vector<Action>& list,const Vector& w) {
    int selected=0;
    for (size_t i=1;i<list.size();++i) if(score(list[i],w)>score(list[selected],w)) selected=i;
    return selected;
}
}
