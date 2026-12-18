#include "drawing.hpp"
#include <algorithm>
#include <map>

static void silhouettes(Scene& scene) {
    using Key = std::array<long long, 3>;
    std::map<std::pair<Key, Key>, double> seams;
    int d = scene.mesh.stride, n = d-1;
    for (size_t p = 0; p < scene.projected.size(); ++p) {
        auto key = [&](int a) {
            auto [x,y,z] = scene.mesh.nodes[p][a];
            return Key{std::llround(1e8*x), std::llround(1e8*y), std::llround(1e8*z)};
        };
        auto edge = [&](int a, int b, int c, int other) {
            const auto& q = scene.projected[p];
            double tolerance = polygon::tolerance * std::hypot(q[b].x-q[a].x, q[b].y-q[a].y);
            auto side = [&](int i) {
                double w = polygon::area(q[a], q[b], q[i]);
                return std::abs(w) <= tolerance ? 0. : w;
            };
            double w = side(c);
            if (other >= 0) {
                if (w*side(other) <= 0) return;
            } else {
                auto u = key(a), v = key(b);
                if (v < u) {
                    std::swap(u,v);
                    w = -w;
                }
                auto [it, first] = seams.emplace(std::make_pair(u,v), w);
                if (first || w*it->second <= 0) return;
            }
            scene.lines[p].push_back({polygon::Silhouette, a, b-a, 1, {}});
        };
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                int a = i*d+j, b = a+d;
                edge(a, b+1, b, a+1);
                edge(a, b, b+1, j ? a-1 : -1);
                edge(a, a+1, b+1, i ? a-d : -1);
                if (j == n-1) edge(a+1, b+1, a, -1);
                if (i == n-1) edge(b, b+1, a, -1);
            }
    }
}

Scene tessellate(const Model& model, const std::vector<Curve>& curves, Camera view) {
    auto knots = polygon::parameters((density+1)*polygon::cells);
    for (const auto& c : curves) knots.push_back(c.s);
    std::sort(knots.begin(), knots.end());
    knots.erase(std::unique(knots.begin(), knots.end()), knots.end());
    Scene scene(model.patches,knots);
    scene.project(view);
    for (const auto& c : curves) {
        int fixed = std::lower_bound(knots.begin(), knots.end(), c.s) - knots.begin();
        scene.lines[c.patch-model.patches.data()].push_back(scene.mesh.isoline(c.axis, fixed));
    }
    silhouettes(scene);
    return scene;
}
