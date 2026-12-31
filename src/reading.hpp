// Reads whether a seat still has small singles, bombs or a one-move exit.
#pragma once
#include "weights.hpp"
#include "sweep.hpp"

namespace reading {
using namespace gd;
constexpr int Static=32, Plays=80, F=112, K=16;
using Features=std::array<float,F>;
using Chance=std::array<float,K>;
using Matrix=std::array<Chance,F>;
enum Tag { Small, Mid, Upper, High, Loose, Two, BigTwo, Three, House, Run, Chain, Plate, Power, Out, HighOut, Many };
inline Features read(const Table& t,const Hand& h,const History& log,int p) {
    if(p==t.turn || !t.left[p])throw std::logic_error("empty target");
    Features x{};
    int n=t.left[p], pool=108-t.shown.n-h.n;
    x[0]=1;x[std::min(12,n)]=1;
    x[13]=n/18.f;x[14]=std::log(float(n));x[15]=n<=6;x[16]=n>=14;
    x[17]=n/float(pool);x[18]=t.tribute;x[19]=t.level==14;
    x[20]=t.received[p]>=0;x[21]=t.ceiling[p]<=14;
    x[22]=t.finished>0;x[23]=p==partner(t.turn);
    for(int r=2;r<=16;++r) {
        int unseen=(r<15?8:2)-h.rank[r]-t.shown.rank[r];
        x[24+(power(r,t.level)<=10?0:power(r,t.level)<=13?1:2)]+=unseen/float(pool);
        x[27]+=unseen==1?.2f:0;
        x[28]+=unseen>=4?.15f:0;
    }
    x[29]=(2-t.shown.count[wild(t.level)]-h.count[wild(t.level)])*.5f;
    x[30]=t.shown.n*.01f;x[31]=t.leader==p;
    float rec=1;
    int skips=0,since=0,prev=0;
    for(auto it=log.rbegin();it!=log.rend();++it) {
        const auto& e=*it;
        if(e.seat!=p)continue;
        const auto& m=e.played;
        if(!m.n) {
            bool ally=e.leader==partner(p);
            int k=std::min(int(e.target.kind),8)-1;
            if(k<0)throw std::logic_error("pass on empty table");
            const int v=e.target.strength(t.level);
            x[(ally?88:80)+k]+=.5f;
            if(!ally)x[96+k]+=rec*(v<=10?1.f:v<=13?.55f:.16f);
            if(!prev)++skips;
            if(!ally && v<=10) {
                x[104]+=e.target.kind==Single;x[105]+=e.target.kind==Pair;
                x[106]+=e.closing;x[107]+=e.leaderOut;
            }
            x[108]+=ally && e.closing && !prev;
            x[109]+=!ally && !prev && v<=12;
        } else {
            int k=std::min(int(m.kind),8)-1,v=m.strength(t.level);
            bool lead=e.leader<0,small=v<=10;
            x[(lead?32:40)+k]+=.5f;
            x[48+k]+=rec;
            if(!prev)x[56+k]=1;
            x[64]+=lead && small && m.kind==Single;
            x[65]+=!lead && small && m.kind==Single;
            x[66]+=lead && small && m.kind==Pair;
            x[67]+=!lead && small && m.kind==Pair;
            x[68]+=rec*(lead && small);
            x[69]+=rec*(v>=14 && !m.bomb());
            x[70]+=m.count(wild(t.level));
            x[71]+=e.leader==partner(p);
            if(!prev) {
                x[72]=lead;x[73]=small;x[74]=v>=14;
                x[75]=m.n/5.f;
            }
            ++prev;
        }
        rec*=.83f;++since;
    }
    x[76]=(x[32+4]+x[40+4])>=1;
    x[77]=(x[32+3]+x[40+3])>=1;
    x[78]=std::min(prev,14)*.1f;x[79]=x[64] && n<=7;
    x[110]=std::min(skips,5)*.33f;x[111]=(since-prev)*.08f;
    for(int j=32;j<F;++j)x[j]=std::min(x[j],3.f);
    return x;
}

inline Chance truth(const Hand& h,int level) {
    Chance y{};
    int low=0;
    for(int r=2;r<=16;++r) {
        int z=h.rank[r]-(r==level?h.count[wild(level)]:0),v=power(r,level);
        if(z==1) {
            y[Loose]=1;
            if(v<=10){++low;y[Small]=1;if(v>=6)y[Mid]=1;if(v>=9)y[Upper]=1;}
            if(v>=12)y[High]=1;
        }
        if(z==2) {y[Two]=1;if(v>=12)y[BigTwo]=1;}
        if(z==3)y[Three]=1;
    }
    y[Many]=low>=2;
    for(const auto& m:candidates(h,level)) {
        if(m.bomb())y[Power]=1;
        if(m.n==h.n && !m.bomb()) {y[Out]=1;if(m.strength(level)>10)y[HighOut]=1;}
        if(m.kind>=FullHouse && m.kind<=Triples) {
            int used[17]{};bool intact=true;
            for(int j=0;j<m.n;++j)++used[rankOf(m.cards[j])];
            for(int r=2;r<=14;++r)
                if(used[r] && h.rank[r]-(r==level?h.count[wild(level)]:0)>=4 && used[r]<h.rank[r])intact=false;
            if(intact)y[House+int(m.kind)-int(FullHouse)]=1;
        }
    }
    return y;
}
inline Chance predict(const Matrix& w,const Features& x,int limit=F) {
    Chance y{};
    for(int i=0;i<limit;++i)if(x[i])for(int k=0;k<K;++k)y[k]+=x[i]*w[i][k];
    for(float& a:y)a=1.f/(1.f+std::exp(-std::clamp(a,-22.f,22.f)));
    return y;
}
struct Reader {
    Matrix base{},full{};
    explicit Reader(const std::string& path) {
        LocalWeights f(path);std::string tag;
        if(!(f>>tag) || tag!="GDI1")throw std::runtime_error("missing inference");
        for(Matrix* m:{&base,&full})for(auto& r:*m)sweep::Models::read(f,r);
        if(f>>tag)throw std::runtime_error("trailing inference fields");
    }
};
}
