// Features of a move and a linear score for it.
#pragma once
#include "ranking.hpp"

namespace choice {
using namespace gd;

using Weights=std::array<float,76>;
inline Weights features(const Table& t,const Hand& h,const Choice& c) {
    auto shared=replyFeatures(t,h,c);
    Weights x{};
    std::copy(shared.begin(),shared.end(),x.begin());
    const auto& m=c.move;
    if (!m.n) return x;
    const bool lead=t.leader<0, ally=t.leader==partner(t.turn);
    const int strength=m.strength(t.level);
    int broken=0, split=0, singles=0, paid=0, used[17]{};
    for (int i=0;i<m.n;++i) {
        int r=rankOf(m.cards[i]);
        ++used[r];
        paid+=power(r,t.level)>=15;
    }
    for (int r=2;r<=16;++r) if (used[r]) {
        broken+=h.rank[r]>=4 && h.rank[r]-used[r]<4;
        split+=used[r]<h.rank[r] && h.rank[r]<4;
        singles+=h.rank[r]==1 && power(r,t.level)<12;
    }
    x[52]=!m.bomb() ? broken : 0;
    x[53]=split; x[54]=singles; x[55]=paid;
    x[56]=lead && m.kind==FullHouse; x[57]=lead && m.kind==Pairs;
    x[58]=lead && m.kind==Triples; x[59]=lead && m.kind==Triple;
    x[60]=m.kind==Flush; x[61]=m.kind==Rocket;
    x[62]=m.bomb() && h.n>=18;
    x[63]=!m.bomb() && strength>=15;
    x[64]=ally && m.n>=5 && !m.bomb();
    x[65]=lead && strength<=8 && !m.bomb();
    x[66]=lead && paid; x[67]=lead && m.kind==Single && h.rank[m.key]==1;
    x[68]=m.bomb() && t.leader>=0 && t.left[t.leader]==5;
    x[69]=m.bomb() && t.leader>=0 && t.left[t.leader]==6;
    x[70]=m.bomb() && t.leader>=0 && t.left[t.leader]==4;
    x[71]=!lead && !m.bomb() && strength==t.top.strength(t.level)+1;
    x[72]=!lead && strength>=16 && !m.bomb();
    x[73]=lead && m.kind==Pair && h.rank[m.key]==2;
    x[74]=lead && m.n==t.left[partner(t.turn)] && strength<=10;
    x[75]=m.bomb() && h.n-m.n<=5;
    return x;
}

inline Weights loadChoice(std::istream& file) {
    std::string tag;
    size_t n;
    Weights w;
    if (!(file>>tag>>n) || tag!="GDCHOICE" || n!=w.size())
        throw std::invalid_argument("unexpected choice weights");
    for (float& v:w)
        if (!(file>>v) || !std::isfinite(v) || std::abs(v)>100)
            throw std::invalid_argument("bad coefficient");
    if (file>>tag) throw std::invalid_argument("trailing weights");
    return w;
}
}
