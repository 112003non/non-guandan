// Imagined deals consistent with the play so far, and checks that a move helps the partnership:
// giving partner the lead, keeping bombs, finishing first and second.
#pragma once
#include "weights.hpp"
#include "lookahead.hpp"
namespace sweep {
inline std::vector<Allocation> resample(const Models& model,const Table& t,const Hand& own,
                                      const History& log,int count,uint64_t salt) {
    Random rng{viewSeed(t,own)^0x5b92389^salt};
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
}
namespace bridge {
using namespace lookahead;
struct Dual:Player {
    std::chrono::steady_clock::time_point started=std::chrono::steady_clock::now();
    bool expired()const{
        return std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()>=core.search.seconds;
    }
};
inline bool teamSpot(const Context& s){
    return (!s.finished&&s.mate>=1&&s.mate<=12)||(s.finished==1&&!s.mate);
}

enum Goal {Utility,First,Two,Down,Chain,Ace,Goals};
constexpr int N=K+20;
using F=std::array<double,N>;
using GoalsVec=std::array<double,Goals>;
enum Cause {NoChange,Spend,Hold,Relay,Second,Confirm};
struct Switch{int id=0,reason=0;double gain=0;};
struct Settings {int bomb=1,team=1,review=1;};
inline F input(const X& x,const Context& s,int own){
    F f{};std::copy(x.begin(),x.end(),f.begin());
    int i=K;

    double shortF=s.foe<=5,shortM=s.mate>0&&s.mate<=5;
    for(double q:{shortF,shortM,double(s.finished),double(own<=9),double(s.owner>=0),double(s.leader==(s.p^2))}){
        f[i++]=q*x[34];f[i++]=q*x[36];
    }
    for(int j:{0,16}) {
        f[i++]=x[j+9]*shortF;f[i++]=x[j+8]*shortM;
        f[i++]=x[j+12]*(1.-x[34]);f[i++]=x[j+2]*s.finished;
    }
    return f;
}
struct Policy {
    F coef[Goals]{};
    Settings config;
    void load(std::string file="pair/lead.txt"){
        LocalWeights f(file);std::string type;
        if(!(f>>type>>config.bomb>>config.team>>config.review)||type!="GDLEAD")throw std::runtime_error("policy");
        for(auto& row:coef)for(double& v:row)if(!(f>>v)||!std::isfinite(v))throw std::runtime_error("parameters");
        if(!(f>>std::ws).eof())throw std::runtime_error("extra data");
    }
    GoalsVec delta(const X& x,const Context& s,int own)const{
        auto f=input(x,s,own);GoalsVec y{};
        for(int i=0;i<Goals;i++)y[i]=std::inner_product(f.begin(),f.end(),coef[i].begin(),0.);
        return y;
    }

