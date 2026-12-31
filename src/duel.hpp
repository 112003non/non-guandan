// Exact solution when two players from opposing teams are left.
#pragma once
#include "reading.hpp"
#include <unordered_map>
namespace reading {
struct LastTwo {
    struct Play {int bits;Move m;};
    int me,other;
    std::vector<Play> sets[2];
    std::unordered_map<uint64_t,bool> memo;
    int budget=12000;
    bool stopped=false;
    void list(int who,const Hand& h,int level) {
        std::vector<int> cards;
        for(int c=0;c<54;++c)for(int n=h.count[c];n;--n)cards.push_back(c);
        for(int mask=(1<<h.n)-1;mask;--mask) {
            Hand a;
            for(int i=0;i<h.n;++i)if(mask>>i&1)a.add(cards[i]);
            for(auto& m:declarations(a,level))sets[who].push_back({mask,m});
        }
        std::stable_sort(sets[who].begin(),sets[who].end(),[](const auto& a,const auto& b){return a.m.n>b.m.n;});
    }
    bool wins(const Table& t,int a,int b) {
        if(!a || !b)return !a;
        uint64_t key=a|(uint64_t(b)<<10)|(uint64_t(t.turn)<<20)|(uint64_t(t.leader+1)<<22)|
                     (uint64_t(t.passes)<<25)|(uint64_t(t.top.kind)<<28)|
                     (uint64_t(t.top.key)<<32)|(uint64_t(t.top.n)<<37);
        auto found=memo.find(key);
        if(found!=memo.end())return found->second;
        if(--budget<0){stopped=true;return false;}
        bool them=t.turn!=me;
        int left=them?b:a;
        for(auto& p:sets[them])if((p.bits&left)==p.bits && beats(p.m,t.top,t.level)) {
            Table u=t;u.apply(p.m);
            const bool win=wins(u,them?a:a^p.bits,them?b^p.bits:b);
            if(stopped)return false;
            if(win!=them)return memo[key]=!them;
        }
        if(t.leader>=0) {
            Table u=t;u.apply({});
            const bool win=wins(u,a,b);
            if(stopped)return false;
            if(win!=them)return memo[key]=!them;
        }
        return memo[key]=them;
    }
    Move choose(const Table& t,const Hand& h,Move ref) {
        if(t.finished!=2 || t.resolved() || ref.n==h.n)return ref;
        me=t.turn;other=t.next(me);
        if(t.left[me]+t.left[other]>13 || std::max(h.n,t.left[other])>9)return ref;
        Hand opp;
        for(int c=0;c<54;++c) {
            int z=2-t.shown.count[c]-h.count[c];
            if(z<0)throw std::runtime_error("public count");
            if(z)opp.add(c,z);
        }
        if(opp.n!=t.left[other])throw std::logic_error("remaining cards");
        list(0,h,t.level);list(1,opp,t.level);
        int a=(1<<h.n)-1,b=(1<<opp.n)-1;
        auto works=[&](const Play& p) {Table u=t;u.apply(p.m);return wins(u,a^p.bits,b);};
        if(t.leader>=0)sets[0].push_back({0,{}});
        auto it=std::find_if(sets[0].begin(),sets[0].end(),[&](auto& v){return v.m.same(ref);});
        if(it==sets[0].end())throw std::logic_error("missing legal subset");
        if(works(*it) || stopped)return ref;
        for(auto& p:sets[0])if((!p.bits || beats(p.m,t.top,t.level)) && !p.m.same(ref)) {
            const bool win=works(p);
            if(stopped)return ref;
            if(win)return p.m;
        }
        return ref;
    }
};
}
