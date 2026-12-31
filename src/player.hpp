// Relay itself. fast: quick evaluation of the policy networks. seats: weighs each imagined deal by
// how well it explains what every seat has played. grouping: fewest turns needed to empty a small hand.
// relayplayer: estimates how the next seats will respond, and the second look at level Ace.
#pragma once
#include "weights.hpp"
#include "hand_reading.hpp"
#include <map>
#include <unordered_map>
#include <cassert>
using WorkClock=std::chrono::steady_clock;

namespace fast {
using namespace gd;
typedef float Reg __attribute__((vector_size(16)));
typedef float Mem __attribute__((vector_size(16),aligned(4)));
#if defined(__aarch64__)
constexpr int Wide=24;
#else
constexpr int Wide=12;
#endif
struct Term {int i;float v;};
template<int K> inline void block(float* y,const float* w,int n,const Term* x,int count){
    Reg a[K];
    #pragma clang loop unroll(full)
    for(int k=0;k<K;k++)a[k]=*(const Mem*)(y+4*k);
    for(int j=0;j<count;j++){
        const float* r=w+size_t(x[j].i)*n;const Reg v=Reg{}+x[j].v;
        #pragma clang loop unroll(full)
        for(int k=0;k<K;k++)a[k]+=v*Reg(*(const Mem*)(r+4*k));
    }
    #pragma clang loop unroll(full)
    for(int k=0;k<K;k++)*(Mem*)(y+4*k)=a[k];
}

inline void sum(float* y,const float* w,int n,const Term* x,int count){
    int at=0;
    for(;n-at>=4*Wide;at+=4*Wide)block<Wide>(y+at,w+at,n,x,count);
    for(;n-at>=16;at+=16)block<4>(y+at,w+at,n,x,count);
}
constexpr int Hands=97,HumanS=330,HumanA=172,BotS=347,BotA=174,RankAt=88,MaxW=256,MaxN=96;
struct Net {
    int S=0,A=0,w=0,n=0;const float *state=nullptr,*action=nullptr,*b1=nullptr,*mix=nullptr,*b2=nullptr,*out=nullptr,*direct=nullptr;
    Net()=default;
    explicit Net(const neural::Policy& p):S(p.inputs),A(p.features),w(p.wide),n(p.narrow),state(p.state.data()),action(p.action.data()),
        b1(p.bias1.data()),mix(p.mix.data()),b2(p.bias2.data()),out(p.out.data()),direct(p.direct.data()){check(BotS,BotA);}
    explicit Net(const replies::Net& p):S(p.S),A(p.A),w(replies::H1),n(replies::H2),state(p.ws.data()),action(p.wa.data()),
        b1(p.b1.data()),mix(p.w2.data()),b2(p.b2.data()),out(p.w3.data()),direct(p.lin.data()){check(HumanS,HumanA);}
    void check(int s,int a)const{if(S!=s||A!=a||w%16||n%16||w>MaxW||n>MaxN)throw std::runtime_error("fast network shape");}
};
struct Slots {
    int8_t n[18]{};int w=0;
    Slots(const Hand& h,int lv){w=h.count[wild(lv)];for(int r=2;r<=16;r++)n[power(r,lv)]=int8_t(h.rank[r]-(r==lv?w:0));}
};
struct Terms {
    Term x[256];int n=0;
    void add(int i,float v){if(v!=0)x[n++]={i,v};}
    void slot(int at,int p,int c,float s){if(c){add(at+5*(p-2)+std::min(c,4)-1,s);add(at+5*(p-2)+4,s*c/4.f);}}
    void wilds(int at,int w,float s){if(w)add(at+80+w-1,s);}
    void ranks(int at,const Slots& s){for(int p=2;p<18;p++)slot(at,p,s.n[p],1);wilds(at,s.w,1);}
};
inline int flushes(const Hand& h,int lv,int* high){
    const int wc=wild(lv),w=h.count[wc];int n=0;
    for(int s=0;s<4;s++){
        unsigned m=0;for(int r=2;r<=14;r++){int f=face(r,s);if(h.count[f]-(f==wc?w:0)>0)m|=1u<<r;}
        if(m>>14&1)m|=2;
        for(int a=1;a<=10;a++)if(5-__builtin_popcount(m>>a&31)<=w){++n;if(high)*high=std::max(*high,a+4);}
    }
    return n;
}

inline void handTerms(Terms& x,const Net& q,const Table& t,const Hand& h){
    x.n=0;x.ranks(0,Slots(h,t.level));
    for(int r=2;r<=16;r++)x.add(82+r-2,((r<15?8:2)-h.rank[r]-t.shown.rank[r])/8.f);
    if(q.S==BotS){int high=0,n=flushes(h,t.level,&high);if(n){x.add(344,1);x.add(345,std::min(n,6)/6.f);x.add(346,high/14.f);}}
}
struct Turn {alignas(16) float base[MaxW];};
inline void record(Turn& y,const Net& q,const Table& t,const History& log,int owner){
    static thread_local neural::Sparse s;neural::situation(s,t,Hand{},log,owner);
    Term x[BotS];int n=0;const int end=q.S==BotS?344:q.S;
    for(auto [i,v]:s.on)if(i>=Hands&&i<end)x[n++]={i,v};
    std::copy_n(q.b1,q.w,y.base);sum(y.base,q.state,q.w,x,n);
}

inline void scores(double* out,const Net& q,const Turn& turn,const Table& t,const Hand& h,const std::vector<Choice>& list){
    alignas(16) float hand[MaxW],one[MaxW],two[MaxN];Terms x;Term on[MaxW];
    std::copy_n(turn.base,q.w,hand);handTerms(x,q,t,h);sum(hand,q.state,q.w,x.x,x.n);
    const Slots full(h,t.level);x.n=0;x.ranks(RankAt,full);sum(hand,q.action,q.w,x.x,x.n);
    float linear=0;for(int j=0;j<x.n;j++)linear+=x.x[j].v*q.direct[x.x[j].i];
    for(size_t c=0;c<list.size();c++){
        const Move& m=list[c].move;x.n=0;
        const auto f=choice::features(t,h,list[c]);for(int i=0;i<76;i++)x.add(i,f[i]);
        x.add(76+m.kind,1);if(m.n)x.add(87,m.bomb()?m.strength(t.level)/1000.f:m.strength(t.level)/17.f);
        Hand rest=h;rest.apply(m);
        if(m.n){
            const Slots now(rest,t.level);
            for(int p=2;p<18;p++)if(now.n[p]!=full.n[p]){x.slot(RankAt,p,full.n[p],-1);x.slot(RankAt,p,now.n[p],1);}
            if(now.w!=full.w){x.wilds(RankAt,full.w,-1);x.wilds(RankAt,now.w,1);}
        }
        x.add(170,rest.n/27.f);x.add(171,m.aux/16.f);
        if(q.A==BotA)if(int n=flushes(rest,t.level,nullptr)){x.add(172,1);x.add(173,std::min(n,6)/6.f);}
        std::copy_n(hand,q.w,one);sum(one,q.action,q.w,x.x,x.n);
        int k=0;for(int j=0;j<q.w;j++){on[k]={j,one[j]};k+=one[j]>0;}
        std::copy_n(q.b2,q.n,two);sum(two,q.mix,q.n,on,k);
        float s=linear;for(int j=0;j<x.n;j++)s+=x.x[j].v*q.direct[x.x[j].i];
        for(int j=0;j<q.n;j++)s+=std::max(two[j],0.f)*q.out[j];
        out[c]=s;
    }
}
inline std::vector<double> logits(const Net& q,const Table& t,const Hand& h,const History& log,const std::vector<Choice>& list,int owner){
    static thread_local Turn turn;record(turn,q,t,log,owner);std::vector<double> y(list.size());scores(y.data(),q,turn,t,h,list);return y;
}

inline std::vector<double> quick(const neural::Policy& p,const Table& t,const Hand& h,const History& log,const std::vector<Choice>& list,int owner){
    return logits(Net(p),t,h,log,list,owner);
}
}