    Switch select(const Menu& d,int base,const Context& s,int own,Settings c)const{
        Switch best{base,0,0};auto& old=d.list[base];
        for(int j=0;j<d.regular;j++)if(j!=base){
            auto& q=d.list[j];auto x=diff(q.x,old.x);auto y=delta(x,s,own);
            double ordinary=x[0]+x[32]+x[33],post=x[16]+x[32]+x[33];
            double gain=.64*y[Utility]+.18*(ordinary+post);
            if(s.owner>=0)gain=.58*gain+.42*y[Ace];
            if(ordinary<-.19||post<-.16||y[First]<-.055||(s.owner>=0&&y[Ace]<-.022))continue;
            bool spend=q.m.bomb(),held=old.m.bomb();
            auto offer=[&](int cause,double val,int k){
                static const double cut[4]={1e6,.005,.024,.050};
                val-=cut[k];if(val>best.gain)best={j,cause,val};
            };
            double two=y[Two]-y[Down],bonus=(s.owner<0?.21:.045)*two;
            if(spend!=held){
                if(spend){
                    bool stop=s.foe<=6&&(x[9]+x[25]<-.105||x[10]+x[26]<-.135);
                    bool force=y[First]>.041||(s.finished==1&&!s.mate&&y[Two]>.055)||
                               (s.owner>=0&&y[Ace]>.05);
                    if((stop||force)&&y[First]>-.018&&gain>-.020)
                        offer(Spend,gain+bonus+.07*std::min(.45,-.5*(x[9]+x[25])),c.bomb);
                }else if(!q.x[35]&&y[First]>-.022&&x[9]+x[25]<.085&&y[Down]<.035){
                    double saved=.5*(x[12]+x[28]);
                    if((saved>.09||y[First]>.026||two>.065)&&gain>-.015)
                        offer(Hold,gain+bonus+.035*std::clamp(saved,0.,.45),c.bomb);
                }
            }else if(!spend&&!q.x[35]&&teamSpot(s)&&y[First]>-.024&&y[Two]>.012&&y[Down]<.03){
                if(s.finished==1&&!s.mate)
                    offer(Second,gain+bonus,c.team);
                else if(y[Chain]>.026||x[15]+x[31]>.04||x[14]+x[30]>.08)
                    offer(Relay,gain+bonus+.09*std::clamp(y[Chain],0.,.5),c.team);
            }
        }
        return best;
    }
    Switch decide(const Menu&,const Menu& b,const Context& s,int own,int i,Switch proposal,Settings c)const{
        if(!c.review||!proposal.reason)return proposal;
        int j=proposal.id;
        auto x=diff(b.list[j].x,b.list[i].x);
        auto y=delta(x,s,own);
        double value=.60*y[Utility]+.2*(x[0]+x[16])+ .4*(x[32]+x[33]);
        value+=s.owner>=0?.38*y[Ace]:.16*(y[Two]-y[Down]);

        if(y[First]<-.04||(s.owner>=0&&y[Ace]<-.035)||value<0||
            (c.review==2&&select(b,i,s,own,c).id!=j))return {i,0,0};
        return proposal;
    }
};
struct Agent:Dual {
    Policy strategy;
    Agent(){strategy.load();}
};
}
namespace teamwork {
using namespace bridge;

enum Event {Receive, Lead, ContinueClean, Caught, Countered, Recover, Threat,
            FoeStreak, WinLead, QuickOut, LaterBomb, OwnFirst, MateFirst,
            ContinueDouble, ContinueBad, TopPair, BadPair, FirstSeat, Impact, Events};
using Trace=std::array<double,Events>;
struct Track {
    cardreading::Outcome o;
    int p,m,k;
    bool counter=false,own=false,breakthrough=false,foeNext=false,later=false,quick=false;
    explicit Track(const Table& t):o(t),p(t.turn),m(p^2),k(t.trick){}
    void step(const Table& t,const Move& a){
        o.observe(t,a);
        bool foe=(t.turn^p)&1;
        if(t.trick==k && foe && a.bomb())counter=true;
        if(t.turn==p&&a.bomb())later=true;
        if(t.trick==k+1 && t.leader<0)own=t.turn==p;
        if(t.trick<=k+1){
            foeNext|=foe&&a.n==t.left[t.turn];
            quick|=!foe&&a.n==t.left[t.turn];
        }
        if(!foe&&t.trick>k&&t.trick<=k+2&&t.leader<0)breakthrough=true;
    }
    Trace trace(double first,double two,double loss,double u,const Table& t)const{
        double chain=!o.bomb&&(o.exit||o.chain);
        return {o.take,o.link,chain,double(o.take&&!chain),double(counter),double(own),
                double(foeNext),o.enemyChain,double(breakthrough),double(quick),double(later),
                double(t.order[0]==p),double(t.order[0]==m),chain*two,chain*(1-first),
                two,loss,first,u};
    }
    Trace actual(const Table& t,int owner)const{
        int z=t.score(p);
        return trace(z>0,z==3,z==-3,neural::utility(t,p,owner)[z<0?z+3:z+2],t);
    }
};
struct TeamProbe:bridge::Agent {
    Trace follow(Game g,History l,const Move& root,int owner,bool label)const{
        auto& t=g.table;
        Track tr(t);
        auto play=[&](const Move& m){l.emplace_back(t,m);g.step(m);};
        play(root);
        for(int d=0;!t.resolved()&&(label||d<36);d++){
            if(t.ply>=432)throw std::runtime_error("too many actions");
            Move m=core.policy.play(t,g.hands[t.turn],l,owner);
            tr.step(t,m);play(m);
        }
        if(t.resolved())return tr.actual(t,owner);
        lookahead::Eval v(core.value,g,tr.p,owner);
        return tr.trace(v.p[3]+v.p[4]+v.p[5],v.p[5],v.p[0],v.u,t);
    }
};

enum Target {Gain,HeadUp,DoubleUp,DoubleDown,Clean,Prevent,Success,Overbomb,Reception,Targets};
using Gains=std::array<double,Targets>;
constexpr int Dimensions=32+12+Events+6*8;
using Row=std::array<double,Dimensions>;
inline double avg(const Option& a,int i){return .5*(a.x[i]+a.x[16+i]);}
inline Row vectorize(const Option& a,const Option& b,const Trace& r,const Context& s,int own){
    Row x{};
    for(int j=0;j<32;j++)x[j]=.5*(a.x[j]+b.x[j]);
    for(int j=32;j<44;j++)x[j]=a.x[j];
    int i=44;
    for(double q:r)x[i++]=q;
    bool near=s.foe<=5;
    for(double q:{double(near),double(s.mate&&s.mate<=5),double(s.leader==(s.p^2)),double(own<=7),
                  double(s.finished),double(s.owner>=0)}){
        for(int j:{34,36,39})x[i++]=q*x[j];
        for(int j:{6,8,9,11,12})x[i++]=q*.5*(x[j]+x[16+j]);
    }
    return x;
}
inline Row subtract(const Row& a,const Row& b){
    Row r{};for(int j=0;j<Dimensions;j++)r[j]=a[j]-b[j];return r;
}
inline double objective(const Option& a,const Context& s){
    return s.attack()?avg(a,4):1-avg(a,5);
}
struct Alternative {
    int id=0,reason=0;
    double margin=0;
};
struct Adjust {
    Row coef[Targets]{};
    int relay=1,bomb=1;
    void load(const std::string& file="pair/relay.txt"){
        LocalWeights f(file);std::string tag;
        if(!(f>>tag>>relay>>bomb)||tag!="GDRELAY"||relay<0||bomb<0||relay>4||bomb>4)throw std::runtime_error("settings");
        for(auto& row:coef)for(auto& x:row)
            if(!(f>>x)||!std::isfinite(x))throw std::runtime_error("weight");
        if(!(f>>std::ws).eof())throw std::runtime_error("trailing data");
    }
    Gains forecast(const Row& x)const{
        Gains y{};
        for(int k=0;k<Targets;k++)y[k]=std::inner_product(x.begin(),x.end(),coef[k].begin(),0.);
        return y;
    }

