// Signals between partners when leading or following.
#pragma once
#include "weights.hpp"
#include "team_agent.hpp"
#include <numeric>

namespace partnership {
using namespace gd;
using hybrid::Agent;
constexpr int N=48;
using Context = std::array<float,N>;
using Weights = std::array<double,N>;
enum Area { Feed, Ally, Wind, Rival };
inline Area area(const Table& t) {
    if (t.leader<0) return Feed;
    if (t.leader==partner(t.turn)) return Ally;
    return t.left[t.leader] ? Rival : Wind;
}
inline double linear(const Weights& w,const Context& x) {
    return std::inner_product(w.begin(),w.end(),x.begin(),0.);
}

inline Context context(const Table& t,const Hand& h,const Move& m) {
    Context x{};
    const int me=t.turn, mate=partner(me), left=t.left[mate], next=t.next(me);
    const int level=t.level;
    const int enemy=std::min(t.left[me^1]?t.left[me^1]:99,t.left[me^3]?t.left[me^3]:99);
    const bool close=t.leader>=0 && t.passes+1==4-t.finished-int(t.left[t.leader]>0);
    const bool help=left && left<=6, strong=left && left+5<=h.n;
    const bool costly=m.bomb() || m.count(wild(level)) || m.strength(level)>=15;
    const bool rush=enemy<=5, pass=!m.n;
    const float low=std::clamp((16-m.strength(level))/12.f,0.f,1.f);
    const auto scene=area(t);
    Hand rest=h;
    rest.apply(m);
    const bool last=m.n && rest.n && rest.n<=6 && !declarations(rest,level).empty();
    if (scene==Ally) {
        x[0]=pass; x[1]=pass && close; x[2]=pass && !left;
        x[3]=pass && help; x[4]=pass && strong; x[5]=pass && rush;
        x[6]=pass && h.n<=6; x[7]=m.bomb(); x[8]=last;
        x[9]=!pass && costly; x[10]=!pass && t.top.n==1;
        x[11]=!pass && next!=mate && t.left[next]==m.n;
        x[12]=pass && t.top.strength(level)>=14;
        x[13]=pass && t.top.n>=5;
    }
    if (scene==Feed) {
        x[14]=help && m.n==left && !m.bomb();
        x[15]=x[14]*low; x[16]=x[14] && left<=2;
        x[17]=x[15]*int(strong); x[18]=next!=mate && t.left[next]==m.n && !m.bomb();
        x[19]=x[18]*low;
        x[20]=m.n==t.left[me^3] && !m.bomb();
        x[21]=!m.bomb() && help && m.n<=2;
        x[22]=!m.bomb() && strong && m.n<=2;
        x[23]=m.bomb() && help;
    }
    if (scene==Wind) {
        const int other=t.left[partner(t.leader)];
        x[24]=pass; x[25]=m.bomb(); x[26]=m.bomb() && close;
        x[27]=m.bomb() && other<=6; x[28]=m.bomb() && other>12;
        x[29]=pass && help; x[30]=pass && next==mate;
        x[31]=m.bomb() && last; x[32]=pass && !left; x[33]=!pass && !m.bomb() && costly;
    }
    if ((scene==Feed || scene==Rival) && !pass && !m.bomb()) {
        const auto ret=returnPlay(rest,m,level);
        const int j=scene==Feed?34:39;
        x[j]=bool(ret.n); x[j+1]=ret.n && ret.strength(level)>=14;
        x[j+2]=ret.n && (m.kind==Single || m.kind==Pair);
        x[j+3]=ret.n && help; x[j+4]=ret.n && rush;
    }
    if (scene==Rival) {
        x[44]=m.bomb() && next==mate && !close && !rush;
        x[45]=m.bomb() && strong && rush;
        x[46]=m.bomb() && last;
        x[47]=!pass && !m.bomb() && left && m.n==left && !close;
    }
    return x;
}

inline Weights loadSignals(const std::string& path) {
    Weights w{};
    LocalWeights f(path);
    std::string tag;
    if (!(f>>tag) || tag!="GDC1") throw std::runtime_error("invalid signal data");
    for (auto& x:w) if (!(f>>x) || !std::isfinite(x) || std::abs(x)>6)
        throw std::runtime_error("invalid signal data");
    if (f>>tag) throw std::runtime_error("invalid signal data");
    return w;
}
}
