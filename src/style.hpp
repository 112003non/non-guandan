// Per-seat counters such as how often a player leads low, answers or bombs.
#pragma once
#include "belief.hpp"

namespace gd {
enum Metric { Leads, Small, Long, Challenges, Answers, Partner, Over, Bombs,
              FacedBomb, Counter, Expected, ExpectedAlly, Metrics };
using Style = std::array<int, Metrics>;
using Styles = std::array<Style,4>;
int situation(const Event& e, int level);
Styles profiles(const History& history, int level, Styles past = {});
float adjustment(const Style& s, bool ally);
Move simulate(const Table& t, const Hand& h, const Moves& moves, const Styles& stats);
}