    int possible(const Menu& a,int i,int j,const Context& s)const{
        if(i==j||s.attack())return 0;
        auto& v=a.list[i];auto& u=a.list[j];
        if(v.m.bomb()||u.score()-v.score()<-.20)return 0;
        auto d=[&](int k){return avg(u,k)-avg(v,k);};
        if(u.m.bomb()){
            if(!bomb||s.leader==(s.p^2))return 0;
            if((s.foe<=7&&(d(9)<-.035||d(10)<-.06))||d(1)>.015||
                (!s.mate&&d(2)>.025)||(s.owner>=0&&d(5)<-.02))return Spend;
        }else if(relay&&!u.x[35]&&!s.finished&&s.mate>0&&s.mate<=12&&
                 (d(8)>.012||d(7)>.025||d(15)>.01||d(6)>.07))return Relay;
        return 0;
    }
    bool candidate(const Menu& a,int i,const Context& s)const{
        for(int j=0;j<a.regular;j++)if(possible(a,i,j,s))return true;
        return false;
    }
    Alternative decide(const Menu& a,const Menu& b,const std::vector<Trace>& extra,
                       int i,const Context& s,int own)const{
        Alternative best{i};
        auto& v=a.list[i];auto& w=b.list[i];
        Row base=vectorize(v,w,extra[i],s,own);
        for(int j=0;j<a.regular;j++){
            int why=possible(a,i,j,s);if(!why)continue;
            auto& u=a.list[j];auto& z=b.list[j];
            auto x=subtract(vectorize(u,z,extra[j],s,own),base);
            auto gain=forecast(x);
            auto d=[&](int k){return .5*(x[k]+x[16+k]);};
            auto first=[&](int k){return avg(u,k)-avg(v,k);};
            auto redraw=[&](int k){return avg(z,k)-avg(w,k);};
            double raw=first(0)+x[32]+x[33],check=redraw(0)+x[32]+x[33];
            double value=.63*gain[Gain]+.12*(raw+check)+.13*x[44+Impact];
            double pairs=gain[DoubleUp]-gain[DoubleDown];
            if(s.owner>=0){
                if(gain[Success]<.003||objective(z,s)-objective(w,s)<-.028)continue;
                value=.50*value+.50*gain[Success];
            }else value+=.13*pairs;
            if(raw<-.14||check<-.11||gain[HeadUp]<-.04||gain[DoubleDown]>.05)continue;
            double merit=-100;
            if(why==Relay){
                static constexpr double floor[]={100.,-.01,.006,.022,.043};
                if(gain[Clean]<.022||d(8)<.017||redraw(8)<-.01||
                   (x[44+ContinueClean]<=0&&std::min(first(8),redraw(8))<.025))continue;
                if(gain[HeadUp]<-.017||gain[DoubleUp]<-.004||
                   gain[Prevent]<-.038||x[44+ContinueBad]>.085||value<-.015)continue;
                if(relay>=3&&(gain[DoubleUp]<.01||d(9)>.018))continue;
                double clean=std::min(.38,gain[Clean]);
                merit=value+.05*clean+.07*x[44+ContinueDouble]-.055*std::max(0.,x[44+Caught])-floor[relay];
            }else{
                static constexpr double floor[]={100.,-.01,.008,.027,.05};
                bool stop=s.foe<=6&&(gain[Prevent]>.065||d(9)<-.115||d(10)<-.165);
                bool finish=gain[HeadUp]>.04||(!s.mate&&gain[DoubleUp]>.065);
                bool block=s.owner>=0&&gain[Success]>.042;
                if(!(stop||finish||block)||value<-.012||gain[HeadUp]<-.012)continue;
                if(redraw(1)<-.028||gain[Overbomb]>.48||extra[j][Countered]>.52)continue;
                if(bomb>=2&&extra[j][Countered]>.25&&!(block||gain[HeadUp]>.105))continue;
                if(bomb>=3&&extra[j][WinLead]+extra[j][QuickOut]<.48&&!block)continue;
                if(bomb==4&&(extra[j][Countered]>.15||gain[HeadUp]<.06)&&!block)continue;
                if(bomb>=3&&!(block||finish||(stop&&gain[Prevent]>.13)))continue;
                merit=value+.065*std::clamp(gain[Prevent],0.,.45)-.09*std::max(0.,gain[Overbomb])
                      -.021*std::max(0.,-x[44+LaterBomb])-floor[bomb];
            }
            if(merit>best.margin)best={j,why,merit};
        }
        return best;
    }
};
inline bool preserve(int reason,const Context& s){
    return !s.attack()&&(reason==Hold||reason==Second);
}
struct TeamPlayer:TeamProbe {
    Adjust adjust;
    TeamPlayer(){adjust.load();}
};
}
