#pragma once
#include "../surface.hpp"
#include <algorithm>

inline constexpr auto variant = "B1";
inline constexpr auto method = "Midpoint rays";

inline Point operator-(Point a, Point b) {
    return {a.x-b.x, a.y-b.y, a.z-b.z};
}

inline Point cross(Point a, Point b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}

inline double dot(Point a, Point b) {
    return a.x*b.x + a.y*b.y + a.z*b.z;
}

struct Triangle {
    Point origin, e1, e2;

    Triangle(Point a, Point b, Point c) : origin(a), e1(b-a), e2(c-a) {}

    bool blocks(Point p, Point direction) const {
        Point h = cross(direction, e2);
        double det = dot(e1, h);
        if (std::abs(det) < 1e-12) return false;
        Point s = p - origin;
        double u = dot(s, h) / det;
        if (u < -1e-12 || u > 1 + 1e-12) return false;
        Point q = cross(s, e1);
        double v = dot(direction, q) / det;
        if (v < -1e-12 || u + v > 1 + 1e-12) return false;
        return dot(e2, q) / det > 1e-8;
    }
};

inline std::vector<Triangle> tessellate(const std::vector<Patch>& patches) {
    constexpr int segments = 32;
    std::array<double, segments + 4> knots{0, 1.0/3, 2.0/3, 1};
    for (int i = 0; i < segments; ++i) knots[i + 4] = (i + 0.5) / segments;
    std::sort(knots.begin(), knots.end());

    std::vector<Triangle> mesh;
    constexpr int cells = knots.size() - 1;
    mesh.reserve(patches.size() * 2 * cells * cells);
    for (const Patch& patch : patches) {
        Point grid[cells + 1][cells + 1];
        for (int i = 0; i <= cells; ++i) {
            for (int j = 0; j <= cells; ++j) {
                grid[i][j] = evaluate(patch, knots[i], knots[j]);
                if (!i || !j) continue;
                mesh.emplace_back(grid[i-1][j-1], grid[i][j-1], grid[i][j]);
                mesh.emplace_back(grid[i-1][j-1], grid[i][j], grid[i-1][j]);
            }
        }
    }
    return mesh;
}

inline bool visible(Point p, const std::vector<Patch>& patches, const Camera& view) {
    static thread_local std::vector<Patch> scene;
    static thread_local std::vector<Triangle> mesh;
    if (scene != patches) {
        mesh = tessellate(patches);
        scene = patches;
    }
    Point direction = view.axes()[2];
    for (const Triangle& triangle : mesh)
        if (triangle.blocks(p, direction)) return false;
    return true;
}
