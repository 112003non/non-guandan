// The one call the rest of the program needs: a position in, a move out.
#pragma once
#include "team.hpp"

namespace relay {
// opening: the table before the first play. h: the cards of the player to move.
// owner: the partnership playing its own Ace level, or -1. people: bit n is set when seat n is a person.
gd::Move chooseMove(const gd::Table& opening,const gd::Table&,const gd::Hand&,const gd::History&,const gd::Styles&,
                 int owner,int people);
}