namespace seats {
using namespace gd;
using handreading::Worlds;
using Key=std::array<uint8_t,54>;
struct KeyHash {size_t operator()(const Key& k)const{uint64_t h=1469598103934665603ULL,w[7]{};std::memcpy(w,k.data(),54);
    for(uint64_t v:w){h^=v;h*=0x9ddfea08eb382d69ULL;h^=h>>32;}return h;}};
inline Key keyOf(const Hand& h){Key k;for(int c=0;c<54;c++)k[c]=h.count[c];return k;}
inline bool same(const Move& a,const Move& b){return a.n==b.n&&(!a.n||(a.kind==b.kind&&a.key==b.key&&a.aux==b.aux));}

struct Record {
    std::vector<Table> tables;std::vector<History> prefix;
    void add(const Table& t,const History& before){tables.push_back(t);prefix.push_back(before);}
};

struct Looker {
    fast::Net bot,person;double floor=.02,keep=.9,drop=6,mix=.3;static constexpr int Pilot=32;
    struct Past {int seat;const Table* t;Move m;Key later;double value=0,cost=0;fast::Turn base,other;std::vector<float> memo;};
    struct Seat {std::unordered_map<Key,int,KeyHash> ids;std::vector<Hand> hands;};
    int ply=-1,people=0;std::array<Seat,4> seat;std::vector<Past> turns;std::vector<int> order;long calls=0,options=0;
    void open(const Table& t,const History& l,const Record& r,int owner,int who){
        ply=t.ply;people=who;turns.clear();order.clear();for(auto& s:seat)s=Seat{};
        for(int p=0;p<4;p++)if(p!=t.turn&&t.left[p]){
            Key later{};
            for(int j=int(l.size())-1;j>=0;j--)if(l[j].seat==p){
                const Move& m=l[j].played;for(int k=0;k<m.n;k++)++later[m.cards[k]];
                turns.push_back({p,&r.tables[j],m,later,0,0,{},{},{}});
                const bool human=people>>p&1;fast::record(turns.back().base,human?person:bot,r.tables[j],r.prefix[j],owner);
                if(human&&mix>0)fast::record(turns.back().other,bot,r.tables[j],r.prefix[j],owner);
            }
        }
    }
    double chance(const Past& e,const Hand& now){
        static thread_local std::vector<double> y;
        Hand h=now;for(int c=0;c<54;c++)for(int k=0;k<e.later[c];k++)h.add(c);
        const auto list=neural::choices(*e.t,h);++calls;options+=1+list.size();
        if(list.size()==1)return same(list[0].move,e.m)?0.:std::log(floor);
        y.resize(list.size());
        auto share=[&](const fast::Net& net,const fast::Turn& base){
            fast::scores(y.data(),net,base,*e.t,h,list);const double hi=*std::max_element(y.begin(),y.end());double all=0,hit=0;
            for(size_t i=0;i<list.size();i++){double v=std::exp(y[i]-hi);all+=v;if(same(list[i].move,e.m))hit+=v;}
            return hit/all;};
        double p=0;
        if(!(people>>e.seat&1))p=share(bot,e.base);
        else p=(1-mix)*share(person,e.base)+(mix>0?mix*share(bot,e.other):0);
        return std::log((1-floor)*p+floor);
    }
    double ask(Past& e,int id){
        auto& s=seat[e.seat];if(e.memo.size()<s.hands.size())e.memo.resize(s.hands.size(),1.f);
        if(e.memo[id]>.5f)e.memo[id]=float(chance(e,s.hands[id]));return e.memo[id];
    }

