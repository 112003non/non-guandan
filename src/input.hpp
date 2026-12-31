// Reads one bounded integer.
#pragma once
#include <istream>
#include <stdexcept>
namespace choice {
inline int number(std::istream& in,int lo,int hi) {
    int n;
    if (!(in>>n) || n<lo || n>hi) throw std::invalid_argument("bad input field");
    return n;
}
}
