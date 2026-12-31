// Finishing first and second together, and stopping the opponents from doing it.
#pragma once
#include "weights.hpp"
#include "sweep_model.hpp"

namespace sweep {
constexpr int D=18;
using Row=std::array<double,D>;
using Profile=std::array<Row,3>;
struct Policy {
    Profile w{};
    bool active=false;
    void load(const std::string& path) {
        if(path=="-")return;
        LocalWeights f(path);std::string tag;
        if(!(f>>tag) || tag!="GDS2")throw std::runtime_error("bad ranking policy");
        for(auto& row:w) Models::read(f,row);
        if(f>>tag)throw std::runtime_error("trailing ranking fields");
        active=true;
    }
};
struct Option {
    Row x{};
    double base=0;
    Move m{};
};
struct Offer {
    Move guarded{};
    int stage=0;
    std::vector<Option> options;
    Move pick(const Policy& policy) const {
        if(!policy.active || options.empty())return guarded;
        const auto& w=policy.w[stage];
        double peak=-1e30;
        Move winner;

        for(auto& a:options) {
            double shift=std::inner_product(w.begin(),w.end(),a.x.begin(),0.);
            double v=a.base+std::clamp(shift,-.78,.78);
            if(v>peak){peak=v;winner=a.m;}
        }
        return winner;
    }
};
inline int cardAt(const Hand& h,int index) {
    for(int c=0;c<54;++c)if((index-=h.count[c])<0)return c;
    throw std::logic_error("missing sampled face");
}

inline bool exchangeAllowed(const Table& t,int p,int c) {
    return c==wild(t.level) || power(rankOf(c),t.level)<=t.ceiling[p];
}
inline std::vector<Allocation> worlds(const Models& model,const Table& t,const Hand& own,
                                      const History& log,int count) {
    Random rng{viewSeed(t,own)^0x5b92389};
    std::vector<int> active;
    for(int p=0;p<4;++p)if(p!=t.turn && t.left[p])active.push_back(p);
    if(active.size()<2)return {sampleDeal(t,own,rng).hands};
    auto u=recent(log);
    auto value=[&](const Allocation& a){return .76*dot(model.belief,hidden(t,log,u,a));};

    std::vector<Allocation> out;
    for(int chain=0;chain<4;++chain) {
        Allocation a{};
        double high=-1e30,v=0;
        for(int i=0;i<16;++i) {
            auto b=sampleDeal(t,own,rng).hands;
            double bv=value(b);
            double draw=bv-std::log(-std::log((1.+rng.below(1000000))/1000001.));
            if(draw>high){high=draw;a=b;v=bv;}
        }
        for(int i=0;i<8+3*(count/4);++i) {
            int j=rng.below(active.size()),p=active[j],q=active[(j+1+rng.below(active.size()-1))%active.size()];
            int c=cardAt(a[p],rng.below(a[p].n)),d=cardAt(a[q],rng.below(a[q].n));

            auto freeCard=[&](int s,int f) {
                return t.received[s]!=f || rng.below(a[s].count[f])!=0;
            };
            if(c!=d && freeCard(p,c) && freeCard(q,d) && exchangeAllowed(t,p,d) && exchangeAllowed(t,q,c)) {
                auto b=a;
                b[p].add(c,-1);b[q].add(d,-1);b[p].add(d);b[q].add(c);
                auto proposed=value(b);
                if(proposed>=v || rng.unit()<std::exp(proposed-v)){v=proposed;a=b;}
            }
            if(i>=8 && (i-8)%3==2)out.push_back(a);
        }
    }
    return out;
}

inline Row finish(Game g,const Move& root,const ReplyRow& w,int smart) {
    const auto& t=g.table;
    int me=t.turn,mate=partner(me),trick=t.trick;
    bool got=false,feed=false;
    g.step(root);
    for(int k=0;!t.resolved();++k) {
        if(k>=432)throw std::logic_error("unresolved rollout");
        int p=t.turn;
        if(p==mate && t.leader<0 && t.trick==trick+1)got=true;
        const auto& h=g.hands[p];
        auto opts=candidates(h,t.level,t.top);
        auto m=k<smart ? follow(t,h,opts,w):quick(t,h,opts);
        if(p==mate && t.trick==trick && !m.bomb() && m.n==h.n)feed=true;
        g.step(m);
    }
    int net=t.score(me);
    Row x{};
    x[0]=net;x[1]=net>0?1:-1;
    x[2]=net==3;x[3]=net==-3;
    x[4]=t.order[0]==mate;
    x[5]=got;x[6]=feed;
    x[7]=net>=2;x[8]=net<=-2;
    return x;
}

struct Bot {
    Agent base;
    partnership::Weights signalWeights;
    partnership::Vector weights;
    Models model;
    Bot(const std::string& dir,const std::string& forecast) : base(dir),
      signalWeights(partnership::loadSignals(dir+"/signal.txt")),weights(partnership::load(dir+"/guarded.txt")) {
        model.load(forecast);
    }

