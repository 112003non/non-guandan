// Where the unseen cards are likely to be, and what shape each remaining hand has.
// Imagined deals are drawn here, then handreading::Fusion compares the candidate moves on them.
#pragma once
#include "weights.hpp"
#include "cooperation.hpp"
#include <cstring>
#include <numeric>

namespace card {
using namespace gd;

struct Feat { uint16_t i; uint8_t v; };
using Sparse = std::vector<Feat>;

enum : int {
    OWN=0, UNSEEN=OWN+54, LEVEL=UNSEEN+54, LEFT=LEVEL+13, LEFTLE=LEFT+4, FINISHED=LEFTLE+36, FIRSTOUT=FINISHED+4,
    TRIB=FIRSTOUT+5, RECV=TRIB+1, CEIL=RECV+162, LEADER=CEIL+48, TOPKIND=LEADER+5, TOPPOW=TOPKIND+11,
    PASSES=TOPPOW+16, PLY=PASSES+4, SEATS=PLY+1
};

enum : int {
    PLAYED=0, PWILD=PLAYED+15, LEADK=PWILD+1, FOLLOWK=LEADK+11, NPASS=FOLLOWK+11, PASSOPP=NPASS+1, PASSMATE=PASSOPP+11,
    PSINGLE=PASSMATE+11, PPAIR=PSINGLE+16, PTRIPLE=PPAIR+16, LSINGLE=PTRIPLE+16, LPAIR=LSINGLE+16, FSINGLE=LPAIR+16,
    LASTK=FSINGLE+16, LASTLEAD=LASTK+11, SINCE=LASTLEAD+1, BOMBS=SINCE+1, NPLAYED=BOMBS+4, SEAT=NPLAYED+1
};
constexpr int INPUTS=SEATS+3*SEAT;
constexpr int OUT=3*54;

inline const std::vector<float>& scale() {
    static const std::vector<float> s=[]{
        std::vector<float> s(INPUTS,1.f);
        for(int i=OWN;i<LEVEL;i++)s[i]=.5f;
        for(int i=LEFT;i<LEFTLE;i++)s[i]=1.f/27;
        s[PLY]=.01f;
        for(int r=0;r<3;r++){
            int b=SEATS+r*SEAT;
            for(int i=PLAYED;i<PWILD;i++)s[b+i]=.25f;
            s[b+PWILD]=.5f;
            for(int i=LEADK;i<NPASS;i++)s[b+i]=.25f;
            s[b+NPASS]=.1f;
            for(int i=PASSOPP;i<PSINGLE;i++)s[b+i]=.25f;
            for(int i=PSINGLE;i<LASTK;i++)s[b+i]=.5f;
            s[b+SINCE]=.25f;
            s[b+NPLAYED]=1.f/27;
        }
        return s;
    }();
    return s;
}
inline int bucket(const Move& m,int level){
    int v=m.kind>=Straight&&m.kind<=Triples?m.key:power(m.key,level);
    return std::clamp(v-2,0,15);
}
inline void features(const Table& t,const Hand& own,const History& log,Sparse& out){
    const int me=t.turn;
    std::vector<int> x(INPUTS,0);
    auto rel=[&](int p){return (p-me+4)&3;};
    for(int c=0;c<54;c++){x[OWN+c]=own.count[c];x[UNSEEN+c]=2-t.shown.count[c]-own.count[c];}
    if(t.level>=2&&t.level<=14)x[LEVEL+t.level-2]=1;
    static const int le[9]={0,1,2,3,4,5,6,8,10};
    for(int p=0;p<4;p++){
        int r=rel(p);x[LEFT+r]=t.left[p];
        for(int k=0;k<9;k++)x[LEFTLE+r*9+k]=t.left[p]<=le[k];
    }
    x[FINISHED+std::min(t.finished,3)]=1;
    x[FIRSTOUT+(t.finished?1+rel(t.order[0]):0)]=1;
    x[TRIB]=t.tribute;
    for(int p=0;p<4;p++)if(p!=me){
        int r=rel(p)-1;
        if(t.tribute&&t.received[p]>=0)x[RECV+r*54+t.received[p]]=1;
        if(t.tribute)x[CEIL+r*16+std::clamp(int(t.ceiling[p])-2,0,15)]=1;
    }
    x[LEADER+(t.leader<0?0:1+rel(t.leader))]=1;
    if(t.leader>=0){
        x[TOPKIND+int(t.top.kind)]=1;
        if(!t.top.bomb())x[TOPPOW+bucket(t.top,t.level)]=1;
    }
    x[PASSES+std::min(t.passes,3)]=1;
    x[PLY]=std::min(t.ply,255);
    const int wc=wild(t.level);
    for(const auto& e:log){
        int r=rel(e.seat);if(!r)continue;
        int b=SEATS+(r-1)*SEAT;
        const Move& m=e.played;
        if(m.n){
            for(int k=0;k<m.n;k++){int c=m.cards[k];x[b+PLAYED+rankOf(c)-2]++;x[b+PWILD]+=c==wc;}
            x[b+NPLAYED]+=m.n;
            if(e.leader<0){
                x[b+LEADK+int(m.kind)]++;
                if(m.kind==Single)x[b+LSINGLE+bucket(m,t.level)]++;
                if(m.kind==Pair)x[b+LPAIR+bucket(m,t.level)]++;
            }else{
                x[b+FOLLOWK+int(m.kind)]++;
                if(m.kind==Single)x[b+FSINGLE+bucket(m,t.level)]++;
            }
            if(m.kind==Bomb)x[b+BOMBS+std::min(m.n,6)-4]++;
            else if(m.kind==Flush||m.kind==Rocket)x[b+BOMBS+3]++;
            x[b+SINCE]=0;
            std::fill_n(&x[b+LASTK],11,0);x[b+LASTK+int(m.kind)]=1;x[b+LASTLEAD]=e.leader<0;
        }else{
            x[b+NPASS]++;x[b+SINCE]++;
            std::fill_n(&x[b+LASTK],11,0);x[b+LASTK]=1;x[b+LASTLEAD]=0;
            if(e.leader>=0){
                const Move& g=e.target;
                bool mate=((e.leader-e.seat)&1)==0;
                x[b+(mate?PASSMATE:PASSOPP)+int(g.kind)]++;
                if(!mate&&!g.bomb()){
                    if(g.kind==Single)x[b+PSINGLE+bucket(g,t.level)]++;
                    else if(g.kind==Pair)x[b+PPAIR+bucket(g,t.level)]++;
                    else if(g.kind==Triple||g.kind==FullHouse)x[b+PTRIPLE+bucket(g,t.level)]++;
                }
            }
        }
    }
    out.clear();
    for(int i=0;i<INPUTS;i++)if(x[i])out.push_back({uint16_t(i),uint8_t(std::min(x[i],255))});
}

struct Net {
    int in=INPUTS,h1=512,h2=256,out=OUT;
    std::vector<float> W1,b1,W2,b2,W3,b3;
    static Net load(const std::string& f){
        LocalWeights i(f,std::ios::binary);char tag[8];i.read(tag,8);
        if(!i||std::string(tag,6)!="GDBLF1")throw std::runtime_error("bad belief net "+f);
        Net n;int d[4];i.read((char*)d,sizeof d);n.in=d[0];n.h1=d[1];n.h2=d[2];n.out=d[3];
        if(n.in!=INPUTS||n.out!=OUT)throw std::runtime_error("belief net shape");
        n.W1.resize(size_t(n.in)*n.h1);n.b1.resize(n.h1);n.W2.resize(size_t(n.h1)*n.h2);n.b2.resize(n.h2);
        n.W3.resize(size_t(n.h2)*n.out);n.b3.resize(n.out);
        for(auto* v:{&n.W1,&n.b1,&n.W2,&n.b2,&n.W3,&n.b3})i.read((char*)v->data(),v->size()*4);
        if(!i)throw std::runtime_error("short belief net");
        return n;
    }

