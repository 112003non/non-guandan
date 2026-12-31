// Fights over single cards: taking the lead, answering, keeping a pair together or splitting it.
#pragma once
#include "weights.hpp"
#include "tempo_count.hpp"
#include "intercept_player.hpp"

namespace tempo {
enum Role { Attack,Defense,Retain,Split,Skip };
constexpr int F=68;
using Row=std::array<double,F>;
struct Choice { Move m;Row x{}; };
struct Offer {
    Role tag=Skip;
    std::vector<Choice> moves;
    double count=0,above=0,prior=0,played=0;
};
inline Role area(const Table& t,const Hand& h,int owner,const Move& old) {
    if(t.finished || old.n==h.n || h.n<2)return Skip;
    int p=t.turn,m=partner(p),n=t.next(p),low=std::min(t.left[p^1],t.left[p^3]);

    if(owner>=0) {
        if(owner==(p&1) && (t.left[m]<=6 || (low<=4 && std::min(h.n,t.left[m])<=10)))return Attack;
        if(owner!=(p&1) && (low<=6 || (low<=9 && t.left[m]<=5)))return Defense;
    }
    if(reading::area(t,owner)!=reading::Stop || t.left[n]<=1 || h.n<5)return Skip;
    if(intercept::natural(old,h,t.level))return Retain;
    if(!intercept::cheap(old,h,t.level) || (t.leader==m && t.left[m]<=8))return Skip;
    for(int v=9;v<=13;++v)if(v!=t.level && v>t.top.key && h.rank[v]==2)return Split;
    return Skip;
}
inline double utility(Role tag,int score) {
    if(tag==Attack)return .72*(score>=2)+.21*(score>0)+.04*score;
    if(tag==Defense)return -.55*(score<=-2)+.39*(score>0)+.045*score;
    return .26*score+.44*(score>0);
}
struct Roll {
    double value=0,net=0,first=0,pass=0,give=0,partnerFirst=0,partnerSafe=0,allyExit=0,
           enemyExit=0,allyTurn=0,selfTurn=0,allyTake=0,small=0,back=0,enemyBomb=0;
};
inline Roll rollout(Game g,const Move& root,Role role,const sweep::ReplyRow& w,int depth) {
    const auto& t=g.table;
    int p=t.turn,m=partner(p),n=t.next(p),trick=t.trick;
    Roll a;
    g.step(root);
    for(int i=0;!t.resolved();++i) {
        if(i>=432)throw std::logic_error("runaway simulation");
        int s=t.turn;
        auto& h=g.hands[s];auto legal=candidates(h,t.level,t.top);
        auto k=i<depth?sweep::follow(t,h,legal,w):quick(t,h,legal);
        if(t.trick==trick) {
            if(!i && s==n && k.kind==Single && k.strength(t.level)<=10)a.small=1;
            if(k.n==h.n && !t.finished) {
                if(s==m)a.allyExit=1;
                if((s^p)&1)a.enemyExit=1;
            }
            if(s==m && k.n && !k.bomb())a.allyTake=1;
            if(s==p && k.n && !k.bomb())a.back=1;
            if(((s^p)&1) && k.bomb())a.enemyBomb=1;
        }
        if(t.trick==trick+1 && t.leader<0) {
            a.allyTurn=s==m;a.selfTurn=s==p;
        }
        g.step(k);
    }
    int z=t.score(p);
    a.value=utility(role,z);a.net=z/3.;a.first=z>0;
    a.pass=z>=2;a.give=z<=-2;a.partnerFirst=t.order[0]==m;
    a.partnerSafe=z>0 && z!=1;
    return a;
}
inline bool cleanReturn(const Hand& h,const Move& move,int lv) {
    if(move.kind!=Single)return false;
    for(int r=2;r<=16;++r)
        if(h.rank[r]==1 && power(r,lv)>move.strength(lv) && (r!=lv || !h.count[wild(lv)]))return true;
    return false;
}
struct Model {
    Row weights[Skip]{};
    double cuts[Skip]{};
    explicit Model(const std::string& file) {
        LocalWeights f(file);std::string header;
        if(!(f>>header) || header!="GDTEMPO1")throw std::runtime_error("bad model");
        for(int i=0;i<Skip;++i) {
            if(!(f>>cuts[i]) || !std::isfinite(cuts[i]) || cuts[i]<0 || cuts[i]>100)
                throw std::runtime_error("threshold");
            sweep::Models::read(f,weights[i]);
        }
        if(f>>header)throw std::runtime_error("extra parameters");
    }
    double score(const Offer& o,int i) const {
        auto& x=o.moves[i].x;
        return std::inner_product(x.begin(),x.end(),weights[o.tag].begin(),0.);
    }
    int best(const Offer& o) const {
        if(o.tag==Skip || cuts[o.tag]>=100)return 0;
        double best=cuts[o.tag];int pick=0;
        for(int j=1;j<int(o.moves.size());++j) {
            double z=score(o,j);
            if(z>best){best=z;pick=j;}
        }
        return pick;
    }
};

struct Player {
    intercept::Live base;
    Counter ranks;

