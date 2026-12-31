// A small position estimate from one hand and the public table.
#pragma once
#include "game.hpp"
#include <string>

namespace gd {
constexpr int Inputs = 52, Hidden = 48;
using Features = std::array<float, Inputs>;
using Layer = std::array<float, Hidden>;
Features observe(const Table& t, const Hand& h, int me);

struct Model {
    std::array<Layer, Inputs> w{};
    Layer bias{}, head{};
    float intercept = 0;
    float forward(const Features& x, Layer& hidden) const;
    float value(const Table& t, const Hand& h, int seat) const;
    static Model load(const std::string& path);
};
}