    void forward(const Sparse& x,float* a1,float* a2,float* y)const{
        const auto& s=scale();
        std::memcpy(a1,b1.data(),h1*4);
        for(auto f:x){const float v=f.v*s[f.i];const float* w=&W1[size_t(f.i)*h1];for(int j=0;j<h1;j++)a1[j]+=v*w[j];}
        for(int j=0;j<h1;j++)a1[j]=a1[j]>0?a1[j]:0;
        std::memcpy(a2,b2.data(),h2*4);
        for(int i=0;i<h1;i++){const float v=a1[i];if(v==0)continue;const float* w=&W2[size_t(i)*h2];for(int j=0;j<h2;j++)a2[j]+=v*w[j];}
        for(int j=0;j<h2;j++)a2[j]=a2[j]>0?a2[j]:0;
        std::memcpy(y,b3.data(),out*4);
        for(int i=0;i<h2;i++){const float v=a2[i];if(v==0)continue;const float* w=&W3[size_t(i)*out];for(int j=0;j<out;j++)y[j]+=v*w[j];}
    }
};

using Theta=std::array<std::array<float,54>,4>;
inline Theta theta(const Net& net,const Table& t,const Hand& own,const History& log){
    Sparse x;features(t,own,log,x);
    std::vector<float> a1(net.h1),a2(net.h2),y(net.out);
    net.forward(x,a1.data(),a2.data(),y.data());
    Theta th{};
    for(int r=1;r<4;r++)for(int c=0;c<54;c++)th[(t.turn+r)&3][c]=std::clamp(y[(r-1)*54+c],-12.f,12.f);
    return th;
}

inline std::array<std::array<double,54>,4> marginal(const Table& t,const Theta& th){
    std::array<std::array<double,54>,4> p{};
    for(int c=0;c<54;c++){
        double z=0,e[4]{};
        for(int q=0;q<4;q++)if(q!=t.turn&&t.left[q]){e[q]=t.left[q]*std::exp(double(th[q][c]));z+=e[q];}
        for(int q=0;q<4;q++)p[q][c]=z>0?e[q]/z:0;
    }
    return p;
}

inline bool allowed(const Table& t,int p,int c){return c==wild(t.level)||power(rankOf(c),t.level)<=t.ceiling[p];}

inline void resplit(Allocation& a,const Table& t,const Theta& th,int p,int q,Random& rng){
    Hand hp{},hq{};
    std::vector<int> pool;pool.reserve(54);
    int pinP=-1,pinQ=-1;
    if(t.tribute&&t.received[p]>=0&&a[p].count[t.received[p]]){pinP=t.received[p];hp.add(pinP);}
    if(t.tribute&&t.received[q]>=0&&a[q].count[t.received[q]]){pinQ=t.received[q];hq.add(pinQ);}
    for(int side=0;side<2;side++){
        const Hand& h=a[side?q:p];int pin=side?pinQ:pinP;
        for(int c=0;c<54;c++)for(int k=h.count[c]-(c==pin);k>0;k--)pool.push_back(c);
    }
    std::vector<int> items;std::vector<double> w;items.reserve(pool.size());w.reserve(pool.size());
    for(int c:pool){
        bool okP=allowed(t,p,c),okQ=allowed(t,q,c);
        if(okP&&okQ){items.push_back(c);w.push_back(std::exp(double(th[p][c])-double(th[q][c])));}
        else if(okP)hp.add(c);
        else if(okQ)hq.add(c);
        else throw std::logic_error("card fits neither seat");
    }
    const int m=int(items.size()),k=a[p].n-hp.n;
    if(k<0||k>m)throw std::logic_error("bad split size");

    std::vector<double> G(size_t(m+1)*(k+1),0.);
    G[size_t(m)*(k+1)]=1;
    for(int i=m-1;i>=0;i--){
        double* g=&G[size_t(i)*(k+1)];const double* n=&G[size_t(i+1)*(k+1)];double mx=0;
        for(int j=0;j<=k;j++){g[j]=n[j]+(j?w[i]*n[j-1]:0.);mx=std::max(mx,g[j]);}
        if(mx>0)for(int j=0;j<=k;j++)g[j]/=mx;
    }
    int j=k;
    for(int i=0;i<m;i++){
        const double* n=&G[size_t(i+1)*(k+1)];
        double in=j?w[i]*n[j-1]:0.,outw=n[j];
        if(j&&(in+outw<=0||rng.unit()*(in+outw)<in)){hp.add(items[i]);--j;}
        else hq.add(items[i]);
    }
    if(j||hp.n!=a[p].n||hq.n!=a[q].n)throw std::logic_error("resplit sizes");
    a[p]=hp;a[q]=hq;
}
inline std::vector<Allocation> draw(const Table& t,const Hand& own,const Theta& th,int n,Random& rng,
                                    int chains=4,int burn=3){
    std::vector<int> active;
    for(int p=0;p<4;p++)if(p!=t.turn&&t.left[p])active.push_back(p);
    std::vector<Allocation> out;out.reserve(n);
    if(active.size()<2){for(int i=0;i<n;i++)out.push_back(sampleDeal(t,own,rng).hands);return out;}
    std::vector<std::pair<int,int>> pairs;
    for(size_t i=0;i<active.size();i++)for(size_t j=i+1;j<active.size();j++)pairs.push_back({active[i],active[j]});
    int per=(n+chains-1)/chains;
    for(int ch=0;ch<chains&&int(out.size())<n;ch++){
        Allocation a=sampleDeal(t,own,rng).hands;
        for(int s=0;s<burn+per&&int(out.size())<n;s++){
            rng.shuffle(pairs.data(),int(pairs.size()));
            for(auto [p,q]:pairs)resplit(a,t,th,p,q,rng);
            if(s>=burn)out.push_back(a);
        }
    }
    return out;
}
}