    template<class More> std::vector<double> operator()(const Worlds& w,const double* beta,More more){
        const int n=int(w.size());std::vector<double> total(n);std::array<std::vector<int>,4> id;
        for(auto& e:turns)if(id[e.seat].empty())id[e.seat].resize(n);
        for(int p=0;p<4;p++)for(size_t i=0;i<id[p].size();i++){
            auto& s=seat[p];auto [it,fresh]=s.ids.try_emplace(keyOf(w[i][p]),int(s.hands.size()));
            if(fresh)s.hands.push_back(w[i][p]);id[p][i]=it->second;}
        if(order.empty()&&!turns.empty()){
            double all=0;std::vector<int> rank;const int k=std::min(Pilot,n);
            for(size_t j=0;j<turns.size();j++){
                rank.push_back(int(j));if(keep>=1)continue;
                auto& e=turns[j];const double b=beta[people>>e.seat&1];const long before=options;double m=0,q=0;
                for(int i=0;i<k;i++)m+=ask(e,id[e.seat][i])/k;
                for(int i=0;i<k;i++){double d=ask(e,id[e.seat][i])-m;q+=d*d/k;}
                e.value=b*b*q;e.cost=double(options-before)+4*k;all+=e.value;
            }
            if(keep<1)std::sort(rank.begin(),rank.end(),[&](int a,int b){return turns[a].value*turns[b].cost>turns[b].value*turns[a].cost;});
            double got=0;for(int j:rank){if(keep<1&&got>=keep*all)break;got+=turns[j].value;order.push_back(j);}
        }
        std::vector<int> live(n);std::iota(live.begin(),live.end(),0);
        for(int j:order){
            if(!more())break;
            auto& e=turns[j];const double b=beta[people>>e.seat&1];double best=-1e300;
            for(int i:live)best=std::max(best,total[i]+=b*ask(e,id[e.seat][i]));
            size_t k=0;for(int i:live){if(total[i]>best-drop)live[k++]=i;else total[i]=-1e9;}live.resize(k);
        }
        return total;
    }
};
struct Player:handreading::Fusion {
    replies::Net peopleNet=replies::loadNet("context/people.net");
    int pool=384;double beta[2]={.3,.2},share=.4;
    const Record* record=nullptr;
    mutable Looker look;mutable WorkClock::time_point begun{};
    Player(){look.bot=fast::Net(core.policy);look.person=fast::Net(peopleNet);core.policy.quick=fast::quick;}
    Player(const Player&)=delete;
    double spent()const{return std::chrono::duration<double>(WorkClock::now()-begun).count();}
    static Worlds redraw(const Worlds& w,std::vector<double> lw,int n,Random rng){
        double mx=*std::max_element(lw.begin(),lw.end()),tot=0;for(auto& x:lw)tot+=(x=std::exp(x-mx));
        Worlds out;out.reserve(n);double step=tot/n,u=rng.unit()*step,acc=0;size_t i=0;
        for(int k=0;k<n;k++){double goal=u+k*step;while(i+1<w.size()&&acc+lw[i]<goal)acc+=lw[i++];out.push_back(w[i]);}
        rng.shuffle(out.data(),n);return out;
    }
    Worlds scenarios(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,int n,uint64_t salt)const override{
        if(t.finished>=2||l.empty())return Fusion::scenarios(t,h,l,past,owner,n,salt);
        if(!record||record->tables.size()!=l.size())throw std::logic_error("record");
        if(look.ply!=t.ply)look.open(t,l,*record,owner,people);
        auto w=prepare(t,h,l,past,owner,pool,salt).draw();
        auto lw=look(w,beta,[&]{return spent()<share*core.search.seconds;});
        return redraw(w,std::move(lw),n,Random{viewSeed(t,h)^salt^0x10c7bac4ULL});
    }
};
}
namespace grouping {
using namespace gd;

struct Groups {
    struct Choice {int bits; Kind kind; int strength;};
    int all,lv,wc,faces[10]{},same[18]{},suits[54]{},before=0;
    uint8_t memo[1024]{};std::vector<Choice> moves;
    int category(int c)const{return c==wc?17:rankOf(c);}
    void expand(const Move& m,int k,int bits){
        if(k<m.n){
            int c=m.cards[k];int pool=(m.kind==Flush?suits[c]:same[category(c)])&~bits;

            int end=k+1;
            while(end<m.n&&(m.kind==Flush?m.cards[end]==c:category(m.cards[end])==category(c)))end++;
            if(end==k+1){
                for(int r=pool;r;r&=r-1)expand(m,end,bits|(r&-r));
            }else{
                for(int r=pool;r;r=(r-1)&pool)if(__builtin_popcount(r)==end-k)expand(m,end,bits|r);
            }
            return;
        }
        if(m.kind==Straight&&!(bits&same[17])){
            int suit=0;
            for(int v=bits;v;v&=v-1)suit|=1<<(faces[__builtin_ctz(v)]%4);
            if(!(suit&(suit-1)))return;
        }
        moves.push_back({bits,m.kind,m.strength(lv)});
        before|=1<<m.kind;
    }
    Groups(const Hand& h,int level):lv(level),wc(wild(lv)){
        if(h.n<1||h.n>10)throw std::logic_error("hand length");
        int j=0;all=(1<<h.n)-1;
        for(int c=0;c<54;c++)for(int k=0;k<h.count[c];k++){
            faces[j]=c;same[category(c)]|=1<<j;suits[c]|=1<<j;j++;
        }
        moves.reserve(32);
        for(auto& m:candidates(h,lv))expand(m,0,0);
        std::reverse(moves.begin(),moves.end());
    }
    int best(int s){
        if(!s)return 0;
        if(memo[s])return memo[s];
        int v=__builtin_popcount(s),low=s&-s;
        for(auto& m:moves)if(m.bits==s)return memo[s]=1;

        for(auto& m:moves)if((m.bits&low)&&!(m.bits&~s)){
            v=std::min(v,1+best(s^m.bits));
            if(v<=2)break;
        }
        return memo[s]=v;
    }
    static constexpr int bombs=(1<<Bomb)|(1<<Flush)|(1<<Rocket);
    static constexpr int runs=(1<<Straight)|(1<<Flush);
};
}
namespace relayplayer {
using namespace gd;
constexpr int D=192,H=48,K=20;
using X=std::array<float,D>;using Y=std::array<float,K>;
inline const std::string timingPath="timing/";
enum Label {Low,ManyLow,Low57,Low810,High,Pair2,Triple1,Run,Tube,Plate,House,HasWild,
            HasBomb,Five,Suited,Six,Super,WildBest,FourJokers,StrongFour};
enum Act {Take,Little,Split,HighTake,Spend,TakeLead,Chain,Finish,BombLead,Quick,Acts};

struct Facts{
    Y y{};int top=0,natural=0,small=0,lowest=18,highest=0;
    Facts(const Hand& h,int lv,bool shape=true){
        int wc=wild(lv),w=h.count[wc],n[17]{},pairs=0;
        for(int r=2;r<=16;++r){
            n[r]=h.rank[r]-(lv==r?w:0);
            if(r<=14){
                int k=n[r]+w;
                if(k>=4)top=std::max(top,k*100+power(r,lv));
                if(h.rank[r]>=4)natural=std::max(natural,100*h.rank[r]+power(r,lv));
            }
            if(!h.rank[r])continue;
            int v=power(r,lv);
            if(v<=10&&h.rank[r]==1){small++;lowest=std::min(lowest,v);highest=std::max(highest,v);}
            pairs+=h.rank[r]>=2;
            if(v>=14)y[High]=1;
            if(v>=5&&v<=7&&h.rank[r]==1)y[Low57]=1;
            if(v>=8&&v<=10&&h.rank[r]==1)y[Low810]=1;
            if(r<=14&&n[r]+w>=3)y[Triple1]=1;
        }
        y[Low]=small>0;y[ManyLow]=small>=2;y[Pair2]=pairs>=2;y[HasWild]=w>0;
        if(shape){
            auto sequence=[&](int k,int count){
                for(int hi=k;hi<=14;hi++){
                    int missing=0;
                    for(int j=0;j<k;j++){missing+=std::max(0,count-n[wrapAce(hi-j)]);if(missing>w)break;}
                    if(missing<=w)return true;
                }return false;
            };
            y[Run]=sequence(5,1);y[Tube]=sequence(3,2);y[Plate]=sequence(2,3);
            for(int r=2;r<=14&&!y[House];r++)if(n[r]+w>=3){
                int rem=w-std::max(0,3-n[r]);
                for(int j=2;j<=16;j++)if(j!=r&&n[j]+(j>14?0:rem)>=2){y[House]=1;break;}
            }
        }
        if(h.n>=5)for(int s=0;s<4;s++){
            unsigned mask=0;
            for(int r=2;r<=14;r++){int c=face(r,s);if(c!=wc&&h.count[c])mask|=1u<<r;}
            if((mask>>14)&1)mask|=2;
            for(int high=14;high>=5;high--){
                int cost=5-__builtin_popcount((mask>>(high-4))&31u);
                if(cost<=w){y[Suited]=1;top=std::max(top,550+high);}
                if(cost==0){natural=std::max(natural,550+high);break;}
            }
        }
        if(h.count[52]==2&&h.count[53]==2){y[FourJokers]=1;top=natural=1100;}
        y[HasBomb]=top>0;y[Five]=top>=500;y[Six]=top>=600;y[Super]=top>=700;
        y[WildBest]=top>natural;y[StrongFour]=top>=413;
    }
};

inline X visible(const Table& t,const History& log,const Styles& past,int owner,int p,bool person){
    X x{};int lv=t.level;int n=t.left[p];
    x[0]=1;x[1]=person;x[2]=n/27.f;x[3]=t.ply*.01f;x[4]=t.finished;
    x[5]=owner==(p&1);x[6]=owner>=0&&owner!=(p&1);x[7]=t.tribute;
    x[8+std::min(12,n)]=1;
    for(int i=0;i<4;i++){int z=(p+i)&3;x[21+i]=t.left[z]/27.f;x[25+i]=t.leader==z;x[29+i]=t.left[z]<=4;x[33+i]=!t.left[z];}
    x[37]=t.ceiling[p]/17.f;x[38]=t.received[p]<0?0:power(rankOf(t.received[p]),lv)/17.f;
    x[39]=t.leader<0;x[40+t.top.kind]=1;x[51]=t.top.bomb()?t.top.strength(lv)*.001f:t.top.n?t.top.strength(lv)/17.f:0;
    x[52]=t.passes*.5f;x[53]=t.top.n/6.f;x[54]=t.leader>=0&&t.left[t.leader]==0;
    x[55]=t.leader>=0&&t.left[t.leader]<=3;x[56]=lv==14;
    int age=0;
    for(auto i=log.rbegin();i!=log.rend();++i)if(i->seat==p){
        auto& m=i->played;auto& a=i->target;bool ally=i->leader==(p^2);
        int k=m.n?m.kind:a.kind;
        x[(m.n?(i->leader<0?57:68):(ally?79:90))+k]+=.25f;
        if(k==Single||k==Pair){
            int val=(m.n?m:a).strength(lv);
            int band=(val<=7?0:val<=10?1:val<=13?2:3);
            x[101+(m.n?(i->leader<0?0:4):ally?8:12)+band]+=(k==Single?.5f:.25f)/(1+.15f*age);
        }
        if(!m.n&&!ally){
            x[117]+=i->closing*.25f;x[118]+=i->leaderOut*.25f;
            if(a.kind==Single)x[119]+=.25f;
            if(a.bomb())x[120]+=.25f;
        }
        if(m.n){
            x[121]+=m.count(wild(lv))*.5f;x[122]+=m.bomb()*.33f;
            x[123]+=(m.kind==Single&&m.strength(lv)<=10)*.25f;
            x[124]+=(m.kind==Straight)*.5f;x[125]+=(m.kind==FullHouse)*.5f;
            x[126]+=(m.bomb()&&a.bomb())*.5f;
        }
        age++;
    }
    const auto& s=past[p];
    x[127]=s[Answers]/(s[Challenges]+10.f);x[128]=s[Over]/(s[Partner]+6.f);
    x[129]=s[Bombs]/(s[Challenges]+8.f);x[130]=s[gd::Counter]/(s[FacedBomb]+5.f);
    x[131]=s[Small]/(s[Leads]+6.f);x[132]=s[Long]/(s[Leads]+5.f);
    return x;
}
inline X publicHand(const Table& t,const Hand& mine,const History& l,const Styles& past,int owner,int p,bool human){
    auto x=visible(t,l,past,owner,p,human);int lv=t.level;
    x[133+((p+4-t.turn)&3)]=1;
    x[137]=(2-t.shown.count[wild(lv)]-mine.count[wild(lv)])*.5f;
    int heavy=0;
    for(int j=2;j<=16;j++){
        int n=(j<=14?8:2)-mine.rank[j]-t.shown.rank[j];
        x[138+j-2]=n/6.f;heavy+=n>=4;
        x[153+j-2]=j==lv;
    }
    for(auto& e:l)if(e.seat==p)for(int j=0;j<e.played.n;j++)x[168+rankOf(e.played.cards[j])-2]+=.33f;
    x[183]=heavy*.1f;x[184]=float(t.left[p])/(108-t.shown.n-mine.n);
    x[185]=x[150];x[186]=x[138+lv-2];x[187]=x[151]+x[152];x[188]=t.left[p]>10;
    x[189]=t.left[p]>.5*(108-t.shown.n-mine.n);x[190]=t.left[p]>18;x[191]=t.left[p]>23;
    return x;
}

struct HandReply{
    X x;bool can=false,bomb=false,low=false,split=false,high=false,finish=false;
    HandReply(X common,const Table& t,const Hand& h):x(common){
        int lv=t.level;Facts f(h,lv);
        std::copy(f.y.begin(),f.y.end(),x.begin()+133);
        int cost=19,free=19,best=0,groups=0;
        for(auto& a:candidates(h,lv,t.top))if(a.n){
            finish|=a.n==h.n;
            if(a.bomb()){bomb=true;best=std::max(best,a.strength(lv));continue;}
            int v=a.strength(lv);can=true;cost=std::min(cost,v);
            low|=a.kind==Single&&v<=10;high|=a.kind==Single&&v>10;
            split|=a.kind==Single&&h.rank[a.key]==2;
            if(a.kind!=Single||h.rank[a.key]==1)free=std::min(free,v);
            groups+=1;
        }
        x[153]=cost/19.f;x[154]=free/19.f;x[155]=best*.001f;x[156]=std::min(groups,8)*.125f;
        x[157]=can;x[158]=bomb;x[159]=finish;x[160]=low;x[161]=split;x[162]=high;
        x[163]=can&&free==19;x[164]=can&&cost<free;x[165]=free<=10;x[166]=h.count[wild(lv)];
        x[167]=t.top.n==h.n;x[168]=f.small*.33f;x[169]=h.rank[15]+h.rank[16];
        for(int r=2;r<=16;r++)x[170+power(r,lv)-2]=h.rank[r]*.33f;
        x[186]=t.leader==(t.turn^2);x[187]=Event(t,{}).closing;
        x[188]=t.left[t.turn^2]<=t.top.n;x[189]=t.left[t.turn^2]>0&&t.left[t.turn^2]<=6;
        x[190]=cost<=t.top.strength(lv)+2;x[191]=t.top.kind==Single&&free<=t.top.strength(lv)+2;
    }
};
struct TimingInput{
    std::array<int8_t,D> x;
    void pack(const X& a){for(int i=0;i<D;i++)x[i]=std::lround(std::clamp(24*a[i],-127.f,127.f));}
    X read()const{X a;for(int i=0;i<D;i++)a[i]=x[i]/24.f;return a;}
};

using HiddenLayer=std::array<float,H>;
inline float logistic(float a){return 1.f/(1.f+std::exp(-std::clamp(a,-14.f,14.f)));}
struct TimingNet{
    HiddenLayer w[D]{}; Y v[H+1]{};
    Y predict(const X& x,HiddenLayer& h)const{
        h={};Y z=v[H];
        for(int j=0;j<D;j++)if(x[j]!=0)for(int k=0;k<H;k++)h[k]+=w[j][k]*x[j];
        for(int k=0;k<H;k++)if(h[k]>0)for(int j=0;j<K;j++)z[j]+=v[k][j]*h[k];
        for(auto& t:z)t=logistic(t);return z;
    }
    Y operator()(const X& x)const{
        HiddenLayer h;TimingInput s;s.pack(x);return predict(s.read(),h);
    }
    void load(const std::string& key){
        LocalWeights f(timingPath+key+".net",std::ios::binary);char tag[8];
        f.read(tag,8);f.read((char*)this,sizeof(*this));
        if(!f||std::string(tag,8)!="GDPHASE1")throw std::logic_error("network load");
    }
};

using handreading::Worlds;
inline std::vector<double> mass(std::vector<double> a){
    double m=*std::max_element(a.begin(),a.end()),s=0;
    for(auto& v:a)s+=(v=std::exp(v-m));
    for(auto& v:a)v/=s;
    return a;
}

struct Posterior{
    Worlds w;std::vector<double> lw,mid,bomb;
    std::array<std::vector<Y>,4> facts;
    std::array<Y,4> target{};
    void weights(const Table& t,const Hand& own,const History& l,const Styles& past,int owner,int people,const TimingNet& net){
        auto a=mass(lw);int n=int(a.size());mid.assign(n,0);bomb.assign(n,0);
        for(int p=0;p<4;p++)if(t.left[p]&&p!=t.turn){
            target[p]=net(publicHand(t,own,l,past,owner,p,people>>p&1));
            auto& f=facts[p];f.reserve(n);Y avg{};
            for(int i=0;i<n;i++){
                f.push_back(Facts(w[i][p],t.level).y);
                for(int j=0;j<K;j++)avg[j]+=a[i]*f.back()[j];
            }
            Y step{};
            for(int j=0;j<K;j++){
                if(avg[j]<.002||avg[j]>.998)continue;
                if(j<HasBomb&&t.left[p]<=10)continue;
                double aim=std::clamp(double(target[p][j]),.003,.997);
                double d=std::log(aim*(1-avg[j])/((1-aim)*avg[j]));
                double weight=j<4?.44:j<HasBomb?.60:j==HasBomb?.60:j==Suited?.67:.31;
                step[j]=std::clamp(d,-1.65,1.65)*weight;
            }
            for(int i=0;i<n;i++){
                double m=0,b=0;
                for(int j=0;j<K;j++)(j<HasBomb?m:b)+=step[j]*(f[i][j]-avg[j]);
                mid[i]+=std::clamp(m,-1.3,1.3);bomb[i]+=std::clamp(b,-1.,1.);
            }
        }
    }
    std::vector<double> tilted(double m,double b)const{
        auto u=lw;if(m||b)for(size_t i=0;i<u.size();i++)u[i]+=std::clamp(m*mid[i]+b*bomb[i],-1.25,1.25);
        return u;
    }
};
struct TimingReader:seats::Player {
    TimingNet shape;
    TimingReader(){shape.load("shape");core.search.seconds=1.5;share=.70;}
    Posterior make(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,uint64_t salt)const{
        if(!record||record->tables.size()!=l.size())throw std::logic_error("record");
        if(look.ply!=t.ply)look.open(t,l,*record,owner,people);
        Posterior u;
        u.w=prepare(t,h,l,past,owner,pool,salt).draw();
        u.lw=look(u.w,beta,[&]{return std::chrono::duration<double>(WorkClock::now()-started).count()<share*core.search.seconds;});
        return u;
    }
};

struct Forecast{
    double danger=0,relay=0,low=0,bomb=0,cheap=0,ordinary=0;
};
inline bool pairSplit(const Move& m,const Hand& h){return m.kind==Single&&h.rank[m.key]==2;}
struct RelayPlayer final:TimingReader{
    TimingNet timingReply;
    double early=0,bomb=0;
    int variant=0;
    mutable std::map<uint64_t,Posterior> cache;
    mutable Worlds first;
    RelayPlayer(){
        times=2;pool=384*times;core.search.worlds=96*times;
        timingReply.load("reply");
        if(!(LocalWeights(timingPath+"mix.txt")>>early>>bomb))throw std::logic_error("mix");
    }
    void begin(const seats::Record& r,int mask){
        record=&r;people=mask;look.ply=-1;cache.clear();first.clear();
    }
    Worlds scenarios(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,int n,uint64_t salt)const override{
        Worlds ans;
        if(t.finished>=2||l.empty())ans=handreading::Fusion::scenarios(t,h,l,past,owner,n,salt);
        else{
            auto [it,fresh]=cache.try_emplace(salt);
            auto& u=it->second;
            if(fresh)u=make(t,h,l,past,owner,salt);
            if(variant&&u.mid.empty())u.weights(t,h,l,past,owner,people,shape);
            ans=redraw(u.w,u.tilted(variant?early:0,variant>1?bomb:0),n,Random{viewSeed(t,h)^salt^0x10c7bac4ULL});
        }
        if((!salt||salt==0x51)&&first.empty())first=ans;
        return ans;
    }

