// Which hidden hands and replies are likely late in a deal.
#pragma once
#include "weights.hpp"
#include "partner_plan.hpp"

namespace sweep {
using namespace gd;
using partnership::Agent;
constexpr int H=80, R=48;
using Hidden=std::array<float,H>;
using ReplyRow=std::array<float,R>;
struct Models {
    Hidden belief{};
    ReplyRow reply{};
    template<class T> static void read(std::istream& in,T& a) {
        for(auto& x:a) if(!(in>>x) || !std::isfinite(x) || std::abs(x)>12)
            throw std::runtime_error("bad sweep parameters");
    }
    void load(const std::string& path) {
        LocalWeights f(path);
        std::string tag;
        if(!(f>>tag) || tag!="GDS1") throw std::runtime_error("bad sweep model");
        read(f,belief);read(f,reply);
        if(f>>tag)throw std::runtime_error("trailing sweep model");
    }
};

struct Last {
    int n=0, passes=0;
    Move move;
    bool lead=false;
};
using Recent=std::array<Last,4>;
inline Recent recent(const History& log) {
    Recent r{};
    for (const auto& e:log) {
        auto& u=r[e.seat];
        if(e.played.n) {
            u.n++;u.passes=0;
            u.move=e.played;u.lead=e.leader<0;
        } else ++u.passes;
    }
    return r;
}

inline Hidden hidden(const Table& t,const History& log,const Recent& last,const Allocation& a) {
    Hidden x{};
    auto orig=evidence(t,log,a);
    std::copy(orig.begin(),orig.end(),x.begin());
    for(int p=0;p<4;++p) if(p!=t.turn && t.left[p]) {
        const auto& h=a[p];
        const auto& u=last[p];
        int wc=h.count[wild(t.level)], singles=0,loose=0,paired=0,trips=0,bombs=0,high=0;
        int most=0,least=18;
        for(int r=2;r<=16;++r) {
            int n=h.rank[r]-(r==t.level?wc:0);
            if(!n)continue;
            int v=power(r,t.level);
            most=std::max(most,v);least=std::min(least,v);
            singles+=n==1;
            loose+=n==1 && v<=10;
            paired+=n==2;
            trips+=n==3;
            bombs+=n>=4;
            high+=v>=14;
        }
        bool out=h.n<=6 && !declarations(h,t.level).empty();
        int k=h.n<=6 ? 48:56;
        x[k]+=singles;x[k+1]+=loose;x[k+2]+=paired;x[k+3]+=trips;
        x[k+4]+=bombs;x[k+5]+=wc;x[k+6]+=high;x[k+7]+=h.rank[15]+h.rank[16];
        const bool multiple=out && h.n>1;
        x[64]+=multiple;x[65]+=out && h.n>=3;x[66]+=out && h.n>=5;
        x[67]+=multiple && u.move.bomb();x[68]+=multiple && u.lead;
        x[69]+=out && u.passes>=1;x[70]+=out && u.passes>=2;
        x[71]+=out && t.finished>0;x[72]+=out && least>=13;
        x[73]+=multiple && u.move.n==1;
        x[74]+=h.n<=3 && most>=15;x[75]+=h.n<=3 && least<=7;
        x[76]+=h.n<=6 && u.move.bomb() && high;
        x[77]+=h.n<=6 && u.move.n==1 && paired;
        x[78]+=h.n<=6 && u.n && u.move.kind<=Triple && h.rank[u.move.key]>0;
        x[79]+=h.n<=6 && u.lead && loose;
    }
    return x;
}

inline ReplyRow replyRow(const Table& t,const Hand& h,const Choice& c) {
    const auto& m=c.move;
    int me=t.turn, mate=partner(me), after=t.next(me);
    int l=t.left[mate], left=h.n-m.n;
    bool ally=t.leader==mate, lead=t.leader<0, rush=false;
    for (int p:{me^1,me^3})rush|=t.left[p] && t.left[p]<=5;
    const bool help=l && l<=6, wind=!lead && !t.left[t.leader];
    ReplyRow x{};
    x[0]=c.prior;x[1]=c.prior*lead;x[2]=c.prior*ally;x[3]=c.prior*rush;
    if (!m.n) {
        x[4]=1;x[5]=ally;x[6]=ally && help;x[7]=wind;x[8]=ally && !l;
        x[9]=rush;x[10]=t.top.bomb();x[11]=t.top.n==1;
        x[12]=help;x[13]=h.n<=6;x[14]=t.passes;x[15]=t.finished!=0;
        return x;
    }
    int v=m.bomb()?m.strength(t.level)/100: m.strength(t.level);
    x[16]=v/15.f;x[17]=lead*x[16];x[18]=m.count(wild(t.level));x[19]=m.n;
    x[20]=m.bomb();x[21]=lead && m.bomb();x[22]=m.bomb() && rush;
    x[23]=m.bomb() && ally;x[24]=m.bomb() && wind;
    x[25]=m.bomb() && left<=6;x[26]=m.bomb() && help;
    x[27]=v>=15;x[28]=!m.bomb() && t.left[after]==m.n && after!=mate;
    x[29]=x[28] && v<12;x[30]=!m.bomb() && m.n==l;
    x[31]=lead && x[30] && v<=10;
    x[32]=lead && m.kind==Single;x[33]=lead && m.kind==Pair;
    x[34]=m.kind==Straight;x[35]=m.kind==FullHouse;
    x[36]=left==1;x[37]=left==2;
    Hand rest=h;rest.apply(m);
    x[38]=left>0 && left<=6 && !declarations(rest,t.level).empty();
    x[39]=x[38] && m.bomb();
    for(int r=2;r<=16;++r) {
        int n=rest.rank[r]-(r==t.level?rest.count[wild(t.level)]:0);
        x[40]+=n==1 && power(r,t.level)<12;
        x[41]+=n==2;x[42]+=n==3;x[43]+=n>=4;
        x[44]+=n && power(r,t.level)>=14;
    }
    x[45]=x[40]*(left<=6);x[46]=t.finished && m.bomb();
    x[47]=left<=6 && rest.count[wild(t.level)];
    return x;
}
inline Move follow(const Table& t,const Hand& h,const Moves& moves,const ReplyRow& weights) {
    if(moves.size()==1)return moves.front();
    auto options=shortlist(t,h,moves,5);
    if(options.size()==1)return options.front().move;
    double peak=-1e20;
    Move m{};
    for (auto& c:options) {
        double s=dot(weights,replyRow(t,h,c));
        if(s>peak){peak=s;m=c.move;}
    }
    return m;
}
}
