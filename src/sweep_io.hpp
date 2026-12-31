// A deal together with its public history.
#pragma once
#include "sweep.hpp"
namespace sweep {
struct Path {
    Game g;
    History events;
    void step(const Move& m) {
        if(events.size()>=432 || g.table.done())throw std::runtime_error("bad length");
        events.emplace_back(g.table,m);g.step(m);
    }
};
}
