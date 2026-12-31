// cardreading: chances that a seat still holds a bomb, a single exit and similar features.
// replies: how the other seats are expected to answer a play.
#pragma once
#include "weights.hpp"
#include "network_player.hpp"
#include "neural_impl.hpp"
#include <memory>
#include <iomanip>
namespace cardreading {
using namespace gd;
constexpr int Old=reading::F,F=240,K=24,Hidden=32;
enum Extra { Joker=16,Red,Wild,Level,TopPair,Whole,Near,FlushReady };
using Input=std::array<float,F>;
using Target=std::array<float,K>;
using Unit=std::array<float,Hidden>;

struct Pool {
    int n=0,left[4]{},stock[17]{},fixed[4][17]{},wc=0;
    Pool(const Table& t,const Hand& own) {
        for(int r=2;r<=16;++r)stock[r]=(r<15?8:2)-own.rank[r]-t.shown.rank[r];
        wc=2-own.count[wild(t.level)]-t.shown.count[wild(t.level)];
        for(int s=0;s<4;++s)if(s!=t.turn) {
            int c=t.received[s];
            left[s]=t.left[s];
            if(c>=0){int r=rankOf(c);--stock[r];++fixed[s][r];--left[s];wc-=c==wild(t.level);}
            n+=left[s];
        }
    }
};

inline float none(int total,int avail,int k) {
    if(!avail || !k)return 1;
    if(total-avail<k)return 0;
    float z=1;
    for(int j=0;j<avail;++j)z*=float(total-k-j)/(total-j);
    return z;
}
inline Input readout(const Table& t,const Hand& own,const History& log,int p) {
    Input x{};
    auto q=reading::read(t,own,log,p);
    std::copy(q.begin(),q.end(),x.begin());
    const int lv=t.level,n=t.left[p];
    Pool a(t,own);
    float any[17]{};
    int visible[17]{};
    for(int r=2;r<=16;++r) {
        int v=power(r,lv),available=a.stock[r];
        visible[r]=t.shown.rank[r]+own.rank[r];
        if(t.ceiling[p]<v)available=r==lv?a.wc:0;
        any[r]=a.fixed[p][r]?1:1-none(a.n,available,a.left[p]);
        x[110+r]=available/(r>=15?2.f:8.f);
        x[127]+=float(a.fixed[p][r] && v>=14);
        x[128]+=float(a.fixed[p][r] && v<=10);
        x[129]+=(available==0 && v<=10)*.2f;
        x[130]+=(available>=4)*.1f;
        x[131]+=(available>=6)*.2f;
        x[132]+=(t.shown.rank[r]==0)*.1f;
        x[133]+=any[r]*.1f;
        if(v>=12)x[134]+=any[r]*.2f;
    }
    x[135]=any[16];x[136]=any[15];x[137]=any[lv];
    x[138]=1-none(a.n,a.wc,a.left[p]);x[139]=any[14];
    x[140]=float(visible[5]+visible[10])/16;
    for(int v=1;v<=10;++v) {
        float z=1;int blocked=0;
        for(int j=0;j<5;++j){float g=any[wrapAce(v+j)];z*=g;blocked+=g==0;}
        x[141]+=z;x[142]=std::max(x[142],z);x[143]+=.1f*(blocked==0);
    }
    x[144]=t.ceiling[p]<=15;x[145]=t.left[partner(p)]/27.f;
    x[146]=t.left[p^1]/27.f;x[147]=t.left[p^3]/27.f;
    x[148]=t.left[p^2]<=4;x[149]=std::min(t.left[p^1],t.left[p^3])<=4;
    x[150]=t.left[t.turn]/27.f;x[151]=((p-t.turn+4)%4)==1;
    x[152]=t.leader==partner(p);x[153]=t.top.bomb();
    x[154]=n<=10;x[155]=n==4 || n==5 || n==6;
    x[156]=n<=3;x[157]=t.tribute && t.received[p]==53;
    x[158]=(a.stock[15]+a.stock[16])*.25f;x[159]=a.n*.0125f;
    Move last;bool firstLead=true;
    int led[11]{},runs=0,houses=0,declined[11]{},tricks=0;
    bool waitingRun=false;
    for(auto& e:log) {
        if(e.seat!=p)continue;
        auto& m=e.played;
        bool open=e.leader<0,ally=e.leader==partner(p);
        int k=m.kind,v=m.strength(lv);
        for(int j=208;j<224;++j)x[j]*=.72f;
        if(m.n) {
            if(open) {
                if(firstLead) {
                    x[160]=k==Single && v<=10;x[161]=k==Pair && v<=10;
                    x[162]=k==Triple;x[163]=k==FullHouse;x[164]=k==Straight;
                    x[165]=k==Pairs || k==Triples;x[166]=m.bomb();x[167]=k==Single && v>10;
                    firstLead=false;
                }
                ++led[k];++tricks;
                if(last.n && last.kind==m.kind)x[168]=1;
                if(last.bomb()){x[169]=1;x[170]=v<=10;x[171]=m.bomb();}
                if(last.kind==Single && last.key==16)x[172]=1;
                x[173]=k==Pair && led[Pair]>=2;
                x[174]=k==Single && led[Single]>=2;
            }
            runs+=k==Straight;houses+=k==FullHouse;
            if(k==FullHouse) {
                x[175]=1;
                if(power(m.aux,lv)>=12)x[176]=1;
                if(v<=9)x[177]=1;
            }
            if(k==Straight){x[178]=1;x[179]=std::max(x[179],float(m.key==14));}
            if(k==Pair && v>=13)x[180]=1;
            if(k==Single && v>=15)x[181]=1;
            if(k==Single && m.key==16)x[182]=1;
            if(m.bomb()) {
                x[183]=1;
                if(!open && e.target.bomb() && !ally)x[184]=1;
                if(waitingRun && !open && !ally)x[185]=1;
                x[186]+=m.kind==Flush;x[187]+=v>=500;
                x[188]+=!open && !e.target.bomb() && e.target.strength(lv)<=10;
            }
            if(m.count(wild(lv))) {
                ++x[189];x[190]+=m.bomb();x[191]+=m.kind==FullHouse;
                x[192]+=m.kind==Straight || m.kind==Pairs;
            }
            x[193]+=!open && ally && !m.bomb();
            x[194]+=!open && !ally && !m.bomb() && v-e.target.strength(lv)>=4;
            x[195]+=open && k==Single && v>=7 && v<=11;
            x[196]+=open && k==Pair && v>=10;
            x[197]+=open && k==Triple;
            x[198]+=open && k==FullHouse;
            x[199]+=open && k==Straight;
            waitingRun=k==Straight && open && v<=10;
            x[207+std::min(k,8)]+=open?1:.5f;
            last=m;
        } else {
            int typ=std::min(int(e.target.kind),8),value=e.target.strength(lv);
            if(!ally) {
                ++declined[typ];
                x[215+typ]+=value<=10?1:.42f;
                x[200]+=typ==Single && value>=11 && value<=14;
                x[201]+=typ==Pair && value>=10 && value<=13;
                x[202]+=e.target.bomb();x[203]+=e.closing;x[204]+=e.leaderOut;
                x[205]+=waitingRun && typ==Straight;
            }
            waitingRun=false;
        }
        if(!open && !ally) {
            int typ=std::min(int(e.target.kind),8),value=e.target.strength(lv);
            if(typ<=6 && value<=10)x[223+typ]=1;
            if((!k || m.bomb()) && typ<=6 && value<=10)x[229+typ]=1;
        }
    }
    x[206]=tricks*.25f;x[207]=led[Pair]>=2;
    x[236]=declined[1]>=2;x[237]=declined[2]>=2;x[238]=runs && houses;
    x[239]=led[Single]>=2;
    for(int j=Old;j<F;++j)x[j]=std::min(x[j],3.f);
    return x;
}

struct Dense {
    std::array<Unit,F> first{};
    std::array<Target,Hidden> last{};
    Target bias{};
    Target eval(const Input& x,Unit& a,int limit=F) const {
        a.fill(0);
        for(int i=0;i<limit;++i)if(x[i])for(int j=0;j<Hidden;++j)a[j]+=x[i]*first[i][j];
        Target y=bias;
        for(int j=0;j<Hidden;++j) {
            if(a[j]<0)a[j]*=.06f;
            for(int k=0;k<K;++k)y[k]+=a[j]*last[j][k];
        }
        for(auto& v:y)v=1.f/(1.f+std::exp(-std::clamp(v,-18.f,18.f)));
        return y;
    }
    void load(const std::string& name) {
        LocalWeights in(name);std::string key;
        if(!(in>>key) || key!="GDRELAY1")throw std::runtime_error("reader");
        for(auto& r:first)sweep::Models::read(in,r);
        for(auto& r:last)sweep::Models::read(in,r);
        sweep::Models::read(in,bias);
        if(in>>key)throw std::runtime_error("reader length");
    }
};

constexpr int R=52;
using Coef=std::array<float,R>;
using Board=std::array<std::array<float,18>,4>;
struct Ranks {
    int lv,self,available[18]{},slots[4]{},gift[4]{};
    Coef x[4][18]{};
    Ranks(const Table& t,const Hand& h,const History& log):lv(t.level),self(t.turn) {
        Pool pool(t,h);
        for(int r=2;r<=16;++r)available[r]=pool.stock[r];
        available[lv]-=pool.wc;available[17]=pool.wc;
        for(int s=0;s<4;++s)if(s!=self){
            int c=t.received[s];
            gift[s]=c<0?0:c==wild(lv)?17:rankOf(c);
            if(!(slots[s]=pool.left[s]))continue;
            int n=t.left[s];float rec=1;
            for(auto e=log.rbegin();e!=log.rend();++e)if(e->seat==s) {
                const auto& a=e->played;const auto& b=e->target;
                bool lead=e->leader<0,ally=e->leader==partner(s);
                int v=a.strength(lv),w=b.strength(lv);
                for(int r=2;r<=17;++r)if(available[r]){
                    auto& z=x[s][r];
                    int p=r==17?15:power(r,lv);
                    bool high=p>=14,low=p<=10;
                    if(!lead && b.kind<=FullHouse && p>w) {
                        int i=b.kind==Single?0:b.kind==Pair?1:2;
                        if(!a.n) {
                            z[(ally?3:0)+i]+=rec;z[6+i]+=!ally;
                            z[9+i]+=!ally && e->closing;
                            z[12+i]+=!ally && high;
                            z[15+i]+=!ally && low;
                        } else if(a.bomb())z[18+i]+=rec;
                        else if(p<v)z[21+i]+=rec;
                    }
                    if(!a.n)continue;
                    if(a.kind==Single && lead) {
                        z[24]+=p<v;z[25]+=low;z[26]+=high;z[27]+=r==16;
                    }
                    if(a.kind==Pair && lead) {z[28]+=p<v;z[29]+=high;}
                    if(a.kind==Straight){z[30]+=low;z[31]+=high;}
                    if(a.kind==FullHouse){z[32]+=high;z[33]+=p<power(a.aux,lv);}
                    if(a.bomb()){z[34]+=high;z[35]+=low;}
                    if((a.kind==Single || a.kind==Pair) && a.key==r)z[36+int(lead)]+=rec;
                }
                for(int i=0;i<a.n;++i){
                    int r=a.cards[i]==wild(lv)?17:rankOf(a.cards[i]);
                    auto& z=x[s][r];z[38]+=1;z[39]+=rec;z[40]+=a.bomb();
                    z[41]+=a.kind==Straight;z[42]+=a.kind==Single;
                    z[43]+=a.kind==Pair;z[44]+=a.kind==FullHouse && r==a.aux;
                    z[45]+=n<=8;z[46]+=power(r,lv)>=14;
                    if(r>2 && r<=14)x[s][r-1][47]+=1;
                    if(r<14)x[s][r+1][47]+=1;
                }
                rec*=.81f;
            }
            for(int r=2;r<=17;++r) {
                auto& z=x[s][r];
                z[48]=gift[s]==r;z[49]=(n<=6 && power(r,lv)>=14);
                z[50]=float(n)*available[r]/100;z[51]=float(n)*(r==17)/15;
                for(auto& v:z)v=std::min(3.f,v);
                if(r!=17 && power(r,lv)>t.ceiling[s])z[51]=-1;
            }
        }
    }
    Board project(const Coef& w,const std::array<bool,4>& people={},const Coef* other=nullptr) const {
        Board a{};
        for(int s=0;s<4;++s)if(slots[s])for(int r=2;r<=17;++r)
            if(available[r] && x[s][r][51]>=0)
                a[s][r]=slots[s]*std::exp(std::clamp(float(dot(people[s] && other?*other:w,x[s][r])),-6.f,6.f));
        for(int loop=0;loop<100;++loop){
            for(int r=2;r<=17;++r)if(available[r]){
                float sum=a[0][r]+a[1][r]+a[2][r]+a[3][r];
                if(!(sum>0))throw std::logic_error("infeasible public rank");
                float scale=available[r]/sum;
                for(auto& seat:a)seat[r]*=scale;
            }
            float err=0;
            for(int s=0;s<4;++s)if(slots[s]){
                float total=std::accumulate(a[s].begin()+2,a[s].end(),0.f);
                if(!(total>0))throw std::logic_error("infeasible public seat");
                err=std::max(err,std::fabs(total-slots[s]));
                float scale=slots[s]/total;
                for(auto& u:a[s])u*=scale;
            }
            if(err<.0001f)break;
        }
        for(int s=0;s<4;++s)if(gift[s])a[s][gift[s]]+=1;
        return a;
    }
    int count(const Hand& h,int r) const {
        return r==17?h.count[wild(lv)]:h.rank[r]-(r==lv?h.count[wild(lv)]:0);
    }
};
inline Coef loadRanks(const std::string& path) {
    LocalWeights in(path);Coef w{};sweep::Models::read(in,w);
    if(!(in>>std::ws).eof())throw std::logic_error("rank length");
    return w;
}

struct Outcome {
    double value=0,z=0,first=0,pass=0,lose=0,take=0,exit=0,link=0,
        chain=0,keep=0,net=0,enemy=0,enemyOut=0,enemyChain=0,back=0,bomb=0,small=0,handoff=0;
    int p,m,trick;
    explicit Outcome(const Table& t):p(t.turn),m(partner(p)),trick(t.trick){}
    void observe(const Table& t,const Move& a) {
        int s=t.turn;bool rival=(s^p)&1;
        if(t.trick==trick) {
            if(s==m && a.n && !a.bomb()) {
                take=1;exit=a.n==t.left[s];
                small=small || (a.kind==Single && a.strength(t.level)<=10);
            }
            if(s==m && a.bomb())bomb=1;
            if(s==p && a.n && !a.bomb())back=1;
            if(rival && a.n==t.left[s])enemyOut=1;
        }
        if(t.trick==trick+1 && t.leader<0) {
            handoff=s==m;enemy=rival;link=take && handoff && !bomb;
            chain=link && a.n==t.left[s];
        }
        if(t.trick==trick+2 && t.leader<0){
            keep=handoff && s==m;chain=chain || (link && keep);
            enemyChain=enemy && rival;
        }
    }
};

struct Forecast {
    Ranks r;
    Board even,count;
    Target y[4]{};
    reading::Chance simple[4]{};
    Forecast(const Table& t,const Hand& h,const History& log,const Dense& net,const Coef& w,const reading::Reader& past,
             const std::array<bool,4>& human={},const Dense* humanNet=nullptr,const Coef* humanRanks=nullptr)
        :r(t,h,log),even(r.project({})),count(r.project(w,human,humanRanks)) {
        for(int i=0;i<4;++i)if(i!=t.turn && t.left[i]){
            Unit u;auto x=readout(t,h,log,i);
            y[i]=(human[i] && humanNet?*humanNet:net).eval(x,u);
            reading::Features q;std::copy_n(x.begin(),Old,q.begin());
            simple[i]=reading::predict(past.base,q,reading::Static);
        }
    }
};
struct Player {
    Dense reader;
    Coef ranks=loadRanks("context/bot-ranks.txt");
    reading::Reader past{"core/read.txt"};
    Player(){reader.load("context/bot.txt");}
    Forecast forecast(const Table& t,const Hand& h,const History& log) const {
        return Forecast(t,h,log,reader,ranks,past);
    }
};
}
namespace replies {
using namespace gd;
constexpr int H1=160,H2=64;

using Vec=std::vector<float>;
static void byPower(Vec& x,const Hand& h,int lv){
    float a[18][5]{};int w=h.count[wild(lv)];
    for(int r=2;r<=16;++r){int n=h.rank[r]-(r==lv?w:0),p=power(r,lv);if(n)a[p][std::min(n,4)-1]=1,a[p][4]=n/4.f;}
    for(int p=2;p<18;++p)for(float v:a[p])x.push_back(v);
    x.push_back(w==1);x.push_back(w==2);
}
static void kindHot(Vec& x,const Move& m,int lv){for(int k=0;k<=Rocket;++k)x.push_back(m.kind==k);
    x.push_back(m.n?(m.bomb()?m.strength(lv)/1000.f:m.strength(lv)/17.f):0);}
static void state(Vec& x,const Table& t,const Hand& h,const History& log){
    x.clear();int lv=t.level,me=t.turn;byPower(x,h,lv);
    for(int r=2;r<=16;++r)x.push_back((( r<15?8:2)-h.rank[r]-t.shown.rank[r])/8.f);
    for(int d=0;d<4;++d){int p=(me+d)%4,n=t.left[p];x.push_back(n/27.f);x.push_back(n==0);x.push_back(n==1);x.push_back(n==2);
        x.push_back(n>=1&&n<=5);x.push_back(n>=1&&n<=10);x.push_back(t.leader==p);x.push_back(t.order[0]==p);x.push_back(t.order[1]==p);}
    kindHot(x,t.top,lv);x.push_back(t.leader<0);x.push_back(t.passes/2.f);x.push_back(t.finished==1);x.push_back(t.finished==2);x.push_back(lv/14.f);
    float plays[4][11]{},low[4][4]{},pass[4][6]{};Move last[4],lead[4];
    for(auto&e:log){int d=(e.seat-me+4)%4;if(e.played.n){plays[d][e.played.kind]+=.25f;last[d]=e.played;if(e.leader<0)lead[d]=e.played;
            if(e.played.kind<=Pair)low[d][(e.played.kind==Pair)*2+(e.played.strength(lv)>=11)]+=.25f;}
        else if(e.target.n){bool ally=e.leader==partner(e.seat);int k=e.target.bomb()?2:e.target.kind==Single?0:1;pass[d][ally*3+k]+=.25f;}}
    for(int d=0;d<4;++d){for(float v:plays[d])x.push_back(v);for(float v:low[d])x.push_back(v);for(float v:pass[d])x.push_back(v);kindHot(x,last[d],lv);kindHot(x,lead[d],lv);}
}
static void action(Vec& x,const Table& t,const Hand& h,const Choice& c){
    x.clear();auto f=choice::features(t,h,c);x.insert(x.end(),f.begin(),f.end());kindHot(x,c.move,t.level);
    Hand rest=h;rest.apply(c.move);byPower(x,rest,t.level);x.push_back(rest.n/27.f);x.push_back(c.move.aux/16.f);
}
struct Net{int S=0,A=0;Vec ws,wa,b1,w2,b2,w3,lin;
    std::vector<Vec*> all(){return{&ws,&wa,&b1,&w2,&b2,&w3,&lin};}
    void init(int s,int a){S=s;A=a;ws.assign(S*H1,0);wa.assign(A*H1,0);b1.assign(H1,0);w2.assign(H1*H2,0);b2.assign(H2,0);w3.assign(H2,0);lin.assign(A,0);}
};
struct Work{Vec s,a[400],z1,h1[400],h2[400];};

inline Net loadNet(const char* f){LocalWeights in(f,std::ios::binary);int s=0,a=0;in.read((char*)&s,4);in.read((char*)&a,4);if(!in || s!=330 || a!=172)throw std::runtime_error("invalid reply network");Net w;w.init(s,a);for(auto*v:w.all())in.read((char*)v->data(),v->size()*4);if(!in)throw std::runtime_error("net");return w;}

inline std::vector<double> logits(const Net& w,const Table& t,const Hand& h,const History& log,const std::vector<Choice>& list){
    static thread_local Work k;state(k.s,t,h,log);Vec base(w.b1);
    for(int i=0;i<w.S;++i)if(float v=k.s[i]){const float*r=&w.ws[i*H1];for(int j=0;j<H1;++j)base[j]+=v*r[j];}
    std::vector<double> y;Vec a,h1,h2;
    for(auto&c:list){action(a,t,h,c);h1=base;double o=0;
        for(int i=0;i<w.A;++i)if(float v=a[i]){const float*r=&w.wa[i*H1];for(int j=0;j<H1;++j)h1[j]+=v*r[j];o+=v*w.lin[i];}
        h2=w.b2;for(int j=0;j<H1;++j)if(h1[j]>0){const float*r=&w.w2[j*H2];float v=h1[j];for(int m=0;m<H2;++m)h2[m]+=v*r[m];}
        for(int m=0;m<H2;++m)if(h2[m]>0)o+=h2[m]*w.w3[m];y.push_back(o);}
    return y;
}

using namespace gd;
using X=std::array<double,40>;
using Matrix=std::vector<X>;
constexpr auto dir="context/";
inline double dot(const X& a,const X& b){return std::inner_product(a.begin(),a.end(),b.begin(),0.);}
inline int cls(const Move& m){return m.bomb()?2:m.n?1:0;}
inline int minimum(const Table& t){
    int n=28;
    for(int v:t.left)if(v)n=std::min(n,v);
    return n;
}

inline Matrix features(const Table& t,const Hand& h,const History& log,const Styles& past,int owner,
                       const std::vector<Choice>& opts,const std::vector<double>& a,const std::vector<double>& b){
    int p=t.turn,m=p^2,k=t.top.kind;
    bool ally=t.leader==m;
    int danger=std::min(t.left[p^1],t.left[p^3]);
    auto stats=profiles(log,t.level,past)[p];
    double lay=0,blocked=0,low=0,kind=0,ran=0,bombs=0;
    for(auto& e:log)if(e.seat==p){
        lay*=.84;blocked*=.84;low*=.84;kind*=.84;ran*=.84;bombs*=.84;
        if(e.played.n){
            low+=e.leader<0 && e.played.kind==Single && e.played.strength(t.level)<=10;
            kind+=e.played.kind==k;ran+=e.played.kind==Straight;
            bombs+=e.played.bomb();
        }else{
            lay+=e.leader==m;
            blocked+=e.leader!=m && e.target.kind==k && e.target.strength(t.level)<=12;
        }
    }
    double ma=*std::max_element(a.begin(),a.end()),mb=*std::max_element(b.begin(),b.end());
    Matrix rows(opts.size());
    for(size_t j=0;j<opts.size();j++){
        auto& move=opts[j].move;auto& x=rows[j];int c=cls(move);
        x[0]=std::max(-9.,a[j]-ma);x[1]=std::max(-9.,b[j]-mb);
        x[2]=a[j]==ma;x[3]=b[j]==mb;
        if(!c)continue;
        int o=c==1?4:19;
        x[o]=1;x[o+1]=ally;x[o+2]=danger<=5;x[o+3]=t.left[m]<=5;
        x[o+4]=h.n<=5;x[o+5]=t.top.bomb();x[o+6]=t.top.kind==Single;
        x[o+7]=adjustment(stats,ally)*6;x[o+8]=lay*.6;x[o+9]=blocked*.6;
        x[o+10]=kind*.6;x[o+11]=low;x[o+12]=ran;x[o+13]=bombs;
        x[o+14]=(stats[Bombs]-.08*stats[Challenges])/(stats[Challenges]+12.)*8;
        x[34]=move.n==h.n;x[35]=move.count(wild(t.level));x[36]=!move.bomb() && move.strength(t.level)>=15;
        x[37]=!move.bomb() && move.kind==Single && h.rank[move.key]>1;
        x[38]=move.bomb() && owner==(p&1);x[39]=move.bomb() && owner==1-(p&1);
    }
    return rows;
}
inline std::vector<double> prob(const Matrix& M,const X& w){
    std::vector<double> a;for(auto& x:M)a.push_back(dot(w,x));
    double s=0,b=*std::max_element(a.begin(),a.end());
    for(auto& x:a)s+=(x=std::exp(x-b));
    for(auto& x:a)x/=s;
    return a;
}
inline X load(const char* path){
    LocalWeights f(std::string(dir)+path);X x;
    for(auto& v:x)if(!(f>>v)||!std::isfinite(v))throw std::runtime_error("read model");
    return x;
}
struct Reply {
    Net human=loadNet("context/people.net");
    X w=load("reply.txt");