    std::array<bool,4> human{};
    explicit Player(const std::string& file):ranks(file){}
    const sweep::Models& prior() const {return base.bot.live.bot.live.advisor.bot.model;}
    Offer propose(const Table& t,const Hand& h,const History& hist,int owner,const Move& old) const {
        Offer o;
        o.tag=area(t,h,owner,old);
        if(o.tag==Skip)return o;
        int me=t.turn,m=partner(me),n=t.next(me),other=me^3;
        if(other==n)other=me^1;
        int d=t.left[n]<=t.left[other]?n:other;
        int danger=t.left[d],lv=t.level;
        const bool pair=o.tag>=Retain;
        auto add=[&](Move v) {
            if((v.n || t.leader>=0) && v.n<h.n && o.moves.size()<7 &&
                std::none_of(o.moves.begin(),o.moves.end(),[&](auto& c){return c.m.same(v);}))
                o.moves.push_back({v});
        };
        add(old);
        auto all=candidates(h,lv,t.top);
        if(all.size()<2)return o;
        auto lower=[&](const Move& v,const Move& prev){return !prev.n || v.strength(lv)<prev.strength(lv);};
        if(pair) {
            Move low,mid,high;
            for(auto& a:all)if(a.kind==Single) {
                if(intercept::cheap(a,h,lv) && a.key<old.key && lower(a,low))low=a;
                if(intercept::natural(a,h,lv) && a.key<=13 && (!old.n || a.key>old.key)) {
                    if(lower(a,mid))mid=a;
                    if(a.key>=10 && lower(a,high))high=a;
                }
            }
            if(o.tag==Retain) {if(low.n)add(low);add({});}
            else {if(mid.n)add(mid);if(high.n)add(high);}
        } else {
            Move feed,block,bomb,avoid,exit,passToMate;
            double best=-1e9;
            for(auto& a:all)if(a.n && a.n<h.n) {
                if(a.bomb()){if(lower(a,bomb))bomb=a;}
                else {
                    if(a.n==t.left[m] && lower(a,feed))feed=a;
                    if(a.n!=danger && (!avoid.n || a.n>avoid.n || (a.n==avoid.n && lower(a,avoid))))avoid=a;
                    if(t.leader>=0 && (!block.n || a.strength(lv)>block.strength(lv)))block=a;

                    if(t.left[m]<=8 && a.n<=t.left[m]) {
                        double v=2.5*(a.n==t.left[m])+1.1*(t.left[m]-a.n<=2)
                            -1.5*(a.n==t.left[n])-.092*a.strength(lv)-.5*a.count(wild(lv));
                        if(v>best){best=v;passToMate=a;}
                    }
                }
                if(h.n<=10 && h.n-a.n<=6 && (!exit.n || a.n>exit.n || (a.n==exit.n && lower(a,exit)))) {
                    Hand rest=h;rest.apply(a);
                    if(!declarations(rest,lv).empty())exit=a;
                }
            }
            if(t.leader>=0)add({});
            for(auto a:{feed,exit,avoid,block,bomb,passToMate})if(a.n)add(a);
        }
        if(o.moves.size()<2)return o;
        auto& advisor=base.bot.live.bot.live.advisor;
        auto signals=intercept::Signal(hist,n,lv);
        reading::Beliefs b(advisor.readout,t,h,hist);
        int v=t.top.kind==Single?t.top.strength(lv):0;
        auto est=ranks.predict(t,h,hist,n,v,human[n]?1.:0.);
        o.count=est[2].count;o.above=est[2].above;o.prior=est[0].count;o.played=est[1].count;
        auto ally=ranks.predict(t,h,hist,m,v,human[m]?1.:0.);
        auto worlds=sweep::worlds(prior(),t,h,hist,pair?8:16);
        double total=0;
        for(int i=0;i<int(worlds.size());++i) {
            const auto& a=worlds[i];
            double weight=b.weight(a,t);
            double evidence=0;
            for(int r=2;r<=10;++r)if(r!=lv) {
                auto shift=[&](bool y,double x,double z) {
                    if(!y){x=1-x;z=1-z;}
                    return std::log((x+.06)/(z+.06));
                };
                evidence+=.42*shift(a[n].rank[r]==1,est[2].rank[r],est[0].rank[r]);
                evidence+=.28*shift(a[m].rank[r]==1,ally[2].rank[r],ally[0].rank[r]);
            }
            weight*=std::exp(std::clamp(evidence,-1.25,1.25));
            total+=weight;
            for(auto& c:o.moves) {
                auto y=rollout({t,a},c.m,o.tag,prior().reply,i%4?14:0);
                double values[]={y.value,y.net,y.first,y.pass,y.give,y.partnerFirst,y.allyExit,
                    y.enemyExit,y.allyTurn,y.selfTurn,y.allyTake,y.small,y.back,y.enemyBomb};
                for(int j=0;j<14;++j)c.x[j+1]+=weight*values[j];
            }
        }
        Layout layout(h,lv);
        for(auto& c:o.moves) {
            auto& x=c.x;auto& a=c.m;
            for(int j=1;j<=14;++j)x[j]/=total;
            Hand left=h;left.apply(a);
            x[15]=layout.cost(left);
            x[16]=!a.n;x[17]=a.bomb();x[18]=a.n*.2;x[19]=a.n && !a.bomb()?a.strength(lv)/17.:0;
            x[20]=a.count(wild(lv));x[21]=returnPlay(left,a,lv).n>0;
            x[22]=left.n<=7 && !declarations(left,lv).empty();
            x[23]=!a.n && t.leader==m;
            x[24]=a.n && a.n==t.left[m] && !a.bomb();
            x[25]=a.n && a.n==danger && !a.bomb();
            x[26]=b.could(b.p[m],a,t,m);x[27]=b.could(b.p[n],a,t,n);
            x[28]=b.could(b.p[other],a,t,other);
            if(pair) {
                double cut=intercept::natural(a,h,lv);
                int target=a.n?a.key:v;
                double higher=0;
                for(int r=target+1;r<=10;++r)higher+=est[2].rank[r];
                x[29]=cut;x[30]=higher;x[31]=cut*o.count*.5;x[32]=cut*o.above;
                x[33]=cut*(o.count-o.prior);x[34]=cut*(o.count-o.played);
                x[35]=cut*(est[2].above-est[0].above);x[36]=cut*est[2].any;
                x[37]=cut*signals.unseen;x[38]=cut*(signals.led>0);x[39]=cut*(signals.followed>0);
                x[40]=cut*(signals.vsOther>0);x[41]=cut*(signals.vsPartner>0);
                x[42]=cut*std::min(1.,signals.recent);x[43]=cut*std::min(1.,signals.declined);
                x[44]=cut*(a.key>=13);x[45]=cut*(t.left[n]<=6);x[46]=cut*(h.n<=10);
                x[47]=cut*x[21];x[48]=cut*cleanReturn(left,a,lv);
                x[49]=base.bot.live.bot.replyRisk.risk(t,h,b.x[n],a);
                x[50]=x[49]*o.above;x[51]=x[49]*x[21];x[52]=x[49]*(signals.led>0);
                x[53]=x[12]*o.above;x[54]=cut*(t.leader==m);
                x[55]=x[13]*x[21];x[56]=x[21]*higher;x[57]=cut*ally[2].count*.5;
            } else {
                x[29]=x[24]*b.p[m][reading::Out];x[30]=x[25]*b.p[d][reading::Out];
                x[31]=x[7]*(t.left[m]<=3);x[32]=x[8]*(danger<=3);
                x[33]=x[25]*(n==d);x[34]=x[23]*(t.left[m]<=3);
                x[35]=x[17]*(danger<=3);x[36]=x[17]*(t.leader==m);
                x[37]=x[16]*(t.leader==d);x[38]=x[17]*x[22];
                x[39]=x[19]*x[24];x[40]=x[19]*x[25];x[41]=x[10]*x[22];
                x[42]=x[9]*(t.left[m]<=4);x[43]=x[11]*(t.left[m]<=4);
                x[44]=x[3]*(t.leader<0);x[45]=x[3]*(t.leader==m);
                x[46]=x[3]*(danger<=2);x[47]=x[3]*(t.left[m]<=2);
                x[48]=x[24]*x[27];x[49]=x[26]*(1-x[27]);
                x[50]=x[1]*x[22];x[51]=x[19]*x[22];
                x[52]=x[1]*(t.leader==d);x[53]=x[1]*(t.left[m]<=3);
                x[54]=x[3]*x[17];x[55]=x[16]*(t.passes>=1);
                x[56]=x[27]*(t.left[n]==a.n);x[57]=x[28]*(t.left[other]==a.n);
                x[58]=x[26]*ally[2].count*.5;
                x[59]=x[27]*o.count*.5;x[60]=x[12]*o.above;
                x[61]=x[7]*x[24];x[62]=x[8]*x[25];x[63]=x[11]*x[9];
                x[64]=x[17]*(t.left[m]<=3);x[65]=x[1]*(t.leader<0);
                x[66]=x[1]*(danger<=3);x[67]=x[16]*b.p[m][reading::HighOut];
            }
        }
        auto z=o.moves[0].x;
        for(auto& c:o.moves)for(int j=0;j<F;++j)c.x[j]-=z[j];
        for(size_t j=1;j<o.moves.size();++j) {
            auto& x=o.moves[j].x;x[0]=1;
            if(pair){
                double cost=x[15]*x[29];
                double back=o.tag==Split?x[21]+z[21]:z[21];
                x[58]=x[15]*o.above;x[59]=x[15]*back;
                x[60]=x[15]*(signals.led>0);x[61]=x[15]*signals.unseen;
                x[62]=x[29]*(cost>=.5);x[63]=x[29]*back*o.above;
                x[64]=x[29]*back*(cost>=.5);x[65]=x[30]*std::max(0.,cost);
                x[66]=x[49]*back;x[67]=x[49]*signals.declined;
            }
        }
        return o;
    }
};
}
