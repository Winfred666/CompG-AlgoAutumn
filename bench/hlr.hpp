#pragma once
#include "../src/surface.hpp"
#include <optional>

constexpr int steps = 32;
struct Curve {
    const Patch& patch;
    int axis;
    double s;
    std::array<std::optional<bool>, steps> reference{};

    bool boundary() const { return s == 0 || s == 1; }

    const Point& pole(int i) const {
        return patch[axis ? 12 * int(s) + i : 4 * i + 3 * int(s)];
    }

    Point sample(double t) const {
        return axis ? evaluate(patch, s, t) : evaluate(patch, t, s);
    }
};

void plate();
std::vector<Curve> benchmark(const std::vector<Patch>& scene, Camera view, int density);
