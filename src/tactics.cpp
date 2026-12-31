// Hand layout, return plays and bomb timing.
#include "tactics.hpp"
#include <algorithm>

namespace gd {
namespace {
uint64_t unit(int face, int wc) { return 1ULL << (4*(face==wc ? 15 : rankOf(face)-2)); }
constexpr uint64_t high = 0x8888888888888888ULL;

bool fits(uint64_t have, uint64_t need) {
    const uint64_t lowOK=((have|high)-(need&~high))&high;
    return ((((have&~need) | (lowOK & ~(have^need))) & high)==high);
}
bool breaksBomb(const Hand& h, const Move& m, int level) {
    for (int i=0;i<m.n;++i) {
        const int r=rankOf(m.cards[i]);
        if (r<15 && h.rank[r]-(r==level?h.count[wild(level)]:0)>=4) return true;
    }
    return false;
}
}

uint64_t Layout::key(const Hand& h) const {
    uint64_t bits=0;
    for (int c=0; c<54; ++c) if (h.count[c]) bits+=unit(c,wc)*h.count[c];
    return bits;
}
Layout::Layout(const Hand& own, int level):wc(wild(level)) {
    std::unordered_map<uint64_t,float> patterns;
    for (const Move& m:candidates(own,level)) {
        uint64_t mask=0;
        for (int i=0;i<m.n;++i) mask+=unit(m.cards[i],wc);
        const int strength=m.strength(level);

        float cost = m.kind==Bomb || m.kind==Rocket ? -.25f :
                     m.kind==Straight || m.kind==Flush ? .74f :
                     m.kind>=Pairs ? .65f :
                     strength>=16 ? .12f : strength==15 ? .35f : strength==14 ? .55f :
                     m.kind==Single ? 1.14f : 1.f;
        auto entry=patterns.emplace(mask,cost);
        entry.first->second=std::min(entry.first->second,cost);
    }
    for (auto [mask,cost] : patterns)
        for (int i=0; i<16; ++i) if ((mask>>(i*4))&15)
            groups[i].push_back({mask,cost});
    memo.reserve(256);
}
float Layout::solve(uint64_t mask) {
    if (!mask) return 0;
    auto found=memo.find(mask);
    if (found!=memo.end()) return found->second;

    int first=__builtin_ctzll(mask)/4;
    float best=100;
    for (const Group& g:groups[first]) if (fits(mask,g.counts))
        best=std::min(best,g.cost+solve(mask-g.counts));
    memo.emplace(mask,best);
    return best;
}

Move returnPlay(const Hand& rest,const Move& opened,int level) {
    Move best;
    if (!opened.n || opened.bomb() || rest.n<opened.n) return best;
    for (const auto& m:candidates(rest,level,opened)) {
        if (m.kind!=opened.kind || breaksBomb(rest,m,level)) continue;
        if (!best.n || m.strength(level)>best.strength(level) ||
            (m.strength(level)==best.strength(level) && m.count(wild(level))<best.count(wild(level))))
            best=m;
    }
    return best;
}

float timing(const Table& t,const Move& m,const Hand& rest) {
    if (!m.bomb() || !rest.n || t.leader<0) return 0;
    const int mate=partner(t.turn), lead=t.leader;
    const bool one=rest.n<=10 && !declarations(rest,t.level).empty();
    const bool feed=t.left[mate]>0 && t.left[mate]<=2;
    if (lead==mate) return one ? -.04f : -.20f;
    const int left=t.left[lead];
    if (left==0 || left<=3) return one ? .14f : .085f;
    if (one) return .06f;
    if (feed) return .025f;
    if (left==4) return -.105f;
    if (left<=6) return 0;
    return m.kind==Flush || m.n>=5 ? -.15f : -.105f;
}
}