    Move baseMove(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,int mode){
        variant=mode;first.clear();
        return pickMove(t,h,l,past,owner);
    }

    Forecast forecast(const Table& t,const History& l,const Styles& past,int owner,const Move& m,const Worlds& w)const{
        Table v=t;int me=t.turn;History log=l;log.emplace_back(v,m);v.apply(m);
        const int n=int(w.size());std::vector<double> free(n,1.);
        Forecast a;
        for(int step=1;step<=3&&!v.resolved()&&v.turn!=me;step++){
            int p=v.turn;bool mate=p==partner(me);
            if(v.leader<0){
                for(int i=0;i<n;i++){
                    auto& h=w[i][p];double risk=.18;
                    if(h.n<=10){
                        grouping::Groups g(h,v.level);int turns=g.best(g.all);
                        risk=turns==1?1:turns==2?.75:.38;
                    }
                    (mate?a.relay:a.danger)+=free[i]*risk/n;
                }
                break;
            }
            auto z=visible(v,log,past,owner,p,people>>p&1);
            for(int i=0;i<n;i++){
                if(free[i]<.003)continue;
                auto& hand=w[i][p];HandReply r(z,v,hand);
                if(!r.can&&!r.bomb)continue;
                auto q=timingReply(r.x);
                double take=r.can?q[Take]:0,spend=r.bomb?q[Spend]:0;
                double chain=std::min(take,double(q[Chain])),lead=std::min(take,double(q[TakeLead]));
                double little=r.low?std::min(take,double(q[Little])):0;
                double d=free[i]/n;double end=r.finish?q[Finish]:0;
                if(mate){
                    a.relay+=d*(.68*chain+.32*lead);
                    a.ordinary+=d*take;
                }else{
                    double threat=.44*chain+.18*lead+.25*end+.13*std::min(spend,double(q[BombLead]));
                    a.danger+=d*threat;a.bomb+=d*spend;
                    if(p==((me+1)&3)){
                        a.low+=d*little;
                        a.cheap+=d*(little+.25*std::max(0.,take-little));
                    }
                }
                free[i]*=std::max(0.,1.-take-spend);
            }
            log.emplace_back(v,Move{});v.apply({});
        }
        return a;
    }