namespace structure {
using namespace gd;
constexpr int F=25, LIMIT=10;
using Facts=std::array<float,F>;
inline bool scored(const Table& t,int p){return p!=t.turn&&t.left[p]>0&&t.left[p]<=LIMIT;}

using Raw=std::array<uint8_t,F>;
inline const std::array<float,F>& factScale(){
    static const std::array<float,F> s{.1f,1,1,.5f,1,1,1,.2f,1.f/3,.5f,1,1,1,1,.5f,.5f,.5f,.25f,
                                       1.f/17,1.f/17,1.f/17,1.f/17,1.f/17,.25f,.25f};
    return s;
}
inline Facts scaled(const Raw& r){Facts f;const auto& s=factScale();for(int k=0;k<F;k++)f[k]=r[k]*s[k];return f;}
inline Raw raw(const Hand& h,const Table& t,const History& log,int p){
    const int lv=t.level,wc=wild(lv);
    Raw f{};
    int singles=0,pairs=0,triples=0,high=0,lowSingle=0,minS=0,maxS=0,maxP=0,minC=0,maxC=0;
    for(int r=2;r<=16;r++){
        int n=h.rank[r]-(r==lv?h.count[wc]:0);if(n<=0)continue;
        int v=power(r,lv);if(!minC||v<minC)minC=v;maxC=std::max(maxC,v);
        if(r<=14){
            if(n==1){++singles;if(!minS||v<minS)minS=v;maxS=std::max(maxS,v);if(r<=10&&r!=lv)lowSingle=1;}
            if(n==2){++pairs;maxP=std::max(maxP,v);}
            if(n==3)++triples;
            if(v>=14)high+=n;
        }
    }
    auto moves=candidates(h,lv);
    bool bomb=false,big=false,out1=false,straight=false,tube=false,plate=false,full=false;int bombs=0;
    for(auto& m:moves){
        if(m.bomb()){bomb=true;big|=m.kind!=Bomb||m.n>=5;}
        if((m.kind==Bomb&&m.n==4)||m.kind==Flush||m.kind==Rocket)++bombs;
        straight|=m.kind==Straight;tube|=m.kind==Pairs;plate|=m.kind==Triples;full|=m.kind==FullHouse;
        if(m.n==h.n)out1=true;
    }
    bool out2=out1;
    if(!out2)for(auto& m:moves){Hand rest=h;rest.apply(m);if(!declarations(rest,lv).empty()){out2=true;break;}}
    int seen=0,beat=0;
    for(auto e=log.rbegin();e!=log.rend()&&seen<4;++e){
        if(e->seat!=p||e->played.n||e->leader<0||((e->leader-p)&1)==0||e->target.bomb())continue;
        ++seen;
        for(auto& m:candidates(h,lv,e->target))if(m.n&&!m.bomb()){++beat;break;}
    }
    int v[F]={h.n,bomb,big,std::min(bombs,6),out1,out2,lowSingle,singles,pairs,triples,straight,tube,plate,full,
              h.count[52],h.count[53],h.count[wc],high,maxC,minC,minS,maxS,maxP,seen,beat};
    for(int k=0;k<F;k++)f[k]=uint8_t(std::min(v[k],255));
    return f;
}
inline Facts facts(const Hand& h,const Table& t,const History& log,int p){return scaled(raw(h,t,log,p));}

struct Scorer {
    int in=card::INPUTS,h1=96,h2=32;
    std::vector<float> Wx,Ws,Wf,b1,W2,b2,w3;float b3=0;
    static Scorer load(const std::string& file){
        LocalWeights i(file,std::ios::binary);char tag[8];i.read(tag,8);
        if(!i||std::string(tag,6)!="GDSHP1")throw std::runtime_error("bad scorer "+file);
        Scorer s;int d[3];i.read((char*)d,sizeof d);s.in=d[0];s.h1=d[1];s.h2=d[2];
        if(s.in!=card::INPUTS)throw std::runtime_error("scorer shape");
        s.Wx.resize(size_t(s.in)*s.h1);s.Ws.resize(3*s.h1);s.Wf.resize(size_t(F)*s.h1);s.b1.resize(s.h1);
        s.W2.resize(size_t(s.h1)*s.h2);s.b2.resize(s.h2);s.w3.resize(s.h2);
        for(auto* v:{&s.Wx,&s.Ws,&s.Wf,&s.b1,&s.W2,&s.b2,&s.w3})i.read((char*)v->data(),v->size()*4);
        i.read((char*)&s.b3,4);if(!i)throw std::runtime_error("short scorer");
        return s;
    }

