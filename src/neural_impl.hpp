// Inputs, evaluation and the plain search with the two networks.
#include "weights.hpp"
#include "neural.hpp"
#include <chrono>
#include <cstring>
#include <numeric>

namespace neural {
namespace {
std::vector<float> read(const std::string& path,const std::string& tag,int* shape,int dims) {
    LocalWeights f(path);
    std::string name,part;
    if (!(f>>name) || name!=tag) throw std::invalid_argument("unexpected network "+path);
    for (int i=0;i<dims;++i) if (!(f>>shape[i]) || shape[i]<1 || shape[i]>4096) throw std::invalid_argument("network shape");
    int table[256];
    std::fill(table,table+256,-1);
    const char* abc="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i=0;i<64;++i) table[(unsigned char)abc[i]]=i;
    std::vector<unsigned char> bytes;
    uint32_t bits=0;
    int have=0;
    while (f>>part) for (unsigned char c:part) {
        if (c=='=') continue;
        if (table[c]<0) throw std::invalid_argument("network text");
        bits=(bits<<6)|table[c];
        if ((have+=6)>=8) {have-=8; bytes.push_back((bits>>have)&255);}
    }
    if (bytes.size()%4) throw std::invalid_argument("network length");
    std::vector<float> v(bytes.size()/4);
    for (size_t i=0;i<v.size();++i) {
        uint32_t x=bytes[4*i]|bytes[4*i+1]<<8|bytes[4*i+2]<<16|uint32_t(bytes[4*i+3])<<24;
        std::memcpy(&v[i],&x,4);
        if (!std::isfinite(v[i]) || std::abs(v[i])>1e4f) throw std::invalid_argument("network weight");
    }
    return v;
}
void split(const std::vector<float>& all,std::initializer_list<std::pair<Values*,size_t>> parts) {
    size_t at=0;
    for (auto& [v,n]:parts) {
        if (at+n>all.size()) throw std::invalid_argument("network length");
        v->assign(all.begin()+at,all.begin()+at+n);
        at+=n;
    }
    if (at!=all.size()) throw std::invalid_argument("network length");
}

struct Sparse {
    std::vector<std::pair<int,float>> on;
    int n=0;
    void clear() {on.clear(); n=0;}
    void add(float v) {if (v!=0) on.emplace_back(n,v); ++n;}
};
void ranks(Sparse& x,const Hand& h,int level) {
    float a[18][5]{};
    const int w=h.count[wild(level)];
    for (int r=2;r<=16;++r) {
        const int n=h.rank[r]-(r==level ? w : 0), p=power(r,level);
        if (n) {a[p][std::min(n,4)-1]=1; a[p][4]=n/4.f;}
    }
    for (int p=2;p<18;++p) for (float v:a[p]) x.add(v);
    x.add(w==1); x.add(w==2);
}
void kind(Sparse& x,const Move& m,int level) {
    for (int k=0;k<=Rocket;++k) x.add(m.kind==k);
    x.add(m.n ? (m.bomb() ? m.strength(level)/1000.f : m.strength(level)/17.f) : 0);
}

int flushes(const Hand& h,int level,float* high=nullptr) {
    const int wc=wild(level), w=h.count[wc];
    int n=0;
    for (int s=0;s<4;++s) for (int a=1;a<=10;++a) {
        int miss=0;
        for (int r=a;r<a+5;++r) {
            const int f=face(wrapAce(r),s);
            miss+=(h.count[f]-(f==wc ? w : 0))<=0;
        }
        if (miss<=w) {++n; if (high) *high=std::max(*high,(a+4)/14.f);}
    }
    return n;
}
void situation(Sparse& x,const Table& t,const Hand& h,const History& log,int owner) {
    x.clear();
    const int level=t.level, me=t.turn;
    ranks(x,h,level);
    for (int r=2;r<=16;++r) x.add(((r<15 ? 8 : 2)-h.rank[r]-t.shown.rank[r])/8.f);
    for (int d=0;d<4;++d) {
        const int p=(me+d)%4, n=t.left[p];
        x.add(n/27.f); x.add(n==0); x.add(n==1); x.add(n==2);
        x.add(n>=1 && n<=5); x.add(n>=1 && n<=10);
        x.add(t.leader==p); x.add(t.order[0]==p); x.add(t.order[1]==p);
    }
    kind(x,t.top,level);
    x.add(t.leader<0); x.add(t.passes/2.f); x.add(t.finished==1); x.add(t.finished==2); x.add(level/14.f);
    float plays[4][11]{}, low[4][4]{}, pass[4][6]{};
    Move last[4], lead[4];
    for (const auto& e:log) {
        const int d=(e.seat-me+4)%4;
        const auto& m=e.played;
        if (m.n) {
            plays[d][m.kind]+=.25f;
            last[d]=m;
            if (e.leader<0) lead[d]=m;
            if (m.kind<=Pair) low[d][(m.kind==Pair)*2+(m.strength(level)>=11)]+=.25f;
        } else if (e.target.n) {
            const bool ally=e.leader==partner(e.seat);
            pass[d][ally*3+(e.target.bomb() ? 2 : e.target.kind==Single ? 0 : 1)]+=.25f;
        }
    }
    for (int d=0;d<4;++d) {
        for (float v:plays[d]) x.add(v);
        for (float v:low[d]) x.add(v);
        for (float v:pass[d]) x.add(v);
        kind(x,last[d],level); kind(x,lead[d],level);
    }
    const bool ace=owner>=0 && level==14;
    x.add(ace && owner==(me&1)); x.add(ace && owner!=(me&1));
    for (int d=1;d<4;++d) {
        const int p=(me+d)%4, c=t.received[p], v=c>=0 ? power(rankOf(c),level) : 0;
        x.add(c>=0); x.add(v/17.f); x.add(c>=0 && v<=10);
        x.add(t.ceiling[p]<17 ? t.ceiling[p]/17.f : 0);
    }
    float high=0;
    const int n=flushes(h,level,&high);
    x.add(n>0); x.add(std::min(n,6)/6.f); x.add(high);
}
void option(Sparse& x,const Table& t,const Hand& h,const Choice& c) {
    x.clear();
    for (float v:choice::features(t,h,c)) x.add(v);
    kind(x,c.move,t.level);
    Hand rest=h;
    rest.apply(c.move);
    ranks(x,rest,t.level);
    x.add(rest.n/27.f); x.add(c.move.aux/16.f);
    const int n=flushes(rest,t.level);
    x.add(n>0); x.add(std::min(n,6)/6.f);
}
void deal(Sparse& x,const Game& g,int owner) {
    x.clear();
    const auto& t=g.table;
    const int level=t.level, me=t.turn;
    for (int d=0;d<4;++d) {
        const int p=(me+d)%4;
        const auto& h=g.hands[p];
        ranks(x,h,level);
        x.add(h.n/27.f); x.add(h.n==0); x.add(h.n==1); x.add(h.n<=5);
        int cheap=0, groups=0;
        for (int r=2;r<=16;++r) {groups+=h.rank[r]>0; cheap+=h.rank[r]==1 && power(r,level)<11;}
        x.add(cheap/6.f); x.add(groups/12.f);
        x.add(t.leader==p); x.add(t.order[0]==p); x.add(t.order[1]==p);
        const int n=h.n>=5 ? flushes(h,level) : 0;
        x.add(n>0); x.add(std::min(n,6)/6.f);
    }
    kind(x,t.top,level);
    x.add(t.leader<0); x.add(t.passes/2.f); x.add(t.finished==1); x.add(t.finished==2); x.add(1);
    const bool ace=owner>=0 && level==14;
    x.add(ace && owner==(me&1)); x.add(ace && owner!=(me&1));
    x.add(t.left[partner(me)]<=5);
}

void add(float* y,const float* x,float k,int n) {for (int i=0;i<n;++i) y[i]+=k*x[i];}
void apply(float* y,const Sparse& x,const Values& w,int n) {for (auto& [i,v]:x.on) add(y,&w[size_t(i)*n],v,n);}
void dense(Values& y,const Values& x,const Values& w,const Values& bias) {
    y=bias;
    const int n=int(y.size());
    for (size_t j=0;j<x.size();++j) if (x[j]>0) add(y.data(),&w[j*n],x[j],n);
    for (float& v:y) v=std::max(v,0.f);
}

using Utility=std::array<float,6>;
constexpr Utility Normal{-1.f,-.75f,-.5f,.5f,.75f,1.f};
constexpr Utility Attack{-.5f,-.4f,-.3f,.2f,1.f,1.f};
constexpr Utility Defend{-1.f,-1.f,-.2f,.3f,.4f,.5f};
const Utility& utility(const Table& t,int seat,int owner) {
    return owner<0 || t.level!=14 ? Normal : owner==(seat&1) ? Attack : Defend;
}
}

Policy Policy::load(const std::string& path) {
    Policy p;
    int s[4];
    const auto all=read(path,"GDPOLICY1",s,4);
    p.inputs=s[0]; p.features=s[1]; p.wide=s[2]; p.narrow=s[3];
    const size_t a=s[0], b=s[1], w=s[2], n=s[3];
    split(all,{{&p.state,a*w},{&p.action,b*w},{&p.bias1,w},{&p.mix,w*n},{&p.bias2,n},{&p.out,n},{&p.direct,b}});
    Table t;
    t.level=2;
    Hand h;
    for (int c=0;c<27;++c) h.add(c);
    Sparse x;
    situation(x,t,h,{},-1);
    if (x.n!=p.inputs) throw std::invalid_argument("network inputs");
    option(x,t,h,{});
    if (x.n!=p.features) throw std::invalid_argument("network inputs");
    return p;
}
Value Value::load(const std::string& path) {
    Value v;
    int s[3];
    const auto all=read(path,"GDVALUE1",s,3);
    v.inputs=s[0]; v.wide=s[1]; v.narrow=s[2];
    const size_t a=s[0], w=s[1], n=s[2];
    split(all,{{&v.hidden,a*w},{&v.bias1,w},{&v.mix,w*n},{&v.bias2,n},{&v.out,n*6},{&v.bias3,6}});
    Sparse x;
    Game g;
    g.table.level=2;
    deal(x,g,-1);
    if (x.n!=v.inputs) throw std::invalid_argument("network inputs");
    return v;
}

std::vector<Choice> choices(const Table& t,const Hand& h) {
    const auto legal=candidates(h,t.level,t.top);
    return gd::shortlist(t,h,legal,int(legal.size()));
}

std::vector<double> Policy::logits(const Table& t,const Hand& h,const History& log,
                                   const std::vector<Choice>& list,int owner) const {
    if (quick) return quick(*this,t,h,log,list,owner);
    static thread_local Sparse x;
    static thread_local Values base,one,two;
    situation(x,t,h,log,owner);
    base=bias1;
    apply(base.data(),x,state,wide);
    std::vector<double> y;
    y.reserve(list.size());
    for (const auto& c:list) {
        option(x,t,h,c);
        one=base;
        apply(one.data(),x,action,wide);
        dense(two,one,mix,bias2);
        float score=0;
        for (int m=0;m<narrow;++m) score+=two[m]*out[m];
        for (auto& [i,v]:x.on) score+=v*direct[i];
        y.push_back(score);
    }
    return y;
}
Move Policy::play(const Table& t,const Hand& h,const History& log,int owner) const {
    const auto list=choices(t,h);
    if (list.size()==1) return list[0].move;
    const auto y=logits(t,h,log,list,owner);
    return list[std::max_element(y.begin(),y.end())-y.begin()].move;
}

float Value::operator()(const Game& g,int owner) const {
    static thread_local Sparse x;
    static thread_local Values one,two;
    deal(x,g,owner);
    one=bias1;
    apply(one.data(),x,hidden,wide);
    dense(two,one,mix,bias2);
    float p[6], sum=0, total=0;
    std::copy(bias3.begin(),bias3.end(),p);
    for (int m=0;m<narrow;++m) if (two[m]>0) add(p,&out[m*6],two[m],6);
    const float high=*std::max_element(p,p+6);
    for (float& v:p) sum+=v=std::exp(v-high);
    const auto& u=utility(g.table,g.table.turn,owner);
    for (int k=0;k<6;++k) total+=p[k]/sum*u[k];
    return total;
}

Move drawn(const Policy& p,const Table& t,const Hand& h,const History& log,int owner,
           uint64_t seed,int depth,int world,int worlds) {
    const auto list=choices(t,h);
    if(list.size()==1) return list.front().move;
    auto y=p.logits(t,h,log,list,owner);
    const double high=*std::max_element(y.begin(),y.end());
    double sum=0;
    for(double& v:y) sum+=v=std::exp(v-high);

    Random r{seed+75523ULL*depth+519937ULL*t.turn};
    const double jitter=r.unit();
    double pick=std::fmod((world*37%worlds+jitter)/worlds+r.unit(),1.)*sum;
    size_t i=0;
    while(i+1<y.size() && (pick-=y[i])>0) ++i;
    return list[i].move;
}

Move Search::choose(const Policy& policy,const Value& value,const Table& t,const Hand& h,
                    const History& log,int owner,const Move& advised,const Imagine& imagine) const {
    auto list=choices(t,h);
    if (list.size()==1) return list[0].move;
    auto scores=policy.logits(t,h,log,list,owner);
    std::vector<int> ids(list.size()), keep;
    std::iota(ids.begin(),ids.end(),0);
    std::sort(ids.begin(),ids.end(),[&](int a,int b){return scores[a]>scores[b];});
    const double high=scores[ids[0]];
    double sum=0;
    for (double v:scores) sum+=std::exp(v-high);
    for (int i:ids) if (int(keep.size())<width && (keep.empty() || std::exp(scores[i]-high)/sum>floor)) keep.push_back(i);
    int hint=-1;
    for (size_t i=0;i<list.size();++i) if (list[i].move.same(advised)) hint=int(i);
    if (hint<0) {
        hint=int(list.size());
        list.push_back({advised,0});
        scores.push_back(high-3);
    }
    if (std::find(keep.begin(),keep.end(),hint)==keep.end()) keep.push_back(hint);
    if (keep.size()==1 || t.resolved()) return advised;

    const auto start=std::chrono::steady_clock::now();
    const int me=t.turn;
    std::vector<double> total(keep.size());

    const uint64_t seed=viewSeed(t,h)^0xf08e3c5f27ULL^0x51;
    int done=0;
    for (const auto& world:imagine(worlds)) {
        for (size_t c=0;c<keep.size();++c) {
            Game g{t,world};
            History line=log;
            auto step=[&](const Move& m) {line.emplace_back(g.table,m); g.step(m);};
            step(list[keep[c]].move);
            for (int d=0;d<depth && !g.table.resolved();++d) {
                const auto& hand=g.hands[g.table.turn];
                step(drawn(policy,g.table,hand,line,owner,seed,d,done,worlds));
            }
            float v;
            if (g.table.resolved()) {
                const int net=g.table.score(me);
                v=utility(g.table,me,owner)[net<0 ? net+3 : net+2];
            } else {
                v=value(g,owner);
                if ((g.table.turn^me)&1) v=-v;
            }
            total[c]+=v;
        }
        ++done;
        if (std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()>seconds) break;
    }
    if (!done) return advised;
    int best=0;
    double top=-1e9;
    for (size_t c=0;c<keep.size();++c) {
        const double v=total[c]/done;
        if (v>top) {top=v; best=int(c);}
    }
    return list[keep[best]].move;
}
}
