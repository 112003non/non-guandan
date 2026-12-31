// Ways to split a hand: go out fast, keep control, or help partner.
#include "routes.hpp"
#include <algorithm>
#include <cmath>

namespace gd {
namespace {
float cost(Kind k, int strength, Aim aim) {
    if (k>=Bomb) return aim==Sprint ? .72f : k==Bomb && strength<500 ? -.40f : -.65f;
    if (aim==Sprint) return 1.f+(k==Single && strength<=11 ? .10f : 0);
    if (k>=Straight) return (k==Straight ? .75f : .58f) - .035f*(strength-7);
    if (strength>=16) return strength==17 ? -.37f : -.06f;
    if (strength>=14) return strength==15 ? .09f : .40f;
    if (aim==Support && strength<=9 && k<=Pair) return .84f;
    return (k==Single ? 1.23f : 1.04f) - .055f*std::max(0,strength-10);
}

float standing(int r, int n, int level, Aim aim) {
    if (!n) return 0;
    const int p=power(r,level);
    if (n>=4) return cost(Bomb,n*100+p,aim);
    return cost(Kind(n),p,aim);
}

Moves partition(Hand h, int level, Aim aim, const Move& reserve) {
    Moves groups;
    if (reserve.n) { h.apply(reserve); groups.push_back(reserve); }
    const int wc=wild(level);
    while (h.n) {
        const auto moves=candidates(h,level);
        float best=-1e6f;
        Move take;
        int counts[17]{};
        for (int r=2;r<=16;++r) counts[r]=h.rank[r]-(r==level?h.count[wc]:0);
        for (const auto& m:moves) {
            if (m.n==h.n) { take=m; break; }
            const int w=m.count(wc);

            if (!w && m.kind<=Triple && counts[m.key]!=m.n) continue;
            float value=-cost(m.kind,m.strength(level),aim);
            if (w) value+=w*(aim==Sprint ? .85f : -.13f);
            int used[17]{};
            for (int i=0;i<m.n;++i)
                if (m.cards[i]!=wc) ++used[rankOf(m.cards[i])];
            for (int r=2;r<=16;++r) if (used[r]) {
                value+=standing(r,counts[r],level,aim)-standing(r,counts[r]-used[r],level,aim);
            }

            value+=.004f*m.n-.018f*w+(m.bomb() ? .03f : 0);
            if (value>best) { best=value; take=m; }
        }
        groups.push_back(take);
        h.apply(take);
    }
    return groups;
}

float situation(const Table& t,int me,const Routes& paths,const Move& m) {
    if (m.bomb()) return 0;
    float value=0;
    const int mate=partner(me);
    const float low=std::clamp((16-m.strength(t.level))/10.f,.05f,1.f);
    for (int p=0;p<4;++p) if (p!=me && t.left[p]) {
        const float need=t.left[p]==m.n ? (m.n<=2 ? 4.5f : 1.45f) : 0.f;
        const float interest=std::clamp(paths.signals[p][m.kind],-1.f,1.f);
        value+=(p==mate ? 1.f : p==t.next(me) ? -1.f : -.70f)*low*(interest+need);
    }
    return value;
}

int cover(const Moves& groups,int i,int level) {
    int index=-1;
    for (int j=0;j<int(groups.size());++j) {
        const auto& m=groups[j];
        if (m.kind==groups[i].kind && beats(m,groups[i],level) &&
            (index<0 || beats(m,groups[index],level))) index=j;
    }
    return index;
}
}

Routes routes(const Table& t, int me, const Hand& h, const History& trace) {
    Routes paths;
    if (!h.n || t.done()) return paths;
    float discount=1.f;
    for (auto i=trace.rbegin();i!=trace.rend() && discount>.08f;++i,discount*=.93f) {
        if (i->seat==me) continue;
        auto& row=paths.signals[i->seat];
        if (i->played.n) {
            row[i->played.kind]+=discount*(i->leader<0 ? .42f : .22f);
        } else if (i->leader!=partner(i->seat) && i->leader>=0 && !i->target.bomb()) {
            row[i->target.kind]-=discount*std::clamp((17-i->target.strength(t.level))*.09f,.08f,.9f);
        }
    }

    Hand opening=h;
    for (const auto& e:trace) if (e.seat==me) opening.apply(e.played,1);
    const int mate=partner(me), left=t.left[mate];
    const int enemy=std::min(t.left[me^1] ? t.left[me^1] : 99,t.left[me^3] ? t.left[me^3] : 99);
    const bool help=left && (left<=6 || left+6<h.n || t.leader==mate);
    const Aim preferred=help ? Support : enemy<=6 ? Control : Sprint;
    for (Aim aim : {preferred,Control,Sprint,Support}) {
        if (std::any_of(paths.choices.begin(),paths.choices.end(),[&](const auto& r){return r.aim==aim;})) continue;
        Move reserve;
        if (aim==Support && left && left<=6 && h.n>left) {
            float best=-1e6f;
            for (const auto& m:candidates(h,t.level)) if (!m.bomb() && m.n==left) {
                const float score=situation(t,me,paths,m)-.12f*m.strength(t.level)-m.count(wild(t.level))
                        -(m.kind<=Triple && h.rank[m.key]>=4 ? 1.5f : 0.f);
                if (score>best) { reserve=m; best=score; }
            }
        }
        auto groups=partition(opening,t.level,aim,{});
        for (const auto& e:trace) if (e.seat==me && e.played.n) {
            auto used=std::find_if(groups.begin(),groups.end(),[&](const Move& m){return m.same(e.played);});
            if (used==groups.end()) { groups.clear(); break; }
            groups.erase(used);
        }
        const bool intact=!groups.empty() && (!reserve.n ||
            std::any_of(groups.begin(),groups.end(),[&](const Move& m){return m.same(reserve);}));
        if (!intact) groups=partition(h,t.level,aim,reserve);
        std::vector<std::pair<float,int>> order;
        for (int i=0;i<int(groups.size());++i) {
            const auto& m=groups[i];
            int back=cover(groups,i,t.level);
            float retake=back<0 ? 0.f : std::max(.1f,.18f*(groups[back].strength(t.level)-9));
            float score=(aim==Sprint ? .41f : .12f)*m.n-.10f*m.strength(t.level)
                    +(aim==Control ? 1.45f : .62f)*retake
                    +(aim==Support ? 2.f : .68f)*situation(t,me,paths,m);
            if (m.bomb()) score=-9.f-.001f*m.strength(t.level);
            order.emplace_back(-score,i);
        }
        std::sort(order.begin(),order.end());
        Route route{aim,{},-1,intact};
        for (auto entry:order) route.groups.push_back(groups[entry.second]);
        route.cover=cover(route.groups,0,t.level);
        paths.choices.push_back(std::move(route));
    }
    return paths;
}

bool equivalentGroup(const Move& a,const Move& b,int level) {
    if (a.kind!=b.kind || a.key!=b.key || a.aux!=b.aux || a.n!=b.n) return false;
    if (a.bomb()) return a.same(b);

    if (a.count(wild(level))!=b.count(wild(level))) return false;
    if (!a.count(wild(level))) return true;
    int diff[17]{};
    for (int i=0;i<a.n;++i) { ++diff[rankOf(a.cards[i])]; --diff[rankOf(b.cards[i])]; }
    for (int r=2;r<=16;++r) if (diff[r]) return false;
    return true;
}

float routeScore(const Table& t,const Routes& paths,const Move& m,const Hand& rest) {
    const int me=t.turn, mate=partner(me);
    if (!m.n || m.n==t.left[me] || paths.choices.empty()) return 0;
    const bool urgent=(t.left[me^1] && t.left[me^1]<=4) || (t.left[me^3] && t.left[me^3]<=4);
    float value=0;
    for (const auto& path:paths.choices) {
        const bool primary=&path==&paths.choices.front();
        bool kept=false;
        for (const auto& group:path.groups) if (equivalentGroup(group,m,t.level)) {
            kept=true;
            if (t.leader<0 && &group==&path.groups.front()) value+=primary ? .048f : .019f;
            break;
        }
        if (!kept && !m.bomb()) value-=(primary ? .064f : .034f)*(urgent ? .25f : 1.f);
    }

    const bool earlyTrump=m.bomb() && t.leader<0 && t.left[me]>10 && t.left[mate]>6;
    if ((!m.bomb() || earlyTrump) && !urgent) {
        auto price=[&](const Moves& groups){
            float total=0;
            for (const Move& g:groups) total+=cost(g.kind,g.strength(t.level),Control);
            return total;
        };
        for (const auto& path:paths.choices) if (path.aim==Control) {
            const float loss=price(partition(rest,t.level,Control,{}))-price(path.groups)+.67f;
            value-=(t.left[me]>20 ? .20f : .12f)*std::clamp(loss,-.55f,1.6f);
        }
    }
    if (t.leader<0) value+=.045f*std::clamp(situation(t,me,paths,m),-2.f,2.f);
    if (t.leader==mate && t.left[mate] && t.left[mate]<=6 && !urgent) value-=.10f;
    return value;
}
}
