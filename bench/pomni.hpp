#pragma once
#include "model.hpp"

struct Pomni {
    Model model{};
    std::vector<std::string> parts;

    explicit Pomni(int level, bool resting = false);
};
