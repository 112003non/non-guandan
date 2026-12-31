// The adviser: proposes a move that the networks then compare with their own.
#pragma once
#include "weights.hpp"
#include "move_features.hpp"
#include <utility>

namespace hybrid {
using namespace gd;

struct Preference {
    virtual ~Preference()=default;
    virtual std::vector<double> logits(const Table&,const Hand&,const History&,const std::vector<Choice>&) const=0;
};
inline thread_local const Preference* preference=nullptr;
inline thread_local const History* searched=nullptr;
struct Prefer {
    explicit Prefer(const Preference& p) {preference=&p;}
    ~Prefer() {preference=nullptr; searched=nullptr;}
    Prefer(const Prefer&)=delete;
};
struct Agent final : CandidateGuide {
    Model model;
    TeamWeights team;
    RankingPolicy residual;
    choice::Weights actor{};
    int slots=0;
    double lead=0, support=0, respond=0;
    explicit Agent(const std::string& folder) :
        model(Model::load(folder+"/estimate.txt")), team(TeamWeights::load(folder+"/team.txt")),
        residual(RankingPolicy::load(folder+"/policy.txt")) {
        LocalWeights file(folder+"/choice.txt");
        actor=choice::loadChoice(file);
        LocalWeights params(folder+"/mix.txt");
        std::string tag;
        if (!(params>>tag>>slots>>lead>>support>>respond) || tag!="GDH1" || slots<0 || slots>4)
            throw std::invalid_argument("bad team policy");
        for (double a:{lead,support,respond})
            if (!std::isfinite(a) || a<0 || a>.32) throw std::invalid_argument("bad mixture");
        if (params>>tag) throw std::invalid_argument("trailing policy fields");
    }

    void order(const Table& t,const Hand& own,std::vector<Choice>& list,int width) const override {
        if (slots==0 || int(list.size())<=width) return;
        int keep=std::max(1,width-slots);
        for (int i=1;i<std::min(width,3);++i)
            if (!list[i].move.n || list[i].move.bomb()) keep=std::max(keep,i+1);
        std::vector<std::pair<double,int>> ranking;
        for (int j=keep;j<int(list.size());++j)
            ranking.emplace_back(-dot(actor,choice::features(t,own,list[j])),j);
        std::partial_sort(ranking.begin(),ranking.begin()+(width-keep),ranking.end());
        std::vector<Choice> picked;
        for (int j=keep;j<width;++j) picked.push_back(list[ranking[j-keep].second]);

        for (int j=keep;j<width;++j) {
            auto found=std::find_if(list.begin()+j,list.end(),[&](const Choice& c) {
                return c.move.same(picked[j-keep].move);
            });
            if (found==list.end()) throw std::logic_error("lost proposal");
            std::iter_swap(list.begin()+j,found);
        }
    }
    Plan search(const Table& t,const Hand& h,const History& log,const Styles& past) const {
        if (preference) searched=&log;
        return plan(t,h,log,model,team,{},past,slots?this:nullptr);
    }
    std::vector<double> adjustments(const Table& t,const Hand& h,const Plan& p) const {
        double scale=t.leader<0 ? lead : t.leader==partner(t.turn) ? support : respond;
        std::vector<double> x;
        if (preference) x=preference->logits(t,h,*searched,p.decision.choices);
        else for (const auto& c:p.decision.choices) x.push_back(dot(actor,choice::features(t,h,c)));
        double best=*std::max_element(x.begin(),x.end());
        for (auto& value:x) value=scale*std::clamp(value-best,-3.,0.);
        return x;
    }

    std::vector<double> rank(const Table& t,const Hand& h,Plan& p) const {
        residual.apply(t,h,p);
        if (!RankingPolicy::eligible(h,p)) return {};
        auto scores=adjustments(t,h,p);
        for (size_t i=0;i<scores.size();++i) scores[i]+=p.decision.choices[i].score;
        return scores;
    }
};
}