    lookahead::Option evaluateMove(const Table& t,const History& l,const Styles& past,int owner,const Move& m,const Worlds& w,uint64_t seed)const{
        lookahead::Option a{m,false,{}};int n=int(w.size());
        for(int i=0;i<n;i++){if(expired())return {};for(bool read:{false,true})sample(a,t,l,past,owner,w[i],read,1.,seed,i,n);}
        for(int i=0;i<32;i++)a.x[i]/=n;
        return a;
    }
    Move review(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,Move orig)const{
        Move out=orig;int p=t.turn,mate=p^2,down=(p+1)&3;
        if(owner<0||t.finished||t.level!=14||h.n<2||orig.n==h.n)return out;
        if(t.leader==mate&&t.left[mate]<=2&&!orig.n)return out;
        bool attack=owner==(p&1),single=t.top.kind==Single,lead=t.leader<0;
        bool zone=t.left[mate]<=10||t.left[down]<=10||t.left[(p+3)&3]<=7;
        if(!single&&!zone)return out;
        if(!single&&!lead&&t.leader!=mate&&!orig.bomb()&&t.left[down]>6&&t.left[t.leader]>6)return out;
        auto list=neural::choices(t,h);if(list.size()<2)return out;
        for(auto& c:list)if(c.move.n==h.n)return out;
        bool maySplit=(single||lead)&&t.leader!=mate&&t.left[down]>=1;
        auto validSplit=[&](const Move& a){
            return pairSplit(a,h)&&a.key!=14&&a.key<=13&&a.key>=8&&maySplit;
        };
        bool splitSpot=false;for(auto& c:list)splitSpot|=validSplit(c.move);
        if(!zone&&!splitSpot&&!pairSplit(orig,h))return out;

        if(first.empty())scenarios(t,h,l,past,owner,96*times,0x51);
        if(int(first.size())!=96*times)throw std::logic_error("A review sample count");
        auto logits=core.policy.logits(t,h,l,list,owner);
        auto hi=*std::max_element(logits.begin(),logits.end());
        std::vector<std::pair<double,Move>> rank;
        for(size_t i=0;i<list.size();++i){
            auto a=list[i].move;
            if(a.same(orig))continue;
            if(a.bomb()&&(t.leader==mate||lead||!zone))continue;
            if(pairSplit(a,h)&&!validSplit(a))continue;
            if(!zone&&a.kind!=Single&&a.n)continue;
            if(logits[i]<hi-7&&!validSplit(a)&&a.n)continue;
            rank.push_back({logits[i],a});
        }
        if(rank.empty())return out;
        std::stable_sort(rank.begin(),rank.end(),[](const auto& a,const auto& b){return a.first>b.first;});
        int before=0;Facts old(h,t.level);if(h.n<=10){grouping::Groups g(h,t.level);before=g.best(g.all);}
        auto risk=[&](const Move& a){
            Hand rest=h;rest.apply(a);int lose=0;
            if(h.n<=10&&a.n&&rest.n){grouping::Groups g(rest,t.level);lose=std::max(0,1+g.best(g.all)-before);}
            return lose;
        };
        int oldLoss=risk(orig);
        auto f=forecast(t,l,past,owner,orig,first);
        auto seed=viewSeed(t,h)^0xa6b07969edULL;
        lookahead::Option base{};bool ready=false;
        int checked=0,splits=0;
        double topGain=0;
        double canLow=0;
        for(auto& z:first)canLow+=Facts(z[down],t.level,false).y[Low]/first.size();
        for(auto& [logit,a]:rank){
            if(expired())return orig;
            bool split=validSplit(a),save=orig.bomb()&&!a.bomb();
            if(split){
                if(++splits>3)continue;
                Hand rest=h;rest.apply(a);
                if(Facts(rest,t.level,false).top<old.top)continue;
            }else if(++checked>4)continue;
            if(a.bomb()&&orig.bomb())continue;
            auto q=forecast(t,l,past,owner,a,first);
            double deny=f.danger-q.danger,low=f.low-q.low,give=q.relay-f.relay;
            double stop=deny+.23*low-.13*(q.bomb-f.bomb);
            int extra=risk(a)-oldLoss;
            bool block=stop>.032||deny>.03||low>.17;
            bool feed=!a.bomb()&&!orig.bomb()&&give>.027&&deny>-.04;
            bool keep=pairSplit(orig,h)&&!pairSplit(a,h)&&!a.bomb()&&give>-.04;
            if(split){
                if(t.leader==mate||give<-.035||q.ordinary<f.ordinary-.115)continue;
                if(!block||(!(low>.07&&canLow>.24)&&deny<.052))continue;
                if(extra>0&&stop<.095)continue;
            }
            if(a.bomb()&&(!block||deny<.07))continue;
            if(!split&&!save&&!feed&&!keep&&!block)continue;
            if(!ready){base=evaluateMove(t,l,past,owner,orig,first,seed);ready=true;}
            auto v=evaluateMove(t,l,past,owner,a,first,seed);
            if(expired())return orig;
            auto gap=[&](int k){return teamwork::avg(v,k)-teamwork::avg(base,k);};
            double ace=attack?gap(4):-gap(5),recover=gap(11);
            if(ace<-.004||gap(1)<-.017||gap(0)<-.016||gap(3)>.035)continue;
            if(split&&(recover<-.067||gap(8)<-.024||gap(9)>.02))continue;
            if(feed&&!block&&gap(8)<.012)continue;
            if(a.bomb()&&(gap(9)>-.03||ace<.017||gap(1)<0))continue;
            if(save&&q.danger>f.danger+.065)continue;
            if(t.leader==mate&&a.n&&!(ace>.035&&gap(8)>=0&&gap(1)>.01))continue;
            double gain=.58*ace+.29*gap(0)+.13*gap(1)+.07*(gap(8)-gap(9))
                +.06*std::clamp(give+stop,-.4,.4)+.032*recover-.013*std::max(extra,0);
            gain-=split?.018:a.bomb()?.028:.014;
            if(gain<=topGain)continue;

            int k=attack?4:5;
            double d=(v.x[k]-base.x[k])*(attack?1:-1),e=(v.x[16+k]-base.x[16+k])*(attack?1:-1);
            if(std::min(d,e)<-.023||std::min(v.x[0]-base.x[0],v.x[16]-base.x[16])<-.036)continue;
            topGain=gain;out=a;
        }
        return out;
    }
};
}
