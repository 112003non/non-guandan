// Text request format: checks the input, replays the public history and prints one move.
#pragma once
#include "relay.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include <string>

using namespace gd;
namespace {
int readInt(int low, int high) {
    int x;
    if (!(std::cin >> x) || x < low || x > high)
        throw std::invalid_argument("invalid number in request");
    return x;
}

Hand readHand(int limit) {
    int n = readInt(0, limit);
    Hand h;
    while (n--) {
        int c = readInt(0, 53);
        if (h.count[c] >= 2) throw std::invalid_argument("more than two copies of card");
        h.add(c);
    }
    return h;
}

Move readMove(const Table& t, const Hand* hand) {
    const Kind kind = Kind(readInt(0, 10));
    int key = readInt(0, 16);
    int aux = readInt(0, 16);
    Hand selected = readHand(10);
    if (selected.n > t.left[t.turn] || (hand && !hand->contains(selected)))
        throw std::invalid_argument("cards not in hand");
    for (int c = 0; c < 54; ++c)
        if (t.shown.count[c] + selected.count[c] > 2)
            throw std::invalid_argument("card already played");
    for (const auto& m : declarations(selected, t.level, t.top))
        if (m.kind == kind && m.key == key && m.aux == aux) return m;
    throw std::invalid_argument("illegal play");
}

void writeMove(const Move& m) {
    std::cout << "[" << int(m.kind) << "," << m.key << "," << m.aux;

    auto sorted = m.cards;
    std::sort(sorted.begin(), sorted.begin() + m.n);
    for (int i = 0; i < m.n; ++i) std::cout << "," << int(sorted[i]);
    std::cout << "]";
}
}

static int runRequest() {
    std::string op;
    uint64_t seed;
    if (!(std::cin >> op >> seed)) throw std::invalid_argument("no request");
    const int level = readInt(2, 14);
    const int first = readInt(0, 3);
    const bool exchanged=op.rfind("exchange_",0)==0;
    if (exchanged) op.erase(0,9);
    const bool resisted=op.rfind("anti_",0)==0;
    if (resisted) op.erase(0,5);
    const bool external = op == "advise";
    if (!external && op != "step") throw std::invalid_argument("unknown request");
    Game g;
    if (external) { g.table.level = level; g.table.turn = first; }
    else g = deal(seed, level, first);
    if (exchanged) {
        g.table.tribute=true;
        const int pairs=readInt(1,2);
        int used=0;
        for (int j=0;j<pairs;++j) {
            const int donor=readInt(0,3), winner=readInt(0,3);
            const int gift=readInt(0,53), back=readInt(0,53);
            const int mask=(1<<donor)|(1<<winner);
            if (donor==winner || (used&mask) || gift==wild(level) ||
                (!external && (!g.hands[donor].count[gift] || !g.hands[winner].count[back])))
                throw std::invalid_argument("invalid exchange");
            used|=mask;
            g.table.received[donor]=back;
            g.table.received[winner]=gift;
            g.table.ceiling[donor]=power(rankOf(gift),level);
            if (external) continue;
            g.hands[donor].add(gift,-1);
            g.hands[winner].add(back,-1);
            g.hands[donor].add(back);
            g.hands[winner].add(gift);
        }
    }
    if (resisted) {
        const int mask=readInt(1,15);
        if ((mask&(mask-1)) && mask!=5 && mask!=10) throw std::invalid_argument("invalid donors");
        g.table.tribute=true;
        for (int p=0;p<4;++p) if (!(mask&(1<<p))) {
            g.table.ceiling[p]=16;
            if (!external && g.hands[p].count[53]) throw std::invalid_argument("invalid anti-tribute");
        }
    }
    const Table opening = g.table;
    Table& t = g.table;

    History history;
    auto play = [&](const Move& move) {
        history.emplace_back(t,move);

        if (external) t.apply(move);
        else g.step(move);
    };
    int n = readInt(0, 432);
    while (n>0) {
        if (t.done()) throw std::invalid_argument("play after end");
        if (t.resolved()) throw std::invalid_argument("game over");
        play(readMove(t, external ? nullptr : &g.hands[t.turn]));
        --n;
    }
    if (t.resolved()) throw std::invalid_argument("game over");
    if (external) {
        g.hands[t.turn] = readHand(27);
        const auto& own = g.hands[t.turn];
        if (own.n != t.left[t.turn]) throw std::invalid_argument("wrong number of cards");
        for (int c = 0; c < 54; ++c)
            if (own.count[c] + t.shown.count[c] > 2) throw std::invalid_argument("card already played");
    }
    Styles past{};
    for (auto& row : past) for (int& x : row) x=readInt(0,1000000000);
    const int owner=readInt(0,2)-1, people=readInt(0,15);
    writeMove(relay::chooseMove(opening,t,g.hands[t.turn],history,past,owner,people));
    return 0;
}
