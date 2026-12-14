#pragma once
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

struct Point {
    double x, y, z;
};

using Patch = std::array<Point, 16>;

inline std::vector<Patch> loadPatches(const char* path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open patch data");
    std::vector<Patch> patches;
    Patch patch;
    int row = 0;
    for (std::string line; std::getline(input, line);) {
        std::istringstream stream(line);
        double first;
        if (!(stream >> first)) {
            if (row) throw std::runtime_error("Incomplete patch");
            continue;
        }
        stream.seekg(0);
        for (int i = 0; i < 4; ++i) {
            auto& p = patch[4 * row + i];
            if (!(stream >> p.x >> p.y >> p.z)) throw std::runtime_error("Invalid control point");
        }
        if (!(stream >> std::ws).eof()) throw std::runtime_error("Extra coordinates");
        if (++row == 4) {
            patches.push_back(patch);
            row = 0;
        }
    }
    if (row || patches.empty()) throw std::runtime_error("Missing patch data");
    return patches;
}

inline auto basis(double t) {
    double s = 1 - t;
    return std::array<double, 4>{s*s*s, 3*t*s*s, 3*t*t*s, t*t*t};
}

inline Point evaluate(const Patch& patch, double u, double v) {
    auto a = basis(u), b = basis(v);
    Point p{};
    for (int i = 0; i < 16; ++i) {
        double w = a[i / 4] * b[i % 4];
        p.x += w * patch[i].x;
        p.y += w * patch[i].y;
        p.z += w * patch[i].z;
    }
    return p;
}

struct Camera {
    double azimuth, elevation;

    std::array<Point, 3> axes() const {
        double a = azimuth * std::acos(-1) / 180;
        double b = elevation * std::acos(-1) / 180;
        double c = std::cos(a), s = std::sin(a), h = std::cos(b), v = std::sin(b);
        return {{{c, -s, 0}, {s*v, c*v, h}, {-s*h, -c*h, v}}};
    }

    Point project(Point p) const {
        auto dot = [&](Point d) { return p.x*d.x + p.y*d.y + (p.z-60)*d.z; };
        auto [x, y, z] = axes();
        return {dot(x), dot(y), dot(z)};
    }
};
