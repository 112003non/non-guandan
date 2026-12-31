// Small corrections to the order of the adviser's moves.
#pragma once
#include "weights.hpp"
#include "team.hpp"
#include "habits.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace gd {
using Row = std::array<double, 24>;
inline Row policyRow(const Table& t, const Hand& hand, const Choice& c, const Insight& e) {
    const auto& m=c.move;
    const auto a=habits(t,hand,m);
    const int mate=t.left[partner(t.turn)], next=t.next(t.turn);
    const bool lead=t.leader<0, early=hand.n>10;
    const bool feed=lead && mate && mate==m.n && mate<=5;
    const bool risk=next!=partner(t.turn) && t.left[next]==m.n && m.n>0;
    int big=0;
    for (int i=0;i<m.n;++i) big+=power(rankOf(m.cards[i]),t.level)>=15;
    Hand rest=hand;
    rest.apply(m);
    int damaged=0;
    for (int r=2;r<=14;++r)
        damaged+=hand.rank[r]>=4 && rest.rank[r]<4 && !m.bomb();
    return {a[0],a[1],a[2],a[3],a[4],a[5],a[6],
            double(m.bomb() && lead),double(m.bomb() && early),
            double(m.kind==Single && lead), double(m.kind==Pair && lead),
            double(early && m.n && !m.bomb() && m.strength(t.level)>=14),
            big*.5,double(damaged),double(feed),double(risk),
            double(m.kind==Pass && t.leader>=0 && !t.left[t.leader]),
            double(!early && m.count(wild(t.level))>0),
            double(e.tactic.reply.n>0),double(e.routeScore)*4,
            double(e.tactic.layoutScore)*4, double(e.supportScore)*4,
            double(m.n)/5, double(c.score-c.mean)};
}

using Cues=std::array<double,8>;
inline Cues cueRow(const Table& t,const Hand& h,const Plan& p,size_t index) {
    const auto& c=p.decision.choices[index];
    const auto& m=c.move;
    const auto& e=p.effects[index];
    const int mate=partner(t.turn), left=t.left[mate];
    const bool lead=t.leader<0, rival=!lead && t.leader!=mate;
    const int n=rival ? t.left[t.leader] : -1;
    const bool alarm=n==5 || n==6;
    const bool block=alarm && m.bomb();
    const double sims=std::max(1,p.decision.samples);
    double partnerExit=e.mateOut/sims, enemyExit=e.enemyFirst/sims;

    bool run=false;
    if (lead && left && m.kind==Straight && m.key>=11 && h.n>=10 && !m.count(wild(t.level))) {
        Hand rest=h; rest.apply(m);
        for (const auto& alt:candidates(rest,t.level))
            if (alt.kind==Straight && alt.key<m.key && !alt.count(wild(t.level))) {run=true;break;}
    }
    return {double(block),double(n==4 && m.bomb()),
            block ? std::clamp((double(p.shortExit)-.08)*3.,-.35,1.) : 0.,
            (alarm || n==4) ? -enemyExit : 0.,
            double(run),left && left<=10 ? partnerExit-enemyExit*.5 : 0.,
            double(lead && left && left<=5 && m.n==left && !m.bomb() && m.strength(t.level)<=10),
            double(lead && e.tactic.reply.n && e.tactic.recovered>0)*e.tactic.recovered/sims};
}

struct RankingPolicy {
    Row weights{};
    Cues cues{};
    std::array<double,3> interrupt{};
    bool extra=false, conditional=false;
    static RankingPolicy load(const std::string& path) {
        if (path=="-") return {};
        LocalWeights f(path);
        std::string tag;
        RankingPolicy result;
        if (!(f>>tag) || (tag!="GDR1" && tag!="GDR2" && tag!="GDR3")) throw std::runtime_error("invalid policy header");
        for (double& w:result.weights)
            if (!(f>>w) || !std::isfinite(w) || std::abs(w)>.5)
                throw std::runtime_error("invalid policy weight");
        result.extra=tag!="GDR1";
        result.conditional=tag=="GDR3";
        if (result.extra) for (double& w:result.cues)
            if (!(f>>w) || !std::isfinite(w) || std::abs(w)>.5)
                throw std::runtime_error("invalid tactic weight");
        if (result.conditional) for (double& w:result.interrupt)
            if (!(f>>w) || !std::isfinite(w) || std::abs(w)>.5)
                throw std::runtime_error("invalid interrupt weight");
        if (f>>tag) throw std::runtime_error("unexpected policy fields");
        return result;
    }

    static bool eligible(const Hand& h, const Plan& p) {
        return p.decision.choices.size()>1 && p.depth!=56 &&
               p.decision.best().n!=h.n && p.effects.size()==p.decision.choices.size();
    }
    void apply(const Table& t,const Hand& h,Plan& p) const {
        if (!eligible(h,p)) return;
        auto& list=p.decision.choices;

        double adjustment=0;
        if (conditional && !t.finished && t.leader>=0 && t.leader%2!=t.turn%2
                && t.left[t.leader]>=4 && t.left[t.leader]<=6) {
            const auto moves=candidates(h,t.level,t.top);
            if (std::none_of(moves.begin(),moves.end(),[](const Move& m){return m.n && !m.bomb();}))
                adjustment=interrupt[t.left[t.leader]-4];
        }
        for (size_t i=0;i<list.size();++i) {
            auto x=policyRow(t,h,list[i],p.effects[i]);
            double delta=list[i].move.bomb() ? adjustment : 0;
            for (size_t j=0;j<x.size();++j) delta+=weights[j]*x[j];
            if (extra) {
                const auto row=cueRow(t,h,p,i);
                for (size_t j=0;j<row.size();++j) delta+=cues[j]*row[j];
            }
            list[i].score+=float(std::clamp(delta,-.38,.38));
            for (size_t k=i;k>0 && list[k].score>list[k-1].score;--k) {
                std::swap(list[k],list[k-1]);
                std::swap(p.effects[k],p.effects[k-1]);
            }
        }
    }
};
}