    void context(const card::Sparse& x,int r,float* c)const{
        const auto& sc=card::scale();
        for(int j=0;j<h1;j++)c[j]=b1[j]+Ws[(r-1)*h1+j];
        for(auto f:x){const float v=f.v*sc[f.i];const float* w=&Wx[size_t(f.i)*h1];for(int j=0;j<h1;j++)c[j]+=v*w[j];}
    }

    float score(const float* c,const Facts& f,float* a1,float* a2)const{
        for(int j=0;j<h1;j++)a1[j]=c[j];
        for(int k=0;k<F;k++)if(f[k]!=0){const float* w=&Wf[size_t(k)*h1];for(int j=0;j<h1;j++)a1[j]+=f[k]*w[j];}
        for(int j=0;j<h1;j++)a1[j]=a1[j]>0?a1[j]:0;
        for(int j=0;j<h2;j++)a2[j]=b2[j];
        for(int i=0;i<h1;i++){if(a1[i]==0)continue;const float* w=&W2[size_t(i)*h2];for(int j=0;j<h2;j++)a2[j]+=a1[i]*w[j];}
        float y=b3;for(int j=0;j<h2;j++){a2[j]=a2[j]>0?a2[j]:0;y+=a2[j]*w3[j];}
        return y;
    }
};
}
namespace handreading {
using namespace gd;
inline const std::string out="shape/";

enum Goal {HasBomb,One,Two,Low,Run,Three,TwoPairs,Loose,Heavy,Full,PairRun,
    SingleEnd,PairEnd,RunEnd,BombEnd,SafeTwo,
    PassNext,BombNext,LowNext,PairNext,LongNext,Sprint,Carry,Counter,Goals};
constexpr int N=256,H=96,J=48,history0=96,action0=224;
using Input=std::array<float,N>;
using Pred=std::array<float,Goals>;
using Truth=std::array<int8_t,Goals>;
inline float sig(float x){return 1.f/(1.f+std::exp(-std::clamp(x,-18.f,18.f)));}
inline double logodds(double x){x=std::clamp(x,1e-6,.999999);return std::log(x/(1-x));}
inline bool small(const Move& m,int lv){return m.kind==Single&&m.strength(lv)<=10;}

inline Truth structureOf(const Hand& h,int lv){
    Truth y{};int singles=0,usable=0,pairs=0;
    for(int r=2;r<=14;++r){
        int n=h.rank[r]-(r==lv?h.count[wild(lv)]:0);
        pairs+=n==2;y[Three]|=n==3;
        if(n==1&&r<=10&&r!=lv)singles|=1<<r;
    }
    y[TwoPairs]=pairs>=2;y[Low]=singles>0;
    for(auto& m:candidates(h,lv)){
        y[HasBomb]|=m.bomb();y[Run]|=m.kind==Straight;y[Full]|=m.kind==FullHouse;y[PairRun]|=m.kind==Pairs;
        y[Heavy]|=m.bomb()&&(m.kind!=Bomb||m.n>=5);
        if(m.n>1)for(int k=0;k<m.n;k++)usable|=1<<rankOf(m.cards[k]);
        if(m.n==h.n)y[One]=y[Two]=1;
        if(m.n<h.n&&m.n+10>=h.n){
            Hand rest=h;rest.apply(m);
            auto end=declarations(rest,lv);if(end.empty())continue;
            y[Two]=1;
            if(!small(m,lv)&&!small(end.front(),lv))y[SafeTwo]=1;
        }else if(m.n==h.n)y[SafeTwo]|=!small(m,lv);
        else continue;
        y[SingleEnd]|=m.kind==Single;y[PairEnd]|=m.kind==Pair;
        y[RunEnd]|=m.kind==Straight;y[BombEnd]|=m.bomb();
    }
    y[Loose]=bool(singles&~usable);
    return y;
}
inline void describe(Input& x,int i,const Move& m,int lv){
    x[i+int(m.kind)]=1;x[i+11]=m.n*.15f;
    if(m.n){x[i+12]=m.bomb()?1:m.strength(lv)/17.f;x[i+13]=small(m,lv);x[i+14]=m.count(wild(lv));}
}

inline Input view(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,int p){
    Input x{};int lv=t.level,n=t.left[p],me=t.turn;
    x[0]=1;x[1]=t.ply*.01f;x[2]=t.finished;x[3]=lv==14;
    x[4]=owner==(p&1);x[5]=owner>=0&&owner!=(p&1);x[6]=t.passes*.5f;x[7]=t.tribute;
    for(int r=0;r<4;r++){
        int q=(p+r)&3;
        x[8+r]=q==me;x[12+r]=t.leader==q;x[16+r]=t.left[q]/27.f;
        x[20+r]=t.left[q]<=5;x[24+r]=!t.left[q];
    }
    x[28+std::min(n,11)]=1;
    describe(x,40,t.top,lv);
    x[55]=t.next(me)==p;x[56]=t.ceiling[p]/17.f;
    if(t.received[p]>=0)x[57]=power(rankOf(t.received[p]),lv)/17.f;
    x[58]=(2-h.count[wild(lv)]-t.shown.count[wild(lv)])*.5f;
    int u=108-t.shown.n-h.n,heavy=0,off=0,straight=0;
    for(int r=2;r<=16;r++){
        int a=(r<15?8:2)-t.shown.rank[r]-h.rank[r];
        x[59+r-2]=a*.25f;x[74+r-2]=r==lv;
        heavy+=a>=4;off+=!a;
    }
    for(int j=1;j<=10;j++){
        bool ok=true;for(int i=j;i<j+5;i++)ok&=x[59+wrapAce(i)-2]>0;
        straight+=ok;
    }
    x[89]=u*.02f;x[90]=n/float(u);x[91]=off*.1f;x[92]=heavy*.25f;x[93]=straight*.2f;
    x[94]=x[59+lv-2];x[95]=t.leader<0;
    int ago=0;bool last=false;
    for(auto it=l.rbegin();it!=l.rend();++it)if(it->seat==p){
        const auto& m=it->played;const auto& a=it->target;
        int b=m.n?(it->leader<0?96:107):(it->leader==(p^2)?118:129);
        int k=b+int(m.n?m.kind:a.kind);
        x[k]+=.4f;
        if(ago<4)x[140+int(m.n?m.kind:a.kind)+(m.n?0:11)]+=.65f/(1+ago);
        if(m.n){
            for(int i=0;i<m.n;i++)x[162+rankOf(m.cards[i])-2]+=.25f;
            if(!last){x[177+m.kind]=1;x[188]=it->leader<0;x[189]=std::min(ago,8)*.25f;last=true;}
            x[190]+=m.count(wild(lv));x[191]+=small(m,lv)*.5f;
            x[192]+=(it->leader<0&&small(m,lv))*.5f;
            x[193]+=(m.kind==Pair&&m.strength(lv)<=10)*.5f;
            x[194]+=(it->leader==(p^2))*.5f;
            x[195]+=(m.bomb()&&it->target.bomb())*.5f;
        }else if(it->leader!=(p^2)){
            int r=a.bomb()?3:(a.kind==Single?0:a.kind==Pair?1:2);
            int high=a.bomb()?a.n>=5:a.strength(lv)>10;
            x[196+2*r+high]+=.25f;
            x[204]+=it->closing*.2f;x[205]+=it->leaderOut*.3f;
            x[206]+=(ago<3&&r==0&&!high)*.5f;
            x[207]+=(ago<3&&r==1&&!high)*.5f;
        }
        ago++;
    }
    const auto& s=past[p];float d=s[Challenges]+10.f,a=s[Partner]+6.f,b=s[Leads]+5.f;
    x[208]=s[Answers]/d;x[209]=s[Over]/a;x[210]=s[Long]/b;x[211]=s[Small]/b;
    x[212]=s[Bombs]/d;x[213]=s.at(gd::Counter)/(s[FacedBomb]+5.f);
    x[214]=adjustment(s,false)*5;x[215]=adjustment(s,true)*5;
    x[216]=s[Challenges]/d;x[217]=s[Partner]/a;x[218]=s[Leads]/b;
    x[219]=s[Expected]*.001f/d;x[220]=s[ExpectedAlly]*.001f/a;
    x[221]=s[Bombs]/b;x[222]=s[FacedBomb]/d;x[223]=s[Partner]/d;
    return x;
}
inline void condition(Input& x,const Table& t,int p,const Move& m){
    describe(x,action0,m,t.level);
    auto u=t;u.apply(m);
    x[239]=1;x[240]=u.resolved();x[241]=u.leader==p;x[242]=u.leader==(p^2);
    x[243]=u.leader<0;x[244]=u.turn==p;x[245]=u.turn==(p^2);
    x[246]=m.n==t.left[p];x[247]=m.n>t.left[p];x[248]=m.n==t.left[t.turn];
    x[249]=m.bomb();x[250]=!m.n&&u.leader<0;x[251]=m.n&&t.leader==partner(t.turn);
    x[252]=(u.top.kind==Pair);x[253]=(u.top.kind==Single);x[254]=u.top.bomb();x[255]=u.top.n/6.f;
}
struct RouteNet{
    using A=std::array<float,H>;using B=std::array<float,J>;
    A w[N]{};B z[H+1]{};Pred v[J+1]{};
    Input style{};Pred slope{},offset{};
    Pred raw(const Input& x,A& a,B& b)const{
        a={};b=z[H];Pred y=v[J];
        for(int k=0;k<N;k++)if(x[k])for(int i=0;i<H;i++)a[i]+=w[k][i]*x[k];
        for(int i=0;i<H;i++)if(a[i]>0)for(int j=0;j<J;j++)b[j]+=z[i][j]*a[i];
        for(int j=0;j<J;j++)if(b[j]>0)for(int k=0;k<Goals;k++)y[k]+=v[j][k]*b[j];
        return y;
    }
    Pred operator()(const Input& x)const{
        A a;B b;auto y=raw(x,a,b);
        for(int k=0;k<Goals;k++)y[k]=sig(slope[k]*y[k]+offset[k]);
        return y;
    }
    explicit RouteNet()=default;
    explicit RouteNet(const std::string& path){
        LocalWeights f(path,std::ios::binary);char tag[8];f.read(tag,8);f.read((char*)this,sizeof(*this));
        if(!f||std::string(tag,8)!="GDROUTE1")throw std::runtime_error("load route");
    }
};

using Worlds=std::vector<Allocation>;
struct Pool {
    int n;double style=0;std::vector<int> seats;
    std::array<Pred,4> target{};std::array<std::vector<Truth>,4> facts;
    Worlds w;std::vector<double> score,prior;
    uint64_t seed;
    Worlds draw()const{
        if(score.empty())return w;
        Random rng{seed};
        int k=int(score.size()),M=int(w.size());
        constexpr double tempo=.96,tilt=.12;
        double alpha=.12*(1+.45*style),tot=0;
        std::vector<double> a(M);
        const double max=*std::max_element(score.begin(),score.end());
        for(int i=0;i<k;i++)tot+=(a[i]=std::exp(tempo*(score[i]-max)));
        for(int i=0;i<k;i++)a[i]*=(1-alpha)/tot;
        for(int i=k;i<M;i++)a[i]=alpha*prior[i-k]/n;

        for(int p:seats){
            std::vector<double> adjust(M);
            for(int j:{One,HasBomb,Two,Low,Run,TwoPairs,Three,Loose,SingleEnd,PairEnd,RunEnd,BombEnd,SafeTwo,Full}){
                double u=0;
                for(int i=0;i<M;i++)if(facts[p][i][j])u+=a[i];
                if(u<.0001||u>.9999)continue;
                double diff=logodds(target[p][j])-logodds(u);
                double scale=(j<=Two?.72:j<=TwoPairs?.44:j==Loose?.60:.30);
                double step=std::clamp(diff,-2.,2.)*tilt*scale;
                for(int i=0;i<M;i++)adjust[i]+=step*(facts[p][i][j]-u);
            }
            tot=0;
            for(int i=0;i<M;i++)tot+=(a[i]*=std::exp(std::clamp(adjust[i],-1.1,1.1)));
            for(auto& v:a)v/=tot;
        }
        Worlds ans;ans.reserve(n);double acc=0,u=rng.unit();int j=0;
        for(int i=0;i<n;i++){
            while(j+1<M&&acc+a[j]<(u+i)/n)acc+=a[j++];
            ans.push_back(w[j]);
        }
        rng.shuffle(ans.data(),n);
        return ans;
    }
};
struct Reader:teamwork::TeamPlayer {
    card::Net net=card::Net::load(out+"cards.net");
    structure::Scorer scorer=structure::Scorer::load(out+"cards.shp");
    RouteNet routes{out+"routes.bin"};int people=0;
    card::Net peopleNet=card::Net::load(out+"people.net");
    structure::Scorer evaluator=structure::Scorer::load(out+"people.shp");

