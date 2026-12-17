#pragma once
#include "model.hpp"
#include <filesystem>
#include <optional>

struct Interval {
    double first, last;
    std::optional<bool> visible;
};

using Reference = std::vector<std::vector<Interval>>;

constexpr int steps = 32;
using Labels = std::array<std::optional<bool>, steps>;

std::vector<Labels> midpointLabels(const Reference& reference);

struct ReferenceCache {
    std::filesystem::path directory;
    std::string mode;
    bool generated = false;

    Reference get(const Model& model, Camera view, int density, const std::vector<Curve>& curves);
};
