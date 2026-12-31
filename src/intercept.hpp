// Stopping an opponent who is about to go out.
#pragma once
#include "weights.hpp"
#include "sweep_io.hpp"
#include "ace.hpp"

namespace intercept {
using namespace gd;
enum Role { Close, Race, Keep, Raise, None };
constexpr int F=56;
using Row=std::array<double,F>;
struct Choice {
    Move m;
    Row x{};
};
struct Offer {
    Role tag=None;
    int solved=0;
    std::vector<Choice> list;
};
struct Model {
    Row w[None]{};
    double cut[None]{};
    explicit Model(const std::string& path) {
        LocalWeights f(path);std::string type;
        if(!(f>>type) || type!="GDI2")throw std::runtime_error("invalid policy");
        for(int k=0;k<None;++k) {
            if(!(f>>cut[k]) || !std::isfinite(cut[k]) || cut[k]<0 || cut[k]>100)throw std::runtime_error("threshold");
            sweep::Models::read(f,w[k]);
        }
        if(f>>type)throw std::runtime_error("trailing fields");
    }
    double score(const Offer& o,int k) const {
        const auto& x=o.list[k].x;
        return std::inner_product(x.begin(),x.end(),w[o.tag].begin(),0.);
    }
    int select(const Offer& o) const {
        if(o.tag==None || o.list.size()<2)return 0;
        double best=cut[o.tag];int index=0;
        for(int j=1;j<int(o.list.size());++j) {
            auto value=score(o,j);
            if(value>best){best=value;index=j;}
        }
        return index;
    }
};

struct Anchor {
    reading::Query q;
    Move reader,ace;
};
inline Anchor base(const escort::Ace& bot,const Table& t,const Hand& h,const History& hist,
                   const Styles& past,int owner) {
    auto q=bot.bot.live.advisor.decision(t,h,hist,past,owner,true);
    auto ref=bot.bot.live.choose(t,h,q),m=ref;
    if(owner>=0 && escort::scene(t,h,q,m,owner)<escort::PairCost) {
        auto test=bot.bot.propose(t,h,hist,q,m,owner);
        if(int k=bot.scores.select(test))m=test.options[k].m;
    }
    return {std::move(q),ref,m};
}
inline bool natural(const Move& m,const Hand& h,int level) {
    return m.kind==Single && h.rank[m.key]==2 && m.key>=9 && m.key<=14 && m.key!=level;
}
inline bool cheap(const Move& m,const Hand& h,int level) {
    return !m.n || (m.kind==Single && h.rank[m.key]==1 && m.strength(level)<10);
}
struct Signal {
    bool unseen=true;
    int led=0,followed=0,vsOther=0,vsPartner=0;
    double recent=0,declined=0;
    Signal(const History& hist,int next,int level) {
        double w=1;
        for(auto it=hist.rbegin();it!=hist.rend();++it)if(it->seat==next) {
            unseen=false;
            if(it->played.kind==Single && it->played.strength(level)<=10) {
                bool lead=it->leader<0;
                if(lead)++led;else ++followed;
                recent+=(lead?1.:.6)*w;
            } else if(!it->played.n && it->target.kind==Single && it->target.strength(level)<10) {
                if(it->leader==partner(next))++vsPartner;
                else {++vsOther;declined+=w;}
            }
            w*=.70;
        }
    }
};
inline Role area(const Table& t,const Hand& h,const Move& m,int owner,const Signal& s) {
    if(t.resolved() || t.finished>=2 || m.n==h.n)return None;
    const int me=t.turn;
    bool defend=owner>=0 && (me&1)!=owner;
    if(t.finished==1)return defend && (t.order[0]&1)==owner?Close:None;
    int danger=std::min(t.left[me^1],t.left[me^3]);

    if(defend && danger<=5 && (t.leader<0 || t.leader%2==owner || danger<=2))return Race;
    if(reading::area(t,owner)!=reading::Stop || t.left[t.next(me)]<2 || h.n<5)return None;
    if(natural(m,h,t.level))return Keep;
    if(!cheap(m,h,t.level) || s.unseen || (!s.led && !s.followed) || s.declined>.74 ||
       (t.leader==partner(me) && t.left[t.leader]<=8))return None;
    return Raise;
}
inline double value(Role tag,int grade) {
    if(tag==Close)return grade>=-1?1:0;
    if(tag==Race)return -.70*(grade<=-2)+.23*(grade>0)+.05*grade;
    return .25*grade+.50*(grade>0);
}
struct Trace {
    double utility=0,grade=0,head=0,denied=0,ally=0,enemy=0,small=0,back=0,control=0,feed=0;
};
inline Trace rollout(Game g,const Move& m,Role tag,const sweep::ReplyRow& w,int depth) {
    auto& t=g.table;
    int me=t.turn,ally=partner(me),next=t.next(me),trick=t.trick;
    Trace x;
    g.step(m);
    for(int i=0;!t.resolved();++i) {
        if(i>=432)throw std::logic_error("runaway simulation");
        const int p=t.turn;
        auto& h=g.hands[p];
        auto legal=candidates(h,t.level,t.top);
        auto a=i<depth?sweep::follow(t,h,legal,w):quick(t,h,legal);
        if(!i && p==next && t.trick==trick && a.kind==Single && a.strength(t.level)<=10)x.small=1;
        if(t.trick==trick) {
            if(p==me && a.n && !a.bomb())x.back=1;
            if(p==ally && a.n && !a.bomb())x.feed=1;
            if(a.n==h.n) {
                if((me&1)!=(p&1))x.enemy=1;
                if(p==ally)x.ally=1;
            }
        }else if(t.trick==trick+1 && t.leader<0)x.control=p==me?1:p==ally?.75:-1;
        g.step(a);
    }
    int z=t.score(me);
    x.utility=value(tag,z);x.grade=z;x.head=z>0;x.denied=z>=-1;
    return x;
}
struct Bot {
    escort::Ace live;
    Offer propose(const Table& t,const Hand& h,const History& log,int owner,const Anchor& q) const {
        Offer o;
        int me=t.turn,next=t.next(me),mate=partner(me),lv=t.level;
        const auto& ref=q.ace;
        Signal s(log,next,lv);
        o.tag=area(t,h,ref,owner,s);
        if(o.tag==None)return o;
        o.list.push_back({ref});
        auto add=[&](Move a) {
            if(o.list.size()<7 && a.n!=h.n && (a.n || t.leader>=0) &&
                std::none_of(o.list.begin(),o.list.end(),[&](auto& b){return b.m.same(a);}))o.list.push_back({a});
        };
        auto moves=candidates(h,lv,t.top);
        bool pair=o.tag>=Keep;
        if(o.tag==Keep) {
            Move low;
            for(auto& m:moves)if(m.n && cheap(m,h,lv) && m.strength(lv)<ref.strength(lv) &&
                     (!low.n || low.strength(lv)>m.strength(lv)))low=m;
            if(low.n)add(low);
            add({});
        } else if(o.tag==Raise) {
            Move low;
            for(auto& m:moves)if(natural(m,h,lv) && m.key<=12 &&
                    (!low.n || m.key<low.key))low=m;
            if(!low.n)return o;
            add(low);
        } else {
            const int solo=t.finished?partner(t.order[0]):-1;
            Move pass,feed,exit,low,block,bomb;
            int danger=solo>=0?solo:(t.left[me^1]<=t.left[me^3]?me^1:me^3);
            auto smaller=[&](const Move& a,const Move& b){return !b.n || a.strength(lv)<b.strength(lv);};
            for(auto& m:moves)if(m.n && m.n<h.n) {
                if(m.bomb()) {if(smaller(m,bomb))bomb=m;}
                else {
                    if(m.n==t.left[mate] && m.n<=6 && smaller(m,feed))feed=m;
                    if(m.n!=t.left[danger] && (m.n>low.n || (m.n==low.n && smaller(m,low))))low=m;
                    if(t.leader>=0 && (!block.n || m.strength(lv)>block.strength(lv)))block=m;
                }
                if(h.n<=9 && h.n-m.n<=6 && (!exit.n || m.n>exit.n || (m.n==exit.n && smaller(m,exit)))) {
                    auto rest=h;rest.apply(m);
                    if(!declarations(rest,lv).empty())exit=m;
                }
            }
            if(t.leader>=0)add(pass);
            if(feed.n)add(feed);
            if(exit.n)add(exit);
            if(low.n)add(low);
            if(block.n && t.left[danger]<=3)add(block);
            if(bomb.n && t.left[danger]<=5)add(bomb);
            add(q.reader);add(q.q.original);
            for(auto& c:q.q.candidates)if(o.list.size()<5)add(c.m);
        }
        if(o.list.size()<2)return o;
        const auto& advisor=live.bot.live.advisor;
        reading::Beliefs bel(advisor.readout,t,h,log);
        const auto& w=advisor.bot.model.reply;
        int danger=t.finished?partner(t.order[0]):(t.left[me^1]<=t.left[me^3]?me^1:me^3);
        bool exact=o.tag==Close && escort::Three::fits(t);
        const int count=exact?16:pair?8:12;
        auto worlds=sweep::worlds(advisor.bot.model,t,h,log,count);
        double total=0,solved=0;
        for(int i=0;i<int(worlds.size());++i) {
            const auto& a=worlds[i];
            double weight=bel.weight(a,t);total+=weight;
            if(exact) {
                escort::Three tree(t,a,5800);
                int z[7]{};
                for(size_t j=0;j<o.list.size() && !tree.stopped;++j)z[j]=!tree.after(t,o.list[j].m);
                if(!tree.stopped) {
                    for(size_t j=0;j<o.list.size();++j)o.list[j].x[11]+=weight*z[j];
                    ++o.solved;solved+=weight;
                }
            }
            for(auto& c:o.list) {
                auto& x=c.x;
                auto r=rollout({t,a},c.m,o.tag,w,i%4?15:0);
                double v[]={r.utility,r.grade/3.,r.head,r.denied,r.ally,r.enemy,r.small,r.back,r.control,r.feed};
                for(int j=0;j<10;++j)x[j+1]+=weight*v[j];
            }
        }
        Layout cost(h,lv);
        for(auto& c:o.list) {
            auto& x=c.x;auto& m=c.m;Hand rest=h;rest.apply(m);
            for(int i=1;i<=10;++i)x[i]/=total;
            x[11]=o.solved>=8?x[11]/solved:0;
            x[12]=o.solved>=8?x[1]:0;
            x[13]=cost.cost(rest);
            x[14]=!m.n;x[15]=m.bomb();x[16]=m.n*.2;
            x[17]=m.n && !m.bomb()?m.strength(lv)/16.:0;
            x[18]=m.n && returnPlay(rest,m,lv).n;
            x[19]=rest.n<=7 && !declarations(rest,lv).empty();
            x[20]=m.count(wild(lv));x[21]=!m.n && t.leader==mate;
            x[22]=bel.could(bel.p[mate],m,t,mate);
            x[23]=m.n && t.left[mate]==m.n && !m.bomb();
            x[24]=m.n && t.left[danger]==m.n && !m.bomb();
            x[25]=bel.could(bel.p[danger],m,t,danger);
            if(!pair) {
                x[26]=x[25]*bel.p[danger][reading::Out];
                x[27]=!m.n && t.leader==danger;
                x[28]=x[5]*x[23];x[29]=x[6]*(t.left[danger]<=2);
                x[30]=x[9]*x[19];x[31]=x[19]*x[17];x[32]=x[19]*x[15];
                x[33]=x[14]*(t.passes>=1);x[34]=x[21]*(t.left[mate]<=3);
                x[35]=x[24]*(t.left[danger]<=2);x[36]=x[17]*x[24];
                x[37]=x[15]*(t.left[danger]<=2);x[38]=x[15]*bel.p[danger][reading::Out];
                x[39]=x[10]*bel.p[mate][reading::Out];x[40]=x[9]*x[23];x[41]=x[1]*x[19];
                x[42]=m.same(q.reader);x[43]=x[9]*x[15];x[44]=x[15]*(t.leader==mate);
                x[45]=x[10]*(t.left[mate]<=4);x[46]=x[6]*bel.p[danger][reading::HighOut];
                x[47]=x[25]*(t.next(me)==danger);
            } else {
                double split=natural(m,h,lv);
                double risk=live.bot.replyRisk.risk(t,h,bel.x[next],m);
                x[26]=split;x[27]=risk;x[28]=split*s.unseen;
                x[29]=split*(s.led>0);x[30]=split*(s.followed>0);
                x[31]=split*(s.vsOther>0);x[32]=split*(s.vsPartner>0);
                x[33]=split*std::min(s.recent,1.);x[34]=split*std::min(s.declined,1.);
                x[35]=risk*bel.p[next][reading::Many];x[36]=risk*(s.led>0);
                x[37]=risk*(s.vsOther>0);x[38]=split*(m.key>=13);
                x[39]=split*x[18];x[40]=split*(h.n<=10);
                x[41]=risk*x[18];x[42]=split*bel.p[next][reading::Small];
                x[43]=split*bel.p[next][reading::Many];
                x[44]=split*(t.left[next]<=6);x[45]=x[18]*x[8];
                x[46]=risk*x[8];x[47]=split*(t.leader==mate);
            }
        }
        Row baseline=o.list[0].x;
        for(auto& c:o.list)for(int j=0;j<F;++j)c.x[j]-=baseline[j];
        for(size_t j=1;j<o.list.size();++j) {
            auto& x=o.list[j].x;x[0]=1;
            if(pair) {
                const int sign=o.tag==Keep?-1:1;
                const bool returns=o.tag==Keep?baseline[18]>0:baseline[18]+x[18]>0;
                x[48]=sign*(x[13]*sign>=.5);x[49]=sign*returns;
                x[50]=x[13]*(s.led>0);x[51]=x[13]*returns;
                x[52]=x[27]*returns;x[53]=x[27]*std::min(s.declined,1.);
                x[54]=x[13]*s.unseen;x[55]=x[27]*std::min(s.recent,1.);
            }else{
                x[48]=std::max(0.,x[13]);x[49]=x[1]*(t.leader==mate);
                x[50]=x[1]*(t.left[danger]<=2);x[51]=x[6]*(t.leader==mate);
                x[52]=x[9]*(t.left[mate]<=3);x[53]=x[1]*(t.leader<0);
                x[54]=x[6]*(t.leader<0);x[55]=x[19]*(t.left[danger]<=2);
            }
        }
        return o;
    }
};
}
