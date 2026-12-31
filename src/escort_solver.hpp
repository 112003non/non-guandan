// Exact solution of small endings with three players.
#pragma once
#include "reader.hpp"
#include <unordered_map>
namespace escort {
using namespace gd;

struct Three {
    struct Option { unsigned mask; Move m; };
    using Hands=std::array<unsigned,4>;
    std::vector<Option> options[4];
    Hands full{};
    int lone,limit;
    std::unordered_map<uint64_t,bool> cache;
    bool stopped=false;
    static bool fits(const Table& t) {
        return t.finished==1 && *std::max_element(t.left.begin(),t.left.end())<=7 &&
               std::accumulate(t.left.begin(),t.left.end(),0)<=15;
    }
    Three(const Table& t,const Allocation& a,int budget=4200):lone(partner(t.order[0])),limit(budget) {
        if(!fits(t))throw std::logic_error("three-seat cutoff");
        for(int s=0;s<4;++s)if(t.left[s]) {
            const auto& h=a[s];
            if(h.n!=t.left[s])throw std::logic_error("bad sample");
            int card[8],k=0;
            for(int c=0;c<54;++c)for(int i=0;i<h.count[c];++i)card[k++]=c;
            full[s]=(1u<<k)-1;
            for(unsigned bits=full[s];bits;--bits) {
                Hand selected;
                for(int i=0;i<k;++i)if((bits>>i)&1)selected.add(card[i]);
                for(auto& m:declarations(selected,t.level))options[s].push_back({bits,m});
            }
            std::stable_sort(options[s].begin(),options[s].end(),[](const auto& a,const auto& b){
                return a.m.n>b.m.n;
            });
        }
        cache.reserve(256);
    }
    bool passA(const Table& t,Hands cards) {
        if(!cards[lone])return true;
        if(t.done())return false;
        int p=t.turn;
        uint64_t key=0;
        for(int i=0;i<4;++i)key=(key<<7)|cards[i];
        key=(key<<2)|p;key=(key<<3)|(t.leader+1);key=(key<<2)|t.passes;
        key=(key<<4)|t.top.kind;key=(key<<11)|t.top.strength(t.level);
        auto v=cache.find(key);
        if(v!=cache.end())return v->second;
        if(--limit<0){stopped=true;return false;}
        const bool want=p==lone;
        auto wins=[&](const Move& m,unsigned bits) {
            Table child=t;child.apply(m);
            Hands next=cards;next[p]^=bits;
            return passA(child,next)==want;
        };
        if(t.leader==partner(p)) {
            const bool good=wins({},0);
            if(stopped)return false;
            if(good)return cache[key]=want;
        }
        for(auto& op:options[p])if((op.mask&cards[p])==op.mask && beats(op.m,t.top,t.level)) {
            const bool good=wins(op.m,op.mask);
            if(stopped)return false;
            if(good)return cache[key]=want;
        }
        if(t.leader>=0 && t.leader!=partner(p)) {
            const bool good=wins({},0);
            if(stopped)return false;
            if(good)return cache[key]=want;
        }
        return cache[key]=!want;
    }
    bool after(const Table& root,const Move& m) {
        auto a=full;
        if(m.n) {
            auto& list=options[root.turn];
            auto it=std::find_if(list.begin(),list.end(),[&](auto& x){return m.same(x.m);});
            if(it==list.end())throw std::logic_error("invalid candidate");
            a[root.turn]^=it->mask;
        } else if(root.leader<0)throw std::logic_error("pass on lead");
        auto t=root;t.apply(m);
        return passA(t,a);
    }
};
}
