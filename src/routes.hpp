// Ways to split a hand: go out fast, keep control, or help partner.
#pragma once
#include "belief.hpp"

namespace gd {
enum Aim { Sprint, Control, Support };
struct Route {
    Aim aim;
    Moves groups;
    int cover = -1;
    bool intact=false;
};
struct Routes {
    std::vector<Route> choices;

    std::array<std::array<float,Rocket+1>,4> signals{};
};
Routes routes(const Table& t, int seat, const Hand& hand, const History& trace);
float routeScore(const Table& t, const Routes& paths, const Move& m, const Hand& rest);
bool equivalentGroup(const Move& a, const Move& b, int level);
}
