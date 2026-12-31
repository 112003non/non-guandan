// The adviser's search: short simulations scored for both partners.
#include "weights.hpp"
#include "team.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace gd {
TeamWeights TeamWeights::load(const std::string& filename) {
    TeamWeights m;
    LocalWeights f(filename);
    std::string tag;
    size_t a,b;
    if (!(f >> tag >> a >> b) || tag != "GDTEAM" ||
        a != m.inference.size() || b != m.synergy.size())
        throw std::runtime_error("incompatible team model: " + filename);
    auto read = [&](auto& row) {
        for (float& v : row) if (!(f >> v) || !std::isfinite(v))
            throw std::runtime_error("invalid team model");
    };
    read(m.inference);
    read(m.synergy);
    return m;
}

void project(Game& g, const Move& action, int depth, Insight& effect, const Styles& stats, Tactic* track) {
    const int me = g.table.turn, mate = partner(me);
    const bool mateIn = g.table.left[mate] > 0;
    const bool racing = !g.table.finished;
    const int trick=g.table.trick;
    g.step(action);
    for (int k=0; k<depth && !g.table.resolved(); ++k) {
        const auto& t = g.table;
        const auto& h = g.hands[t.turn];
        if (track && t.turn==me && t.trick==trick && t.leader>=0 && (t.leader^me)&1) {
            ++track->contested;
            if (track->reply.n && beats(track->reply,t.top,t.level)) ++track->recovered;
            track=nullptr;
        } else if (t.turn==me) track=nullptr;
        effect.mateLead |= t.turn == mate && t.leader == -1;
        const auto moves=candidates(h,t.level,t.top);

        g.step(t.turn!=me && k<8 ? simulate(t,h,moves,stats) : quick(t,h,moves));
    }
    effect.mateOut = mateIn && !g.table.left[mate];
    effect.enemyFirst = racing && g.table.finished && ((me^g.table.order[0]) & 1);
}

TeamFeatures teamFeatures(const Game& leaf, int me, const Table& root, const Move& move,
                          const Insight& effect, const Model& model) {
    const Table& t = leaf.table;
    TeamFeatures x{};
    if (t.resolved()) return x;
    for (int i=0; i<4; ++i) {
        const int p = (me+i)%4;
        const auto& h = leaf.hands[p];
        const int w = h.count[wild(t.level)];
        int singles=0, powerCards=0, bombs=0;
        for (int r=2; r<=16; ++r) {
            const int n=h.rank[r] - (r==t.level ? w : 0);
            singles += n == 1 && power(r,t.level) < 13;
            powerCards += power(r,t.level) >= 14 ? n : 0;
            bombs += n >= 4;
        }
        x[i] = model.value(t,h,p);
        x[4+i] = singles;
        x[8+i] = powerCards + 1.5f*w;
        x[12+i] = bombs;
        x[16+i] = (t.turn == p && t.leader < 0) || t.leader == p;
    }
    int mate = partner(me);
    x[20] = effect.mateOut;
    x[21] = effect.mateLead;
    x[22] = effect.enemyFirst;
    x[23] = (root.left[mate]-t.left[mate])/6.f;
    x[24] = root.leader == mate && move.kind == Pass;
    x[25] = root.leader == mate && move.kind != Pass;
    x[26] = t.order[0] == mate;
    x[27] = t.order[0] == me;
    x[28] = move.bomb();
    x[29] = 1;
    return x;
}

namespace {
struct Finish {
    int best[Rocket+1]{}, bomb = 0;
    bool beatsMove(const Move& m, int level) const {
        return std::max(bomb,best[m.kind]) > m.strength(level);
    }
};
Finish exits(const Hand& h, int level) {
    Finish f;
    if (h.n && h.n <= 6) for (const Move& m : declarations(h,level)) {
        int& v = m.bomb() ? f.bomb : f.best[m.kind];
        v = std::max(v,m.strength(level));
    }
    return f;
}

void reserveHandoff(std::vector<Choice>& list, const Table& t,
                    const std::vector<Allocation>& worlds, int width) {
    if (int(list.size()) <= width) return;
    const int mate=partner(t.turn), after=t.next(t.turn);
    const bool canFeed = t.left[mate] && t.left[mate] <= 6;
    const bool danger = after != mate && t.left[after] <= 6;
    if (width >= 4 && (canFeed || danger)) {
        std::vector<std::pair<Finish,Finish>> possible;
        for (const auto& w : worlds)
            possible.emplace_back(exits(w[mate],t.level),
                                  danger ? exits(w[after],t.level) : Finish{});
        double high = -1e9;
        int best = -1;
        for (size_t j=0; j<list.size(); ++j) {
            const Move& m = list[j].move;
            if (!m.n || m.bomb()) continue;
            int success=0, exposed=0;
            for (const auto& [ally,enemy] : possible) {
                if (enemy.beatsMove(m,t.level)) ++exposed;
                else if (ally.beatsMove(m,t.level) && m.n == t.left[mate]) ++success;
            }
            const double priority=(success-exposed)/double(worlds.size())+.02*list[j].prior;
            if (priority > high) { high = priority; best = int(j); }
        }
        if (best >= width) std::swap(list[width-1],list[best]);
    }
    list.resize(width);
}

float estimate(const Game& g, int me, const Table& root, const Move& m,
               const Insight& effect, const Model& model, const TeamWeights& weights) {
    const Table& t = g.table;
    if (t.resolved()) return t.score(me);
    const auto x = teamFeatures(g,me,root,m,effect,model);
    float score = .52f*float(dot(weights.synergy,x)) + .48f*x[0];
    if (!t.finished) return std::clamp(score,-3.f,3.f);
    const int sign = (t.order[0]^me)&1 ? -1 : 1;
    return sign*std::clamp(score*sign,1.f,t.finished==1 ? 3.f : 2.f);
}
}

