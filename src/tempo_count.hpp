// Which low cards a seat probably still holds.
#pragma once
#include "weights.hpp"
#include "reading_advice.hpp"

namespace tempo {
using namespace gd;
constexpr int Static=30,Dim=76;
using Inputs=std::array<float,Dim>;
using Coef=std::array<double,Dim>;
struct Low {
    double count=0,above=0,any=0;
    double rank[11]{};
    void add(int r,int v,double p) {
        rank[r]=p;count+=p;
        if(r>v){above+=p;any+=p*(1-any);}
    }
};

struct Observation {
    Inputs x{};
    double offset=0;
    int fixed=-1;
    Observation(const Table& t,const Hand& h,const History& log,int p,int r) {
        if(p==t.turn || !t.left[p] || r==t.level)throw std::logic_error("target");
        int n=t.left[p],total=108-h.n-t.shown.n,avail=8-h.rank[r]-t.shown.rank[r],have=0;
        for(int s=0;s<4;++s)if(s!=t.turn && t.received[s]>=0) {
            int hit=rankOf(t.received[s])==r;
            --total;avail-=hit;
            if(s==p){--n;have+=hit;}
        }
        if(n<0 || total<n || avail<0 || avail>total)throw std::logic_error("public pool");

        double z=have?1.:(avail && n?double(avail)*n/total:0.);
        for(int j=0;j<avail-1+have && z>0;++j)
            z*=double(total-n-j)/(total-1+have-j);
        x[27]=t.top.kind==Single && t.top.strength(t.level)<r;
        if(z<=0 || z>=1){fixed=z>=1;return;}
        offset=std::log(z/(1-z));
        x[0]=1;x[r-1]=1;x[10+avail]=1;
        x[19]=n/27.f;x[20]=n<=6;x[21]=n>=19;x[22]=h.rank[r]/4.f;
        x[23]=total/108.f;x[24]=n/float(total);x[25]=t.tribute;x[26]=have;
        x[28]=t.level==14;x[29]=std::min(1.f,t.shown.rank[r]/4.f);
        float decay=1;
        for(auto it=log.rbegin();it!=log.rend();++it)if(it->seat==p) {
            const auto& m=it->played;
            if(m.n) {
                int v=m.strength(t.level);
                float used=0;
                for(int j=0;j<m.n;++j)used+=rankOf(m.cards[j])==r;
                x[30+std::min(8,int(m.kind))]+=.5f;
                x[39]+=used;x[40]+=decay*used;
                x[41]+=used*(m.kind==Single);x[42]+=used*(m.kind==Pair);
                x[43]+=used*(m.kind==Straight || m.kind==Flush);
                x[44]+=used*(m.kind==FullHouse);
                x[45]+=used*(m.kind>=Pairs);
                x[46]+=m.count(wild(t.level));
                if(m.kind==Single && v<=10) {
                    x[47+(it->leader>=0)]+=.5f;x[49+(it->leader>=0)]+=decay;
                    x[51]+=decay*(v<r);x[52]+=decay*(v>r);
                }
                if(m.kind==Single && it->leader>=0 && it->target.kind==Single &&
                   it->target.strength(t.level)<r && v>r) x[53+(it->leader==partner(p))]+=decay;
                x[55]+=decay*(m.kind==Single && v>=14);
                x[56]+=decay*(it->leader<0 && m.kind==Single && v>r);
                x[57]+=decay*(m.kind==FullHouse || m.kind==Pairs);
            } else {
                bool mate=partner(p)==it->leader;
                if(it->target.kind==Single && it->target.strength(t.level)<10){
                    bool possible=it->target.strength(t.level)<r;
                    int a=mate?64:58;
                    x[a]+=.5f;x[a+1]+=decay;x[a+2]+=.5f*possible;
                    x[a+3]+=decay*possible;x[a+4]+=decay*possible*it->closing;
                    x[a+5]+=possible*(decay==1);
                }
                x[70+mate]+=decay*(it->target.kind==Pair);
                x[72+mate]+=decay*(it->target.kind==FullHouse);
                x[74+mate]+=decay*(it->target.kind==Single && it->target.strength(t.level)>=10);
            }
            decay*=.76f;
        }
    }
    double predict(const Coef& w,int d=Dim) const {
        if(fixed>=0)return fixed;
        double a=offset;
        for(int j=0;j<d;++j)a+=w[j]*x[j];
        return 1./(1+std::exp(-std::clamp(a,-25.,25.)));
    }
};
struct Counter {
    Coef w[2][3]{};
    explicit Counter(const std::string& path) {
        LocalWeights in(path);std::string magic;
        if(!(in>>magic) || magic!="GDC2")throw std::runtime_error("count file");
        for(auto& group:w)for(auto& row:group)sweep::Models::read(in,row);
        if(in>>magic)throw std::runtime_error("extra coefficients");
    }
    std::array<Low,3> predict(const Table& t,const Hand& h,const History& log,int p,int v,double human=.20) const {
        std::array<Low,3> out{};
        for(int r=2;r<=10;++r)if(r!=t.level) {
            Observation o(t,h,log,p,r);
            for(int k=0;k<3;++k)out[k].add(r,v,(1-human)*o.predict(w[0][k])+human*o.predict(w[1][k]));
        }
        return out;
    }
};
}
