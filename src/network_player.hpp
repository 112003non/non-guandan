// Connects the networks with the rule-based adviser below.
#pragma once
#include "neural.hpp"
#include "tempo_player.hpp"

namespace neural {
struct Live {
    tempo::Live base;
    Policy policy;
    Value value;
    Search search;
    Live():Live("core/network.txt","core/value.txt"){}

    Live(const std::string& net,const std::string& val):policy(Policy::load(net)),value(Value::load(val)){}

    struct Taste final : hybrid::Preference {
        const Policy& policy;
        int owner;
        Taste(const Policy& p,int o):policy(p),owner(o){}
        std::vector<double> logits(const Table& t,const Hand& h,const History& log,
                                   const std::vector<Choice>& list) const override {
            return policy.logits(t,h,log,list,owner);
        }
    };
};
}
