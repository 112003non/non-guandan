// Special situations: feed partner, block an opponent, protect the lead.
#pragma once
#include "weights.hpp"
#include "reading.hpp"

namespace reading {
enum Scene { Send, Stop, Secure, Deny, Attack, Prevent, Duel, None };
constexpr int D=40;
using Row=std::array<double,D>;
struct Adjust {
    std::array<Row,Duel> w{};
    std::array<double,Duel> cap{};
    bool solve=false;
    void load(const std::string& file) {
        LocalWeights in(file);std::string tag;int enabled;
        if(!(in>>tag>>enabled) || tag!="GDRD1" || (enabled!=0 && enabled!=1))throw std::runtime_error("reading policy");
        solve=enabled;
        for(int j=0;j<Duel;++j) {
            if(!(in>>cap[j]) || cap[j]<0 || cap[j]>3 || !std::isfinite(cap[j]))throw std::runtime_error("policy cap");
            sweep::Models::read(in,w[j]);
        }
        if(in>>tag)throw std::runtime_error("trailing scores");
    }
};
inline Scene area(const Table& t,int owner) {
    if(t.resolved())return None;
    const int me=t.turn,mate=partner(me);
    if(t.finished==2)return Duel;
    const bool ace=owner>=0 && t.level==14;
    if(t.finished)return ace && owner==(t.order[0]&1)?((me&1)==owner?Secure:Deny):None;
    if(t.leader<0 && t.left[mate]<=11)return Send;
    if(t.top.kind==Single && t.top.strength(t.level)<10 && t.next(me)!=t.leader &&
       (t.leader!=mate || t.left[mate]>6) && t.passes<2)return Stop;
    if(ace && sweep::Bot::late(t) && (t.left[me]<=7 || t.left[mate]<=7 ||
              t.left[me^1]<=5 || t.left[me^3]<=5))return owner==(me&1)?Attack:Prevent;
    return None;
}

struct Beliefs {
    Chance base[4]{},p[4]{};
    Features x[4]{};
    Beliefs(const Reader& r,const Table& t,const Hand& h,const History& log) {
        for(int s=0;s<4;++s)if(t.left[s] && s!=t.turn) {
            x[s]=read(t,h,log,s);
            p[s]=predict(r.full,x[s]);
            base[s]=predict(r.base,x[s],Static);
        }
    }
    double weight(const Allocation& game,const Table& t) const {
        double e=0;
        for(int s=0;s<4;++s)if(s!=t.turn && t.left[s]) {
            Chance y=truth(game[s],t.level);

            for(int k:{Small,High,Two,Three,House,Run,Power,Out,Many}) {
                double a=p[s][k],b=base[s][k];
                if(!y[k]){a=1-a;b=1-b;}
                e+=std::log((a+.04)/(b+.04))*(k==Out?.56:.25);
            }
        }
        return std::exp(std::clamp(e,-1.6,1.6));
    }
    static double could(const Chance& y,const Move& m,const Table& t,int seat) {
        if(!m.n || m.bomb() || t.left[seat]<m.n)return 0;
        int v=m.strength(t.level);
        double free=std::clamp((17-v)/12.,0.,1.);
        if(t.left[seat]==m.n) {
            double ratio=(m.n==5?(m.kind==Straight?y[Run]:y[House])/(y[Run]+y[House]+.02):
                         m.n==6?(m.kind==Pairs?y[Chain]:y[Plate])/(y[Chain]+y[Plate]+.02):1.);
            return ratio*(v<=8?y[Out]*free:y[HighOut]*std::min(1.,free*1.8));
        }
        if(m.kind==Single)return free*(v<6?y[Loose]:v<10?.45*y[Upper]+.55*y[High]:y[High]);
        if(m.kind==Pair)return free*(v<=9?y[Two]:y[BigTwo]);
        if(m.kind==Triple)return free*y[Three];
        return free*y[House+int(m.kind)-int(FullHouse)];
    }
    static double slip(const Chance& y,int v) {
        if(v>=10)return 0;
        if(v<6)return y[Small]*(5-v)/4.+y[Mid]*(v-1)/4.;
        if(v<9)return ((8-v)*y[Mid]+(v-5)*y[Upper])/3.;
        return .52*y[Upper];
    }
};
struct Change {
    Move m;
    Row x{};
};
struct Query {
    Scene scene=None;
    Move original;
    std::vector<Change> candidates;
    double small=0,delta=0,lead=0;
    int next=-1;
    int choose(const Adjust& a) const {
        if(scene>=Duel || a.cap[scene]<=0)return 0;

        if(scene==Stop && !(small>=.46 && (delta>=.055 || (lead && small>=.58))))return 0;
        int best=0;
        double score=0;
        for(int i=1;i<int(candidates.size());++i) {
            auto& z=candidates[i].x;
            if(scene==Stop && (z[1]<.10 || z[18]>-.10 || (z[22]>0 && (z[23]>0 || z[1]<.25))))continue;
            double v=std::inner_product(a.w[scene].begin()+1,a.w[scene].end(),z.begin()+1,0.);
            v=std::clamp(v,-a.cap[scene],a.cap[scene])+a.w[scene][0]*z[0];
            if(v>score){best=i;score=v;}
        }
        return best;
    }
};

inline Row simulate(Game g,const Move& m,const sweep::ReplyRow& w,int smart) {
    const auto& t=g.table;
    const int me=t.turn,mate=partner(me),trick=t.trick,next=t.next(me),n=t.left[mate];
    Row x{};
    g.step(m);
    for(int i=0;!t.resolved();++i) {
        if(i>=432)throw std::runtime_error("unresolved");
        const int p=t.turn;
        const auto& h=g.hands[p];
        auto legal=candidates(h,t.level,t.top);
        auto a=i<smart?sweep::follow(t,h,legal,w):quick(t,h,legal);
        if(!i && p==next && t.trick==trick && a.kind==Single && a.strength(t.level)<=10)x[9]=1;
        if(p==mate && t.trick==trick && !a.bomb() && a.n) {
            x[7]=1;
            if(a.n==h.n && !t.finished)x[6]=1;
        }
        if(p==mate && t.trick==trick+1 && t.leader<0)x[8]=1;
        if(t.trick==trick && p==mate)x[10]=std::min(1.,(n-h.n+a.n)/4.);
        g.step(a);
    }
    int net=t.score(me);
    x[1]=net;x[2]=net>0?1:-1;x[3]=(net==3)-(net==-3);
    x[4]=net>=2;x[5]=net<=-2;
    x[11]=t.order[0]==mate;
    return x;
}
inline double gap(const sweep::Option& z,const sweep::Row& w) {
    return z.base+std::clamp(std::inner_product(w.begin(),w.end(),z.x.begin(),0.),-.78,.78);
}
struct Advisor {
    sweep::Bot bot;
    sweep::Policy control;
    Reader readout;
    Advisor(const std::string& dir,const std::string& file):
        bot(dir,dir+"/forecast.txt"),readout(file) {control.load(dir+"/finish.txt");}

