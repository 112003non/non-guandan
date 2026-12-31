// Playing at level Ace: help one partner out first and the other out in time.
#pragma once
#include "weights.hpp"
#include "escort_solver.hpp"

namespace escort {
enum Task { Survive, Trap, Attack, Defend, PairCost, Skip };
constexpr int K=36;
using Features=std::array<double,K>;
struct ReplyRisk {
    std::array<double,16+reading::F> w{};
    explicit ReplyRisk(const std::string& filename) {
        LocalWeights in(filename);std::string tag;
        if(!(in>>tag) || tag!="GDNEXT1")throw std::runtime_error("response model");
        for(int i=0;i<6;++i)sweep::Models::read(in,w);
        if(in>>tag)throw std::runtime_error("trailing fields");
    }

    double risk(const Table& t,const Hand& h,const reading::Features& f,const Move& m) const {
        int q=t.next(t.turn),leader=m.n?t.turn:t.leader;
        int v=(m.n?m:t.top).strength(t.level);
        if(v>=10)return 0;
        double x=w[v]+w[0]*v/10.+w[1]*(!m.n)+w[10]*(t.passes==1)+w[11]*(leader==partner(q))
            +w[12]*(t.left[leader]-m.n<=4)+w[13]*(h.n-m.n<=4);
        for(int r=v+1;r<=10;++r)if(r!=t.level)x+=w[14]*(8-h.rank[r]-t.shown.rank[r])*.02+w[15]*.125;
        x=std::inner_product(f.begin(),f.end(),w.begin()+16,x);
        return 1./(1.+std::exp(-std::clamp(x,-25.,25.)));
    }
};
struct Candidate {Move m;Features x{};};
struct Test {
    Task tag=Skip;
    std::vector<Candidate> options;
    bool unseen=false;
    int solved=0;
};
struct Fit {
    Features w[Skip]{};
    double cut[Skip]{};
    explicit Fit(const std::string& name) {
        LocalWeights f(name);std::string tag;
        if(!(f>>tag) || tag!="GDA1")throw std::runtime_error("scores missing");
        for(int i=0;i<Skip;++i) {
            if(!(f>>cut[i]) || cut[i]<0 || cut[i]>100)throw std::logic_error("cut");
            sweep::Models::read(f,w[i]);
        }
        if(f>>tag)throw std::runtime_error("trailing scores");
    }
    int select(const Test& q) const {
        int best=0;
        if(q.tag>=Skip || q.options.size()<2)return 0;
        double high=cut[q.tag];
        for(int j=1;j<int(q.options.size());++j) {
            auto& v=q.options[j].x;
            double z=std::inner_product(v.begin(),v.end(),w[q.tag].begin(),0.);
            if(z>high){high=z;best=j;}
        }
        return best;
    }
};
inline Task scene(const Table& t,const Hand& h,const reading::Query& q,const Move& m,int owner) {
    if(t.resolved() || t.finished>=2 || m.n==h.n)return Skip;
    int actor=t.turn;
    if(t.finished==1)return owner==(t.order[0]&1)?((actor&1)==owner?Survive:Trap):Skip;
    if(q.scene==reading::Stop && m.kind==Single && h.rank[m.key]==2 && !m.count(wild(t.level))
        && t.left[t.next(actor)]>=2 && h.n>3)return PairCost;
    if(owner<0)return Skip;
    if(q.scene==reading::Attack)return Attack;
    if(q.scene==reading::Prevent)return Defend;
    return Skip;
}
inline double utility(int grade,int task) {
    switch(task) {
        case Survive:return grade>=2;
        case Trap:return -(grade<=-2);
        case Attack:return .70*(grade>=2)+.26*(grade>0)+.04*grade;
        case Defend:return -.70*(grade<=-2)+.26*(grade>0)+.04*grade;
        case PairCost:return .25*grade+.5*(grade>0);
        default:throw std::logic_error("task");
    }
}

struct Roll {double value,first,grade,mate,blocked,lead,cheap,handoff;};
inline Roll continueDeal(Game g,const Move& root,Task tag,const sweep::ReplyRow& model,int depth) {
    auto& t=g.table;
    int actor=t.turn,ally=partner(actor),after=t.next(actor),start=t.trick;
    Roll v{};
    g.step(root);
    for(int step=0;!t.resolved();++step) {
        if(step>=432)throw std::runtime_error("rollout");
        int p=t.turn;
        const auto& h=g.hands[p];
        auto acts=candidates(h,t.level,t.top);
        auto a=step<depth?sweep::follow(t,h,acts,model):quick(t,h,acts);
        if(!step && t.trick==start && p==after && a.kind==Single && a.strength(t.level)<=10)v.cheap=1;
        if(t.trick==start && p==ally && a.n && !a.bomb())v.handoff=1;
        if(t.trick==start && (p&1)!=(actor&1) && h.n==a.n)v.blocked=1;
        if(t.trick==start+1 && t.leader<0)v.lead=p==actor?1:p==ally?.75:-1;
        g.step(a);
    }
    int score=t.score(actor);
    v.value=utility(score,tag);v.first=score>0;v.grade=score/3.;
    v.mate=t.order[0]==ally;
    return v;
}
struct Advisor {
    reading::Live live;
    ReplyRisk replyRisk;
    explicit Advisor(const std::string& path):live("core"),replyRisk(path) {}
    Test propose(const Table& t,const Hand& h,const History& log,const reading::Query& q,
                 const Move& ref,int owner) const {
        Test test;auto& opts=test.options;
        auto tag=test.tag=scene(t,h,q,ref,owner);
        opts.push_back({ref,{}});
        if(tag==Skip)return test;
        const int me=t.turn,ally=partner(me),next=t.next(me),solo=t.finished?partner(t.order[0]):-1;
        auto add=[&](const Move& m) {
            if(std::none_of(opts.begin(),opts.end(),[&](auto& c){return c.m.same(m);}))opts.push_back({m,{}});
        };
        const bool pair=tag==PairCost;
        const bool last=tag==Survive || tag==Trap;
        if(pair) {
            if(q.original.kind==Pass || (q.original.kind==Single && h.rank[q.original.key]==1))add(q.original);
            Move cheap;
            for(auto& m:candidates(h,t.level,t.top))if(m.kind==Single && h.rank[m.key]==1 &&
                !m.count(wild(t.level)) && m.strength(t.level)<=10 &&
                (!cheap.n || m.strength(t.level)<cheap.strength(t.level)))cheap=m;
            add(cheap);add({});
            test.unseen=std::none_of(log.begin(),log.end(),[&](auto& x){return x.seat==next;});
        } else {
            add(q.original);
            for(auto& opt:q.candidates)if(opts.size()<4)add(opt.m);
            if(last) {
                auto all=candidates(h,t.level,t.top);
                if(t.leader>=0)add({});
                if(t.leader<0 && tag==Trap && t.left[ally]<=6) {
                    Move send;
                    for(auto& m:all)if(!m.bomb() && m.n==t.left[ally] &&
                       (!send.n || m.strength(t.level)<send.strength(t.level)))send=m;
                    if(send.n)add(send);
                }
                if(h.n<=10 && opts.size()<6) {
                    Move best;
                    for(auto& m:all)if(m.n && h.n-m.n<=6 && h.n>m.n) {
                        Hand rest=h;rest.apply(m);
                        if(!declarations(rest,t.level).empty() && (!best.n || m.strength(t.level)>best.strength(t.level)))best=m;
                    }
                    if(best.n)add(best);
                }
            }
        }
        if(opts.size()<2)return test;
        const auto& bot=live.advisor.bot;
        reading::Beliefs b(live.advisor.readout,t,h,log);
        bool canSolve=last && Three::fits(t);
        int count=canSolve?12:pair?8:12;
        auto samples=sweep::worlds(bot.model,t,h,log,count);
        double weight=0,solved=0;
        for(int i=0;i<int(samples.size());++i) {
            auto& a=samples[i];
            double w=b.weight(a,t);weight+=w;
            if(canSolve) {
                Three game(t,a);
                double result[8]{};
                for(int j=0;j<int(opts.size()) && !game.stopped;++j)
                    result[j]=game.after(t,opts[j].m)==(tag==Survive);
                if(!game.stopped) {
                    for(int j=0;j<int(opts.size());++j)opts[j].x[4]+=w*result[j];
                    ++test.solved;solved+=w;
                }
            }
            for(auto& c:opts) {
                auto& x=c.x;
                auto y=continueDeal({t,a},c.m,tag,bot.model.reply,i%4?12:0);
                x[1]+=w*y.value;x[2]+=w*y.first;x[3]+=w*y.grade;
                x[5]+=w*y.mate;x[6]+=w*y.blocked;x[7]+=w*y.lead;x[8]+=w*y.cheap;x[9]+=w*y.handoff;
            }
        }
        Layout layout(h,t.level);
        for(auto& c:opts) {
            auto& x=c.x;auto& m=c.m;
            for(int j=1;j<=9;++j)x[j]/=j==4?(solved?solved:1.):weight;
            if(test.solved<6)x[4]=0;
            x[10]=test.solved>=6?x[1]:0;
            x[11]=!m.n;x[12]=m.bomb();x[13]=m.count(wild(t.level));
            x[14]=m.n && !m.bomb()?m.strength(t.level)/16.:0;
            x[15]=m.n*.2;
            Hand rest=h;rest.apply(m);
            x[16]=rest.n<=7 && !declarations(rest,t.level).empty();
            x[17]=layout.cost(rest);x[18]=m.n && !m.bomb() && returnPlay(rest,m,t.level).n;
            x[19]=t.leader==ally && !m.n;
            x[20]=m.n && !m.bomb() && t.left[ally]==m.n;
            x[21]=m.n && !m.bomb() && (t.left[me^1]==m.n || t.left[me^3]==m.n);
            x[22]=m.same(q.original);
            x[23]=m.kind==Single && h.rank[m.key]==2;
            x[24]=t.left[ally]?b.could(b.p[ally],m,t,ally):0;
            if(solo>=0 && solo!=me) {
                x[25]=b.could(b.p[solo],m,t,solo);
                x[26]=x[25]*b.p[solo][reading::Out];x[27]=!m.n && t.leader==solo;
                x[28]=m.n && t.left[solo]==m.n && !m.bomb();
            } else if(solo==me) {
                x[25]=b.could(b.p[next],m,t,next);
                x[26]=x[25]*b.p[next][reading::Out];x[27]=t.leader>=0 && !m.n;x[28]=x[16] && m.bomb();
            }
            if(pair) {
                const auto& f=b.x[next];
                x[25]=replyRisk.risk(t,h,f,m);x[26]=x[25]*b.p[next][reading::Many];
                x[27]=x[25]*(f[64]>0);x[28]=x[25]*test.unseen;
                x[29]=x[23]*test.unseen;x[30]=x[23]*(f[64]>0);
                x[31]=x[23]*b.p[next][reading::Many];
                x[32]=x[23]*b.p[next][reading::Small];
                x[33]=x[23]*(h.n<=10);
                x[34]=x[23]*(m.strength(t.level)>=14);
                x[35]=x[23]*(f[110]>0);
            } else {
                x[29]=x[16]*x[14];x[30]=x[16]*x[7];x[31]=x[9]*x[20];
                x[32]=x[7]*x[17];x[33]=x[21]*x[14];x[34]=x[20]*x[14];
                x[35]=x[16]*x[6];
            }
        }
        auto baseline=opts[0].x;
        for(auto& c:opts)for(int j=0;j<K;++j)c.x[j]-=baseline[j];
        for(int j=1;j<int(opts.size());++j)opts[j].x[0]=1;
        return test;
    }
};
}