    static int stage(const Table& t) {
        if(!t.finished)return 0;
        return ((t.order[0]^t.turn)&1)?2:1;
    }
    static bool late(const Table& t) {
        return t.finished || t.left[partner(t.turn)]<=10 || t.left[t.turn]<=9 ||
               std::min(t.left[t.turn^1],t.left[t.turn^3])<=7;
    }
    Offer evaluate(const Table& t,const Hand& h,const History& history,Plan& p,bool expand) const {
        auto a=partnership::evaluatePlan(base,signalWeights,t,h,history,p);
        int first=partnership::best(a,weights);
        Offer out{a[first].move,stage(t),{}};
        if(!expand || a.size()==1 || !late(t))return out;
        auto& opts=out.options;
        for(auto& z:a)opts.push_back({{},partnership::score(z,weights),z.move});
        std::stable_sort(opts.begin(),opts.end(),[](const auto& x,const auto& y){return x.base>y.base;});
        const double anchor=opts[0].base;
        if(opts[1].base<anchor-.78){opts.clear();return out;}
        int me=t.turn,mate=partner(me),left=t.left[mate],next=t.next(me);

        if(opts.size()>4 && left && left<=6 && t.leader<0) {
            int low=-1;
            for(int i=0;i<int(opts.size());++i) {
                const auto& m=opts[i].m;
                if(!m.bomb() && m.n==left && opts[i].base>anchor-.78 &&
                    (low<0 || m.strength(t.level)<opts[low].m.strength(t.level)))low=i;
            }
            if(low>3)std::swap(opts[3],opts[low]);
        }
        if(opts.size()>4)opts.resize(4);
        while(opts.back().base<anchor-.78)opts.pop_back();
        auto samples=worlds(model,t,h,history,(t.finished || h.n<=6 || left<=6)?20:12);
        for(auto& o:opts) {
            auto& x=o.x;
            int j=0;
            for(auto& hand:samples) {
                auto v=finish({t,hand},o.m,model.reply, (++j%4)?6:0);
                for(int k=0;k<=8;++k)x[k]+=v[k]/samples.size();
            }
            const auto& m=o.m;
            bool give=t.leader<0 && left && m.n==left && !m.bomb();
            bool close=t.leader>=0 && t.passes+1==4-t.finished-int(t.left[t.leader]>0);
            x[9]=give*std::clamp((16-m.strength(t.level))/12.,0.,1.);
            x[10]=!m.n && t.leader==mate && close;
            x[11]=!m.n && t.leader==mate && !left;
            x[12]=m.n && !m.bomb() && next!=mate && t.left[next]==m.n;
            x[13]=m.n && !m.bomb() && t.leader<0 && m.n==t.left[me^3];
            Hand rest=h;rest.apply(m);
            x[14]=m.n && rest.n && rest.n<=6 && !declarations(rest,t.level).empty();
            x[15]=m.bomb();
            x[16]=m.n && !m.bomb() && left && m.n==left && t.leader>=0 && !close;
            x[17]=m.n && t.leader==mate;
            o.base-=anchor;
        }
        const auto ref=opts[0].x;
        for(auto& o:opts)for(int j=0;j<D;++j)o.x[j]-=ref[j];
        return out;
    }
};
}
