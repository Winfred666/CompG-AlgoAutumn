#pragma once
#include "../surface.hpp"

namespace polygon {

constexpr int bands = 3, cells = 32, steps = bands * cells;
constexpr int tileSize = 16, curves = 2 * (bands + 1);
constexpr double tolerance = 1e-8;
using Grid = std::vector<Point>;
using Intervals = std::vector<std::pair<double, double>>;

enum Layer { Iso, Boundary, Silhouette };

struct Stroke {
    Layer layer;
    int start, delta, count;
    Intervals spans;
};

using Lines = std::vector<std::vector<Stroke>>;

inline std::vector<double> parameters(int count) {
    std::vector<double> knots;
    for (int i = 0; i <= count; ++i) knots.push_back(double(i)/count);
    return knots;
}

struct Mesh {
    int stride;
    std::vector<Grid> nodes;
    std::vector<std::vector<std::array<int, 3>>> tiles;

    Mesh(const std::vector<Patch>& scene, const std::vector<double>& knots)
        : stride(knots.size()), nodes(scene.size()) {
        for (std::size_t p = 0; p < scene.size(); ++p) {
            nodes[p].reserve(stride*stride);
            for (double u : knots)
                for (double v : knots)
                    nodes[p].push_back(evaluate(scene[p], u, v));
        }
        int n = stride-1, tilesAcross = (n+tileSize-1)/tileSize;
        tiles.resize(tilesAcross*tilesAcross);
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                int a = i*stride+j, b = a+stride;
                auto& tile = tiles[i/tileSize*tilesAcross + j/tileSize];
                tile.push_back({a, b, b+1});
                tile.push_back({a, b+1, a+1});
            }
    }

    Stroke isoline(int axis, int fixed) const {
        return {fixed == 0 || fixed == stride-1 ? Boundary : Iso, axis ? fixed*stride : fixed,
                axis ? 1 : stride, stride-1, {}};
    }
};

inline double area(const Point& a, const Point& b, const Point& c) {
    return (b.x-a.x)*(c.y-a.y) - (b.y-a.y)*(c.x-a.x);
}

}
