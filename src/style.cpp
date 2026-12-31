// Per-seat counters such as how often a player leads low, answers or bombs.
#include "style.hpp"
#include <algorithm>

namespace gd {
int situation(const Event& e, int level) {
    const Move& m=e.target;
    const int group=m.bomb() ? 3 : m.kind==Single ? 0 : m.kind==Pair ? 1 : 2;
    const bool high=m.bomb() ? m.strength(level)>=500 : m.strength(level)>=13;
    return (e.leader==partner(e.seat) ? 8 : 0) + 2*group + high;
}

Styles profiles(const History& history, int level, Styles past) {
    constexpr int reference[]{777,383,563,288,439,289,150,34,403,62,133,33,71,12,4,5};
    for (const auto& e : history) {
        auto& s=past[e.seat];
        const auto& m=e.played;
        s[Bombs]+=m.bomb();
        if (e.leader < 0) {
            ++s[Leads];
            s[Small]+=m.kind<=Pair;
            s[Long]+=m.n>=5;
        } else {
            bool ally=e.leader==partner(e.seat);
            ++s[ally ? Partner : Challenges];
            s[ally ? Over : Answers]+=m.n>0;
            s[ally ? ExpectedAlly : Expected]+=reference[situation(e,level)];
            if (e.target.bomb() && !ally) {
                ++s[FacedBomb];
                s[Counter]+=m.n>0;
            }
        }
    }
    return past;
}

float adjustment(const Style& s, bool ally) {
    const int n=s[ally ? Partner : Challenges];
    if (n<4) return 0;

    const float delta=s[ally ? Over : Answers]-s[ally ? ExpectedAlly : Expected]*.001f;
    return std::clamp(delta/(n+16),-.18f,.18f);
}

Move simulate(const Table& t, const Hand& h, const Moves& moves, const Styles& stats) {
    if (t.leader<0 || moves.size()<2) return quick(t,h,moves);
    const float shift=adjustment(stats[t.turn],t.leader==partner(t.turn));
    if (std::abs(shift)<.015f) return quick(t,h,moves);
    const auto options=shortlist(t,h,moves,3);
    if (options.size()<2) return options.front().move;
    auto value=[&](const Choice& c){return c.prior+(c.move.n ? 6*shift : 0);};
    return std::max_element(options.begin(),options.end(),[&](auto& a,auto& b){return value(a)<value(b);})->move;
}
}
