// Policy network (which move) and value network (how the deal ends).
#pragma once
#include "move_features.hpp"
#include <functional>

namespace neural {
using namespace gd;
using Values = std::vector<float>;

struct Policy {
    int inputs=0, features=0, wide=0, narrow=0;
    Values state, action, bias1, mix, bias2, out, direct;
    std::vector<double>(*quick)(const Policy&,const Table&,const Hand&,const History&,const std::vector<Choice>&,int)=nullptr;
    static Policy load(const std::string& path);

    std::vector<double> logits(const Table& t,const Hand& h,const History& log,
                               const std::vector<Choice>& list,int owner) const;
    Move play(const Table& t,const Hand& h,const History& log,int owner) const;
};

struct Value {
    int inputs=0, wide=0, narrow=0;
    Values hidden, bias1, mix, bias2, out, bias3;
    static Value load(const std::string& path);

    float operator()(const Game& g,int owner) const;
};

std::vector<Choice> choices(const Table& t,const Hand& h);

Move drawn(const Policy&,const Table&,const Hand&,const History&,int owner,
           uint64_t seed,int depth,int world,int worlds);

struct Search {
    int worlds=96, width=6, depth=16;
    double floor=.004;
    double seconds=1.5;
    using Imagine = std::function<std::vector<Allocation>(int)>;

    Move choose(const Policy& policy,const Value& value,const Table& t,const Hand& h,
                const History& log,int owner,const Move& advised,const Imagine& imagine) const;
};
}