    Pool prepare(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,
                 int n,uint64_t salt)const{
        Pool a{};a.n=n;
        Random rng{viewSeed(t,h)^salt^0xbe11efULL};
        if(t.finished>=2){a.w.assign(n,sampleDeal(t,h,rng).hands);return a;}
        auto x=card::theta(net,t,h,l),y=card::theta(peopleNet,t,h,l);
        auto sx=card::marginal(t,x),sy=card::marginal(t,y);
        double human[4]{};
        for(int p=0;p<4;p++)if(p!=t.turn&&t.left[p]){
            auto pub=view(t,h,l,past,owner,p);

            human[p]=people>>p&1?.975:.025;
            for(int c=0;c<54;c++)x[p][c]=std::log(((1-human[p])*sx[p][c]+human[p]*sy[p][c])/t.left[p]);
            if(structure::scored(t,p)){
                a.target[p]=routes(pub);a.seats.push_back(p);a.style+=human[p];
            }
        }
        if(a.seats.empty()){a.w=card::draw(t,h,x,n,rng);return a;}
        a.style/=a.seats.size();
        a.w=card::draw(t,h,x,3*n,rng);a.seed=rng.next();a.score.resize(3*n);
        auto old=sweep::resample(core.base.player.prior(),t,h,l,n,salt);
        if(int(old.size())!=n)throw std::logic_error("resample");
        replies::Posterior post(old,t,h,l,reader);
        a.w.insert(a.w.end(),post.worlds.begin(),post.worlds.end());a.prior=std::move(post.weight);
        card::Sparse sparse;card::features(t,h,l,sparse);
        std::vector<float> cx(scorer.h1),cy(evaluator.h1);
        std::vector<float> b(std::max(scorer.h1,evaluator.h1)),c(std::max(scorer.h2,evaluator.h2));
        for(int p:a.seats){
            int r=(p+4-t.turn)&3;
            scorer.context(sparse,r,cx.data());evaluator.context(sparse,r,cy.data());
            a.facts[p].reserve(4*n);
            for(int i=0;i<4*n;i++){
                const auto& hyp=a.w[i][p];
                a.facts[p].push_back(structureOf(hyp,t.level));
                if(i>=3*n)continue;
                auto f=structure::facts(hyp,t,l,p);
                a.score[i]+=(1-human[p])*scorer.score(cx.data(),f,b.data(),c.data())
                            +human[p]*evaluator.score(cy.data(),f,b.data(),c.data());
            }
        }
        return a;
    }
};

struct Fusion:Reader {
    int times=1;
    virtual Worlds scenarios(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,int n,uint64_t salt)const{
        return prepare(t,h,l,past,owner,n,salt).draw();
    }
    void estimate(lookahead::Menu& d,const Table& t,const Hand& h,const History& l,const Styles& past,
                  int owner,int n,uint64_t salt)const{
        auto w=scenarios(t,h,l,past,owner,n,salt);
        uint64_t seed=viewSeed(t,h)^0xf08e3c5f27ULL^salt;
        for(auto& a:d.list)std::fill_n(a.x.begin(),32,0.);
        d.ref=0;d.ess=n;
        int used=0;
        for(int i=0;i<n;i++){
            if(i&&expired())break;
            ++used;
            for(auto& a:d.list){
            sample(a,t,l,past,owner,w[i],false,1,seed,i,n);
            sample(a,t,l,past,owner,w[i],true,1,seed,i,n);
        }
        }
        d.ess=used;
        for(auto& a:d.list)for(int k=0;k<32;k++)a.x[k]/=used;
        for(int i=1;i<d.regular;i++)if(d.list[i].score()>d.list[d.ref].score())d.ref=i;
    }
    std::vector<teamwork::Trace> deeper(const lookahead::Menu& a,const Table& t,const Hand& h,
                    const History& l,const Styles& past,int owner,int n)const{
        auto w=scenarios(t,h,l,past,owner,n,0xd1694d08291ce43ULL);
        std::vector<teamwork::Trace> results(a.regular);
        for(int i=0;i<n;i++)for(int j=0;j<a.regular;j++){
            if(expired())return {};
            auto r=follow({t,w[i]},l,a.list[j].m,owner,false);
            for(int k=0;k<teamwork::Events;k++)results[j][k]+=r[k]/n;
        }
        return results;
    }
    struct Plan{double clean=0,danger=0,counter=0;};
    Plan future(const Table& t,const Hand& h,const History& l,const Styles& past,int owner,const Move& m)const{
        Plan y;
        for(int p=0;p<4;p++)if(structure::scored(t,p)){
            auto x=view(t,h,l,past,owner,p);condition(x,t,p,m);auto pred=routes(x);
            if(p==partner(t.turn))y.clean=pred[Carry];
            else{
                y.danger=std::max(y.danger,double(pred[Sprint]));
                y.counter=std::max(y.counter,double(pred[Counter]));
            }
        }
        return y;
    }
    int corroborate(const lookahead::Menu& d,int i,const Table& t,const Hand& h,const History& l,const Styles& past,int owner)const{
        auto& v=d.list[i];auto before=future(t,h,l,past,owner,v.m);
        double best=0;int selected=i;
        for(int j=0;j<d.regular;j++)if(j!=i){
            auto& a=d.list[j];
            auto gap=[&](int k){return teamwork::avg(a,k)-teamwork::avg(v,k);};
            double diff=gap(0);
            if(diff<-.037||gap(1)<-.012||gap(3)>.02||a.x[35]>v.x[35])continue;
            if(owner>=0&&(owner==(t.turn&1)?gap(4)<0:gap(5)>0))continue;
            auto after=future(t,h,l,past,owner,a.m);

            double feed=after.clean-before.clean,stop=before.danger-after.danger;
            bool relay=!a.m.bomb()&&!v.m.bomb()&&feed>.045&&gap(8)>.035&&gap(2)>=0&&gap(9)<.01;
            bool block=stop>.065&&(gap(9)<-.045||gap(10)<-.08)&&after.counter<.24;
            bool save=v.m.bomb()&&!a.m.bomb()&&before.counter>.24&&gap(12)>.10&&stop>-.015&&gap(9)<=0;
            if(!(relay||block||save))continue;
            if(a.m.bomb()&&(!block||t.leader==partner(t.turn)||gap(1)<0||gap(9)>-.07))continue;
            double bonus=(relay?.085*std::min(feed,gap(8)):0)+(block?.09*stop:0)+(save?.04*before.counter:0);
            double score=std::min(.030,bonus)+diff-.006;
            if(score>best){best=score;selected=j;}
        }
        return selected;
    }
    // First pass over all candidates, a second independent pass when a change is proposed,
    // then the partner and opponent checks. Falls back to the plain search in the opening.
    Move pickMove(const Table& t,const Hand& h,const History& l,const Styles& past,int owner){
        started=std::chrono::steady_clock::now();
        if(lookahead::eligible(t,h)){
            auto a=menu(t,h,l,past,owner,false);
            if(a.regular>=2){
                estimate(a,t,h,l,past,owner,96*times,0);
                auto s=lookahead::context(t,owner);int i=model.select(a,s,model.mask).id;
                if(a.ess<12)return a.list[a.ref].m;
                if(expired())return a.list[i].m;
                auto proposal=strategy.select(a,i,s,h.n,strategy.config);
                bool need=adjust.candidate(a,i,s);
                int candidate=corroborate(a,i,t,h,l,past,owner);
                if(!proposal.reason&&!need&&candidate==i)return a.list[i].m;
                auto b=a;estimate(b,t,h,l,past,owner,96*times,0xb18e7b6b119ULL);
                if(b.ess<96*times||expired())return a.list[i].m;
                auto old=strategy.decide(a,b,s,h.n,i,proposal,strategy.config);
                if(teamwork::preserve(old.reason,s))return a.list[old.id].m;
                if(need){
                    auto detail=deeper(a,t,h,l,past,owner,48*times);
                    if(detail.empty())return a.list[i].m;
                    auto edit=adjust.decide(a,b,detail,i,s,h.n);
                    if(edit.id!=i)return a.list[edit.id].m;
                }
                if(candidate!=i&&corroborate(b,i,t,h,l,past,owner)==candidate){
                    return a.list[candidate].m;
                }
                return a.list[i].m;
            }
        }
        const auto list=neural::choices(t,h);
        if(list.size()==1)return list[0].move;
        Move suggested;
        {
            const neural::Live::Taste taste(core.policy,owner);
            const hybrid::Prefer scope(taste);
            suggested=core.base.choose(t,h,l,past,owner);
        }
        return core.search.choose(core.policy,core.value,t,h,l,owner,suggested,
            [&](int n){return scenarios(t,h,l,past,owner,n,0x51);});
    }
};
}
