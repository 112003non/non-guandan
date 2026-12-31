// The adviser's search: short simulations scored for both partners.
#pragma once
#include "style.hpp"
#include "tactics.hpp"
#include "routes.hpp"

namespace gd {
using TeamFeatures = std::array<float,30>;
using Reply = std::array<float,52>;
Reply replyFeatures(const Table& t,const Hand& h,const Choice& c);
struct TeamWeights {
    Evidence inference{};
    TeamFeatures synergy{};
    static TeamWeights load(const std::string& filename);
};
struct Insight {
    int mateOut = 0, mateLead = 0, enemyFirst = 0;
    Tactic tactic{};
    float routeScore=0, supportScore=0;
};
struct Plan {
    Decision decision;
    std::vector<Insight> effects;
    Routes paths{};
    int depth = 0;
    float shortExit = 0;
};

struct CandidateGuide {
    virtual void order(const Table&,const Hand&,std::vector<Choice>&,int width) const = 0;
    virtual ~CandidateGuide() = default;
};

void project(Game& example, const Move& action, int depth, Insight& effect,
             const Styles& stats, Tactic* track);
TeamFeatures teamFeatures(const Game& leaf, int seat, const Table& root, const Move& rootMove,
                          const Insight& effect, const Model& model);
Plan plan(const Table& t, const Hand& own, const History& trace,
          const Model& model, const TeamWeights& weights,
          Options opt, const Styles& past, const CandidateGuide* guide);
}