    Query decision(const Table& t,const Hand& h,const History& log,const Styles& past,int owner,bool explore) const {
        Query q;
        q.scene=area(t,owner);
        auto plan=bot.base.search(t,h,log,past);
        auto offer=bot.evaluate(t,h,log,plan,true);
        q.original=offer.pick(control);
        if(!explore || q.scene>=Duel || q.original.n==h.n || plan.decision.choices.size()<=1 ||
                plan.depth==56)return q;
        const int me=t.turn,mate=partner(me),next=t.next(me);
        const auto s=q.scene;
        Beliefs b(readout,t,h,log);
        q.next=next;q.small=b.p[next][Small];q.delta=q.small-b.base[next][Small];q.lead=b.x[next][64];
        int v=t.top.strength(t.level);
        if(s==Stop && (b.slip(b.p[next],v)<.145 || t.left[next]<2 ||
           (q.original.n && (q.original.kind!=Single || q.original.strength(t.level)>=11))))return q;
        auto& choices=plan.decision.choices;
        auto score=[&](const Move& m) {
            for(auto& z:offer.options)if(z.m.same(m))return gap(z,control.w[offer.stage]);
            return -100.;
        };
        double anchor=score(q.original);
        float incumbent=0;
        for(auto& c:choices)if(c.move.same(q.original))incumbent=c.score;
        auto& options=q.candidates;
        options.push_back({q.original,{}});
        auto add=[&](const Move& m,double d) {
            for(auto& a:options)if(a.m.same(m))return;
            if(s==Stop && m.n && m.kind!=Single)return;
            if(s==Stop && m.n && (h.rank[m.key]>2 || m.count(wild(t.level))))return;
            if(s==Stop && (!m.n || m.strength(t.level)<=std::max(v,q.original.strength(t.level))))return;
            if(d<-(s==Send?.84:s==Stop?.6:1.1))return;
            Change c{m,{}};c.x[0]=std::min(-.001,d);
            options.push_back(c);
        };
        for(auto& c:choices) {
            double d=score(c.move);
            if(d>-90)d-=anchor;
            else d=std::min(-.06,double(c.score-incumbent))-(anchor>-90?.20:0);
            add(c.move,d);
        }
        std::stable_sort(options.begin()+1,options.end(),[](auto& a,auto& b){return a.x[0]>b.x[0];});
        if(options.size()>4)options.resize(4);
        if(s==Stop) {
            Move top;
            for(auto& m:candidates(h,t.level,t.top))
                if(m.kind==Single && h.rank[m.key]==2 && !m.count(wild(t.level)) &&
                   m.strength(t.level)>=9 && m.strength(t.level)<=14 &&
                   (!top.n || top.strength(t.level)>m.strength(t.level)))top=m;
            if(top.n && std::none_of(choices.begin(),choices.end(),[&](auto& c){return c.move.same(top);}))add(top,-.31);
        }
        if(options.size()<2)return q;
        auto samples=sweep::worlds(bot.model,t,h,log,s==Stop?8:s==Send?12:16);
        std::vector<double> weight;double total=0;
        for(auto& a:samples) {weight.push_back(b.weight(a,t));total+=weight.back();}
        for(auto& c:options) {
            auto& x=c.x;const auto& m=c.m;
            for(int i=0;i<int(samples.size());++i) {
                auto y=simulate({t,samples[i]},m,bot.model.reply,i%4==3?0:9);
                for(int j=1;j<=11;++j)x[j]+=y[j]*weight[i]/total;
            }
            bool ordinary=m.n && !m.bomb();
            int strength=m.n?m.strength(t.level):v;
            const auto& hand=b.p[mate];
            double transfer=b.could(hand,m,t,mate),deny=b.could(b.p[next],m,t,next);
            x[12]=transfer;
            x[13]=transfer-b.could(b.base[mate],m,t,mate);
            x[14]=transfer*(1-deny);
            x[15]=transfer*(t.left[mate]==m.n);
            x[16]=deny;
            x[17]=deny-b.could(b.base[next],m,t,next);
            x[18]=s==Stop?b.slip(b.p[next],strength):0;
            x[19]=x[18]-((s==Stop)?b.slip(b.base[next],strength):0.);
            x[20]=x[18]*std::min(1.,q.lead);
            x[21]=x[18]*b.p[next][Many];
            x[22]=m.kind==Single && h.rank[m.key]==2;
            x[23]=x[22] && h.n<=7;
            x[24]=x[22]*b.p[next][Small];
            x[25]=ordinary && strength>=14;
            x[26]=ordinary && t.left[next]==m.n;
            x[27]=m.bomb();x[28]=!m.n;
            x[29]=ordinary?std::clamp((16-strength)/12.,0.,1.):0.;
            x[30]=m.count(wild(t.level));
            x[31]=m.n*.2;
            x[32]=ordinary && t.left[mate]==m.n;
            x[33]=x[32]*x[29];
            x[34]=!m.n && t.leader==mate;
            Hand rest=h;rest.apply(m);
            x[35]=rest.n && rest.n<=6 && !declarations(rest,t.level).empty();
            x[36]=m.kind==Single && h.rank[m.key]==1;
            x[37]=m.kind==Pair && h.rank[m.key]==2;
            x[38]=x[12]*x[7];
            x[39]=!m.n && t.leader>=0 && !t.left[t.leader];
        }
        auto ref=options.front().x;
        for(auto& c:options)for(int j=0;j<D;++j)c.x[j]-=ref[j];
        return q;
    }
};
}