    std::vector<double> distribution(const Table& t,const Hand& h,const History& l,const Styles& past,
                 int owner,const std::vector<Choice>& opts,const std::vector<double>& a)const{
        return prob(features(t,h,l,past,owner,opts,a,replies::logits(human,t,h,l,opts)),w);
    }
};

constexpr int tags[]={reading::Power,cardreading::Whole,cardreading::Near,reading::Small};
using Hx=std::array<double,22>;
inline Hx shape(const cardreading::Forecast& f,const Table& t,const History& l,int s){
    Hx x{};int n=t.left[s];
    x[0]=1;
    for(int i=0;i<4;i++){
        double p=std::clamp(double(f.y[s][tags[i]]),.003,.997);
        x[i+1]=std::log(p/(1-p))*.5;
    }
    x[5]=n<4;x[6]=n==4;x[7]=n==5;x[8]=n==6;x[9]=n/10.;
    x[10]=t.leader==s;x[11]=t.leader==(s^2);x[12]=t.level==14;
    x[13]=t.finished>0;x[14]=t.left[s^2]<=5;
    for(auto& e:l)if(e.seat==s){
        for(int i=15;i<22;i++)x[i]*=.82;
        const auto& m=e.played;
        x[15]+=m.bomb();x[16]+=m.kind==Straight;x[17]+=m.kind==FullHouse;
        x[18]+=!m.n && e.leader==(s^2);
        x[19]+=!m.n && e.leader!=(s^2) && !e.target.bomb();
        x[20]+=e.leader<0 && m.kind==Single && m.strength(t.level)<=10;
        x[21]+=m.count(wild(t.level));
    }
    return x;
}
struct Adjust {
    Hx w[4]{};
    Adjust(){
        LocalWeights file(std::string(dir)+"shapes.txt");
        for(auto& row:w)for(auto& x:row)if(!(file>>x) || !std::isfinite(x))throw std::runtime_error("shape weights");
    }
    double pred(const Hx& x,int k)const{
        double y=2*x[k+1]+std::inner_product(x.begin(),x.end(),w[k].begin(),0.);
        return 1/(1+std::exp(-y));
    }
    void apply(cardreading::Forecast& f,const Table& t,const History& l)const{
        for(int s=0;s<4;s++)if(s!=t.turn && t.left[s]>=2 && t.left[s]<=10){
            Hx x=shape(f,t,l,s);
            for(int k=0;k<4;k++)f.y[s][tags[k]]=.2*f.y[s][tags[k]]+.8*pred(x,k);
        }
    }
};

using Facts=std::array<int,4>;
inline Facts facts(const Hand& h,int lv) {
    Facts f{};
    for(int r=2;r<=10;r++)if(r!=lv && h.rank[r]==1)f[3]=1;
    auto moves=candidates(h,lv);
    for(auto& m:moves){
        f[0]|=m.bomb();
        if(m.n==h.n)f[1]=f[2]=1;
    }
    if(!f[2])for(auto& m:moves){
        Hand rest=h;rest.apply(m);
        if(!declarations(rest,lv).empty()){f[2]=1;break;}
    }
    return f;
}
inline void valid(const Table& t,const Hand& h,const Allocation& a){
    for(int s=0;s<4;s++){
        if(a[s].n!=t.left[s] || (t.received[s]>=0 && !a[s].count[t.received[s]]))throw std::logic_error("pin/size");
        for(int c=0;c<54;c++)if(a[s].count[c]>int(t.received[s]==c) && !sweep::exchangeAllowed(t,s,c))
            throw std::logic_error("ceiling");
    }
    if(h.count!=a[t.turn].count)throw std::logic_error("own hand changed");
    for(int c=0;c<54;c++){
        int n=t.shown.count[c];for(auto& b:a)n+=b.count[c];
        if(n!=2)throw std::logic_error("inventory");
    }
}

inline bool propose(Allocation& a,const Table& t,int s,int tag,Random& rng){
    Hand supply=a[s];int n=t.left[s];
    for(int j=0;j<4;j++)if(j!=t.turn && j!=s && t.left[j]){
        for(int c=0;c<54;c++)if(sweep::exchangeAllowed(t,s,c))
            supply.add(c,a[j].count[c]-int(t.received[j]==c));
    }
    auto opts=candidates(supply,t.level);
    if(opts.empty())return false;
    rng.shuffle(opts.data(),int(opts.size()));
    int tried=0;
    for(auto& m:opts){
        if(m.n>n || (tag==0 && !m.bomb()) || (tag==1 && m.n!=n) ||
           (tag==2 && (m.n>=n || m.n*2<n)))continue;
        if(++tried>20)break;
        Hand goal;goal.apply(m,1);
        if(tag==2){
            Hand rest=supply;rest.apply(m);
            auto other=candidates(rest,t.level);
            int count=0;Move p;
            for(auto& b:other)if(b.n==n-m.n && !rng.below(++count))p=b;
            if(!count)continue;
            goal.apply(p,1);
        }
        int pin=t.received[s];if(pin>=0 && !goal.count[pin])goal.add(pin);
        if(goal.n>n)continue;
        auto b=a;bool ok=true;
        for(int c=0;c<54 && ok;c++)while(b[s].count[c]<goal.count[c]) {
            int src=-1,out=-1,seen=0;
            for(int j=0;j<4;j++)if(j!=s && j!=t.turn && b[j].count[c]>(t.received[j]==c))
                for(int f=0;f<54;f++)if(b[s].count[f]>goal.count[f] && sweep::exchangeAllowed(t,j,f) && !rng.below(++seen)){
                    src=j;out=f;
                }
            if(src<0){ok=false;break;}
            b[s].add(c);b[src].add(c,-1);b[s].add(out,-1);b[src].add(out);
        }
        if(ok && facts(b[s],t.level)[tag]){a=b;return true;}
    }
    return false;
}
struct Posterior {
    std::vector<Allocation> worlds;
    std::vector<double> weight;
    std::vector<bool> replaced;
    explicit Posterior(const std::vector<Allocation>& original,const Table& t,const Hand& h,
                       const History& l,const cardreading::Player& reader)
        :worlds(original),weight(original.size(),1),replaced(original.size(),false){
        int n=int(worlds.size());if(n<2)return;
        Random rng{viewSeed(t,h)^0x4b9a0cd7194bfULL};
        auto f=reader.forecast(t,h,l);static const Adjust adjust;adjust.apply(f,t,l);std::vector<int> seats;
        for(int k=1;k<=3;k++){int s=(t.turn+k)%4;if(t.left[s]>=2 && t.left[s]<=10)seats.push_back(s);}
        std::vector<std::array<Facts,4>> state(n);
        for(int i=0;i<n;i++)for(int s:seats)state[i][s]=facts(worlds[i][s],t.level);

        int added=0;std::vector<int> order(n);std::iota(order.begin(),order.end(),0);rng.shuffle(order.data(),n);
        for(int k:{0,1,2})for(int s:seats){
            if((k==0 && t.left[s]<4) || (k==2 && t.left[s]<4))continue;
            double q=f.y[s][tags[k]];
            if(q<.045)continue;
            int have=0;for(auto& row:state)have+=row[s][k];
            int need=std::min(7,int(std::ceil(q*30)))-have,fail=0;
            for(int j=0;j<n && added<n/4 && need>0 && fail<3;j++){
                int i=order[j];
                if(replaced[i] || state[i][s][k])continue;
                if(!propose(worlds[i],t,s,k,rng)){fail++;continue;}
                replaced[i]=true;++added;--need;
                for(int r:seats)state[i][r]=facts(worlds[i][r],t.level);
            }
        }
        for(int i=0;i<n;i++){
            if(replaced[i])valid(t,h,worlds[i]);
            double z=0;
            for(int s=0;s<4;s++)if(s!=t.turn && t.left[s]){
                for(int r=2;r<=17;r++)if(int c=f.r.count(worlds[i][s],r))
                    z+=c*std::log((f.count[s][r]+.18)/(f.even[s][r]+.18));
            }
            weight[i]=std::exp(std::clamp(.24*z,-.8,.8));
        }

        for(int round=0;round<4;round++)for(int k:{3,2,1,0})for(int s:seats){
            double pos=0,sum=0;
            for(int i=0;i<n;i++){pos+=state[i][s][k]*weight[i];sum+=weight[i];}
            if(pos<=1e-9 || pos>=sum-1e-9)continue;
            double p=pos/sum,q=std::clamp(double(f.y[s][tags[k]]),.008,.992);
            double step=k==3?.38:k==2?.44:.60;
            double a=std::pow(q/p,step),b=std::pow((1-q)/(1-p),step);
            for(int i=0;i<n;i++)weight[i]=std::clamp(weight[i]*(state[i][s][k]?a:b),.05,11.);
        }
        double sum=std::accumulate(weight.begin(),weight.end(),0.);
        for(auto& w:weight)w=.075+.925*w*n/sum;
    }
};
}

namespace cardreading {
inline bool spends(const Hand& h,int lv,const Move& a){
    if(!a.n)return false;
    if(a.bomb())return true;
    Hand left=h;left.apply(a);
    for(int r=2;r<=14;r++)if(h.rank[r]>=4 && left.rank[r]<4)return true;
    return neural::flushes(h,lv)>neural::flushes(left,lv);
}
}

namespace replies {
}
