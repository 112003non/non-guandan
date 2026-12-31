// Reads one named parameter file handed over by JavaScript.
#pragma once
#include <sstream>
#include <string>

std::string weightBytes(const std::string&);
class LocalWeights : public std::istringstream {
public:
    explicit LocalWeights(const std::string& name, std::ios_base::openmode mode=std::ios::in)
        : std::istringstream(weightBytes(name),mode|std::ios::in){}
};