Plan plan(const Table& t, const Hand& own, const History& trace,
          const Model& model, const TeamWeights& weights, Options opt,
          const Styles& past, const CandidateGuide* guide) {
    if (t.done() || own.n != t.left[t.turn] || int(trace.size()) != t.ply ||
        opt.samples <= 0 || opt.width <= 0 || opt.depth < 0)
        throw std::invalid_argument("invalid team request");
    const int me = t.turn;
    const bool read = !trace.empty() || t.tribute;
    auto legal = candidates(own,t.level,t.top);
    Plan out;
    auto& d = out.decision;
    auto& list = d.choices;
    if (t.resolved()) list = {{quick(t,own,legal)}};
    else list = shortlist(t,own,legal,int(legal.size()));
    out.paths=routes(t,me,own,trace);
    const bool cover=!t.resolved() && t.leader==partner(me) &&
            t.left[t.leader] && list.size()==1 && list.front().move.bomb() && list.front().move.n==own.n;
    if (cover) list.push_back({Move{}});
    if (list.size() == 1) return out;

    Styles style{};
    style=profiles(trace,t.level,past);
    {
        const auto current=profiles(trace,t.level);
        for (int p=0; p<4; ++p) for (bool ally : {false,true}) {
            const auto n=ally ? Partner : Challenges;
            const float prev=adjustment(past[p],ally), now=adjustment(current[p],ally);
            if (past[p][n]<12 || now*prev<=0 || std::abs(adjustment(style[p],ally))<.055f)
                style[p][n]=0;
        }
    }

    const bool lead=t.leader<0;
    bool twoPlay=cover;
    std::vector<Choice> extra;
    if (lead && list.size()>1) {
        for (const auto& c : list) {
            Hand rest=own;
            rest.apply(c.move);
            if (rest.n>10 || !rest.n) continue;
            auto exits=declarations(rest,t.level);
            if (!exits.empty() && (c.move.bomb() ||
                    std::any_of(exits.begin(),exits.end(),[](auto& m){return m.bomb();}))) {
                extra.push_back(c);
                twoPlay=true;
            }
        }

        for (Kind k : {Single,Pair})
            for (const auto& c : list)
                if (c.move.kind==k && own.rank[c.move.key]==c.move.n &&
                    !c.move.count(wild(t.level))) { extra.push_back(c); break; }
    }
    if (!lead && t.leader!=partner(me)) {
        const Move* lo=nullptr;
        const Move* hi=nullptr;
        for (const auto& m:legal) if (m.bomb()) {
            if (!lo || beats(*lo,m,t.level)) lo=&m;
            if (!hi || beats(m,*hi,t.level)) hi=&m;
        }
        for (const auto& c:list)
            if ((lo && c.move.same(*lo)) || (hi && t.left[t.leader]<=6 && c.move.same(*hi)))
                extra.push_back(c);
    }
    if (!twoPlay && list.size()>1) {
        for (const auto& path:out.paths.choices) {
            const Move* best=nullptr;
            for (const Move& m:path.groups) {
                if (!beats(m,t.top,t.level)) continue;
                if (!best || beats(*best,m,t.level)) best=&m;
                if (lead) break;
            }
            if (best) extra.push_back({*best,movePrior(t,own,legal,*best)});
        }
    }
    opt.samples=std::max(opt.samples,twoPlay ? 128 : own.n<=10 ? 40 : 20);
    opt.depth=std::max(opt.depth,twoPlay ? 56 : own.n<=10 ? 32 : 18);
    if (!twoPlay) {
        const bool close=own.n<=10 || (t.left[me^1] && t.left[me^1]<=5) ||
                         (t.left[me^3] && t.left[me^3]<=5);
        opt.samples=std::max(opt.samples,close ? 64 : 36);
        opt.depth=std::max(opt.depth,close ? 40 : 26);
        opt.width=std::max(6,opt.width);
    }
    out.depth=opt.depth;
    Random rng{viewSeed(t,own)};
    Particles posterior;
    if (read) {
        posterior = infer(t,own,trace,weights.inference,std::max(72,4*opt.samples),rng);
    }

    std::vector<Allocation> worlds;
    if (read) {
        for (int i : posterior.draw(opt.samples,rng)) worlds.push_back(posterior.hands[i]);
    } else {
        for (int i=0; i<opt.samples; ++i) worlds.push_back(sampleDeal(t,own,rng).hands);
    }
    if (!lead && t.leader!=partner(me) &&
            t.left[t.leader]>=4 && t.left[t.leader]<=6) {
        int canExit=0;
        for (const auto& w:worlds)
            canExit+=!declarations(w[t.leader],t.level).empty();
        out.shortExit=float(canExit)/worlds.size();
    }
    if (guide && !twoPlay && int(list.size())>opt.width)
        guide->order(t,own,list,opt.width);
    reserveHandoff(list,t,worlds,opt.width);
    for (const auto& c : extra) {
        if (std::none_of(list.begin(),list.end(),[&](auto& a){return a.move.same(c.move);}))
            list.push_back(c);
    }
    const float first = list.front().prior;
    std::optional<Layout> layout;
    if (!twoPlay && own.n<=20) layout.emplace(own,t.level);
    d.samples = opt.samples;
    out.effects.resize(list.size());
    for (size_t j=0; j<list.size(); ++j) {
        Choice& c = list[j];
        Tactic& rule=out.effects[j].tactic;
        Hand rest=own;
        rest.apply(c.move);
        const bool tracking=lead && !twoPlay && !c.move.bomb() && own.n>5;
        if (tracking) rule.reply=returnPlay(rest,c.move,t.level);
        rule.bombScore=timing(t,c.move,rest);
        if (layout && !c.move.bomb()) {
            float loss=layout->cost(rest)-layout->cost(own)+(c.move.n ? .66f : 0.f);
            rule.layoutScore=-.19f*std::clamp(loss,-.45f,1.6f);
        }
        for (const auto& w : worlds) {
            Game leaf{t,w};
            Insight one;
            project(leaf,c.move,opt.depth,one,style,tracking ? &rule : nullptr);
            c.mean += estimate(leaf,me,t,c.move,one,model,weights);
            out.effects[j].mateLead += one.mateLead;
            out.effects[j].mateOut += one.mateOut;
            out.effects[j].enemyFirst += one.enemyFirst;
        }
        c.mean /= d.samples;
        c.score = c.mean + .073f*(c.prior-first);
        if (lead) {
            c.score = c.mean + .04f*(c.prior-first);
            if (twoPlay) {
                Hand rest=own;
                rest.apply(c.move);
                const auto exits=rest.n<=10 ? declarations(rest,t.level) : Moves{};

                if (!exits.empty()) {
                    c.score=c.mean;
                    const int a=t.left[me^1], b=t.left[me^3];
                    if (a>6 && b>6 && !c.move.bomb() &&
                        std::any_of(exits.begin(),exits.end(),[](auto& m){return m.bomb();}))
                        c.score+=.06f;
                }
            }
        }
        if (tracking) rule.returnScore=(.115f*rule.recovered-.08f*(rule.contested-rule.recovered))/d.samples;
        if (rule.layoutScore*rule.returnScore>0) rule.returnScore*=.4f;
        rule.returnScore*=.7f;
        rule.layoutScore*=.85f;
        rule.bombScore*=.8f;
        c.score+=rule.returnScore+rule.bombScore+rule.layoutScore;
        if (!twoPlay) {
            auto& effect=out.effects[j];
            effect.routeScore=routeScore(t,out.paths,c.move,rest);
            const int left=t.left[partner(me)];

            if (left && left<=10)
                effect.supportScore=(.19f*effect.mateOut+.075f*effect.mateLead-.11f*effect.enemyFirst)/d.samples;
            c.score+=effect.routeScore+effect.supportScore;
        }
    }

    for (int i=1; i<int(list.size()); ++i)
        for (int j=i; j>0 && list[j].score>list[j-1].score; --j) {
            std::swap(list[j],list[j-1]);
            std::swap(out.effects[j],out.effects[j-1]);
        }
    return out;
}
}
