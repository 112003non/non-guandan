// Runs one complete decision.
#include "relay.hpp"
#include "player.hpp"

namespace relay {
using namespace gd;

Move chooseMove(const Table& opening,const Table& t,const Hand& h,const History& log,const Styles& past,
             int owner,int people) {
    // Replay the public record so every past turn can be judged with what was known then.
    seats::Record rec;
    Table u=opening;
    History prefix;
    for(const auto& event:log){
        if(event.seat!=u.turn)throw std::logic_error("history turn");
        rec.add(u,prefix);
        prefix.push_back(event);
        u.apply(event.played);
    }
    if(u.left!=t.left||u.turn!=t.turn||u.ply!=t.ply)throw std::logic_error("history mismatch");

    // The networks are loaded once. Everything about a single decision is dropped at the end.
    static const auto engine=std::make_unique<::relayplayer::RelayPlayer>();
    auto& player=*engine;
    struct Release {
        ::relayplayer::RelayPlayer& p;
        ~Release(){
            p.record=nullptr; p.look.turns.clear(); p.look.order.clear();
            for(auto& seat:p.look.seat)seat=seats::Looker::Seat{};
            p.look.ply=-1; p.first.clear(); p.cache.clear();
        }
    } release{player};
    player.begin(rec,people);
    const auto m=player.baseMove(t,h,log,past,owner,2);
    if(player.expired()||owner<0)return m;
    // At level Ace a second look compares the chosen move with a few alternatives.
    const auto review=player.review(t,h,log,past,owner,m);
    return player.expired()?m:review;
}
}
