#pragma once
#include <array>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <vector>

struct Point;
using Patch = std::array<Point, 16>;

struct Point {
    double x, y, z;
    const Patch* patch = nullptr;
    double u = 0, v = 0;

    template<std::size_t I>
    double get() const { return std::get<I>(std::tie(x, y, z)); }

    bool operator==(const Point& p) const { return x == p.x && y == p.y && z == p.z; }
};

template<> struct std::tuple_size<Point> : std::integral_constant<std::size_t, 3> {};
template<std::size_t I> struct std::tuple_element<I, Point> { using type = double; };

inline std::vector<Patch> loadPatches(std::istream& input) {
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
    Point p{0, 0, 0, &patch, u, v};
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
