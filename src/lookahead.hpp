// Candidate moves and the look-ahead: each move is played on for up to 16 turns in an imagined
// deal and the end position is scored by the value network.
#pragma once
#include "weights.hpp"
#include "opponents.hpp"
#include <chrono>
namespace lookahead {
using namespace gd;
struct Base {
    cardreading::Player reader;
    replies::Reply reply;
    neural::Live core{"search/policy.txt","search/value.txt"};
};

struct Eval {
    float u=0;
    double p[6]{};
    Eval(const neural::Value& v,const Game& g,int root,int owner) {
        auto& t=g.table;
        if(t.resolved()){
            int grade=t.score(root),k=grade<0?grade+3:grade+2;
            p[k]=1;u=neural::utility(t,root,owner)[k];return;
        }
        static thread_local neural::Sparse x;
        static thread_local neural::Values one,two;
        neural::deal(x,g,owner);
        one=v.bias1;neural::apply(one.data(),x,v.hidden,v.wide);
        neural::dense(two,one,v.mix,v.bias2);
        float z[6],sum=0;
        std::copy(v.bias3.begin(),v.bias3.end(),z);
        for(int i=0;i<v.narrow;i++)if(two[i]>0)neural::add(z,&v.out[i*6],two[i],6);
        auto high=*std::max_element(z,z+6);
        for(float& q:z)sum+=q=std::exp(q-high);
        bool flip=(t.turn^root)&1;
        auto& util=neural::utility(t,t.turn,owner);
        for(int k=0;k<6;k++){
            p[flip?5-k:k]=z[k]/sum;
            u+=z[k]/sum*util[k];
        }
        if(flip)u=-u;
    }
};

constexpr int D=16,K=44;
using X=std::array<double,K>;
struct Option {
    Move m;
    bool extra;
    X x{};
    double score() const {return x[0];}
};
struct Menu {
    std::vector<Option> list;
    int ref=0,regular=0;
    double ess=0;
};
inline bool eligible(const Table& t,const Hand& h){
    return !t.resolved() && t.finished<2 && h.n>=2 && replies::minimum(t)<=10;
}
struct Probe : Base {
    Menu menu(const Table& t,const Hand& h,const History& log,const Styles& past,int owner,bool explore)const{
        Menu d;
        auto list=neural::choices(t,h);
        if(list.size()==1)return d;
        for(auto& c:list)if(c.move.n==h.n)return d;
        Move advice;
        {
            neural::Live::Taste taste(core.policy,owner);
            hybrid::Prefer scope(taste);
            advice=core.base.choose(t,h,log,past,owner);
        }
        auto y=core.policy.logits(t,h,log,list,owner);
        std::vector<int> idx(list.size());
        std::iota(idx.begin(),idx.end(),0);
        std::sort(idx.begin(),idx.end(),[&](int a,int b){return y[a]>y[b];});
        double hi=y[idx[0]],sum=0;
        for(auto s:y)sum+=std::exp(s-hi);
        auto add=[&](Move m,double gap,bool extra){
            Option a{m,extra,{}};
            a.x[34]=m.bomb();a.x[35]=cardreading::spends(h,t.level,m);
            a.x[36]=!m.n;a.x[37]=m.n/6.;a.x[38]=m.n&&!m.bomb()?m.strength(t.level)/17.:0;
            a.x[39]=m.kind==Single && h.rank[m.key]==2;
            a.x[40]=t.leader==partner(t.turn)&&m.n;
            a.x[41]=m.count(wild(t.level))>0;
            a.x[42]=m.n && m.n+2>=h.n;
            a.x[43]=m.kind==Single || m.kind==Pair;
            d.list.push_back(a);
        };
        int hint=-1;bool inside=false;int other=-1;double top=-1e8;
        for(int i:idx){
            auto& m=list[i].move;bool advised=m.same(advice);
            if(advised)hint=i;
            if(int(d.list.size())<core.search.width && (d.list.empty()||std::exp(y[i]-hi)/sum>core.search.floor)){
                add(m,y[i]-hi,false);inside|=advised;
            }else if(explore && !advised && y[i]-hi>=-10){
                bool danger=std::min(t.left[t.turn^1],t.left[t.turn^3])<=5;
                double bonus=!m.n?.65:m.bomb()?(danger?.3:-1):m.n==t.left[t.turn^2]?.5:0;
                double q=y[i]-hi+bonus;
                if(q>top){other=i;top=q;}
            }
        }
        if(!inside)add(advice,hint<0?-3:y[hint]-hi,false);
        d.regular=int(d.list.size());
        if(other>=0)add(list[other].move,y[other]-hi,true);
        return d;
    }
    void sample(Option& a,const Table& t,const History& log,const Styles& past,int owner,
                const Allocation& deal,bool read,double w,uint64_t seed,int idx,int n)const {
        Game g{t,deal};
        History l;l.reserve(log.size()+17);l.assign(log.begin(),log.end());
        auto step=[&](const Move& m){l.emplace_back(g.table,m);g.step(m);};
        cardreading::Outcome o(t);
        step(a.m);
        bool retake=false,save=false;
        for(int d=0;d<16&&!g.table.resolved();d++){
            auto& u=g.table;auto& hand=g.hands[u.turn];Move m;
            if(read&&d<4&&u.turn!=t.turn&&u.leader>=0){
                auto opts=neural::choices(u,hand);
                if(opts.size()==1)m=opts[0].move;
                else{
                    auto logits=core.policy.logits(u,hand,l,opts,owner);
                    auto q=reply.distribution(u,hand,l,past,owner,opts,logits);
                    Random rng{seed+75523ULL*d+519937ULL*u.turn};
                    double pick=std::fmod((idx*37%n+rng.unit())/n+rng.unit(),1.);
                    size_t i=0;while(i+1<q.size()&&(pick-=q[i])>0)++i;
                    m=opts[i].move;
                }
            }else if(!read)
                m=neural::drawn(core.policy,u,hand,l,owner,seed,d,idx,n);
            else m=core.policy.play(u,hand,l,owner);
            o.observe(u,m);
            if(u.turn==t.turn && u.trick>t.trick){
                retake|=u.leader<0;save|=m.bomb();
            }
            step(m);
        }
        Eval ev(core.value,g,t.turn,owner);
        double* b=a.x.data()+(read?D:0);
        b[0]+=w*ev.u;b[1]+=w*(ev.p[3]+ev.p[4]+ev.p[5]);b[2]+=w*ev.p[5];b[3]+=w*ev.p[0];
        b[4]+=w*(ev.p[4]+ev.p[5]);b[5]+=w*(ev.p[0]+ev.p[1]);
        b[6]+=w*o.take;b[7]+=w*o.link;b[8]+=w*(!o.bomb&&(o.exit||o.chain));
        b[9]+=w*o.enemyOut;b[10]+=w*o.enemyChain;b[11]+=w*retake;b[12]+=w*save;
        b[13]+=w*(g.table.order[0]==t.turn);b[14]+=w*(g.table.order[0]==partner(t.turn));
        b[15]+=w*(o.exit||o.chain)*ev.p[5];
    }
};

enum Signal {Value,Head,Double,Continue,PassA,BlockA,Signals};
using Y=std::array<double,Signals>;
inline double dot(const X& a,const X& b){return std::inner_product(a.begin(),a.end(),b.begin(),0.);}
inline X diff(const X& a,const X& b){X x{};for(int j=0;j<K;j++)x[j]=a[j]-b[j];return x;}
struct Context{
    int p,owner,mate,foe,finished,leader;
    bool attack()const{return owner>=0&&owner==(p&1);}
};
inline Context context(const Table& t,int owner){
    int p=t.turn;
    return {p,owner,t.left[p^2],std::min(t.left[p^1]?t.left[p^1]:28,t.left[p^3]?t.left[p^3]:28),t.finished,t.leader};
}
struct Proposal {int id=0,reason=0;double gain=0;};
struct Ranker {
    X w[Signals]{};
    int level[4]{},mask=0;
    Y predict(const X& x)const{
        Y d{};
        for(int j=0;j<Signals;j++)d[j]=dot(w[j],x);
        return d;
    }
    void load(const std::string& file){
        LocalWeights in(file);std::string name;
        if(!(in>>name>>mask)||name!="GDCONF1"||mask<1||mask>15)throw std::runtime_error("model load");
        for(int& i:level)if(!(in>>i)||i<0||i>2)throw std::runtime_error("level");
        for(auto& row:w)for(double& z:row)if(!(in>>z)||!std::isfinite(z))throw std::runtime_error("coefficient");
        if(!(in>>std::ws).eof())throw std::runtime_error("extra data");
    }
    Proposal select(const Menu& d,const Context& s,int bits)const {
        const int i=d.ref;
        const auto& old=d.list[i];
        Proposal best{i,0,0};
        const bool team=!s.finished&&s.mate>0&&s.mate<=10, danger=s.foe<=4;
        for(int j=0;j<int(d.list.size());j++)if(j!=i){
            const auto& q=d.list[j];
            X x=diff(q.x,old.x);auto y=predict(x);
            double raw=q.score()-old.score();
            double post=x[16]+x[32]+x[33];
            double blend=.6*y[Value]+.2*raw+.2*post;

            auto offer=[&](int k,int cause,double gain){
                static constexpr double cuts[]={0,.018,.043};
                if(!(bits&(1<<k)))return;
                gain-=cuts[level[k]];
                if(gain>best.gain)best={j,cause,gain};
            };
            if(q.extra){
                bool okay=!q.m.bomb()||old.m.bomb()||y[Head]>.05||x[25]<-.09;
                if((bits&8)&&okay&&raw>-.105&&post>-.10&&y[Head]>-.055&&d.ess>=.21)
                    offer(3,4,.65*blend+.35*std::min(raw,post)-.008);
                continue;
            }
            if((bits&1)&&d.ess>=.22&&raw>-.13&&y[Head]>-.085){
                if(!q.m.bomb()||old.m.bomb()||x[25]<-.04||y[Head]>.04||x[29]>.12)
                    offer(0,1,.5*y[Value]+.38*post+.12*raw);
            }
            if((bits&2)&&team&&!q.x[35]&&d.ess>=.22&&raw>-.11&&y[Head]>-.038){
                if(y[Continue]>.045&&y[Double]>.005&&x[25]<.055&&blend>-.038)
                    offer(1,2,blend+(s.owner<0?.22:.08)*y[Double]+.12*std::min(.45,y[Continue]));
                if(old.m.bomb()&&!danger&&x[25]<.035&&x[29]>-.11&&x[24]>-.08&&y[Double]>-.045)
                    offer(1,5,blend+.019+.04*x[28]);
            }
            if((bits&4)&&s.owner>=0&&d.ess>=.18&&raw>-.16) {
                double objective=s.attack()?y[PassA]:y[BlockA];

                if(q.m.bomb()&&!old.m.bomb()&&objective<.045&&x[25]>-.06)continue;
                if(objective>.008&&y[Head]>(s.attack()?-.05:-.10))
                    offer(2,3,.78*objective+.16*blend+.06*y[Head]);
            }
        }
        return best;
    }
};

struct Player:Probe {
    Ranker model;
    Player(){model.load("choice/choice.txt");}
};
}
