#pragma once
#include "pipeline.hpp"

inline constexpr auto variant = "B2";
inline constexpr auto method = "Polygon HLR";

inline bool visible(Point p, const std::vector<Patch>& scene, const Camera& view, int bands = polygon::bands) {
    int steps = bands * polygon::cells;
    static thread_local polygon::Pipeline pipeline(scene, polygon::parameters(steps));
    if (pipeline.mesh.stride != steps+1 || pipeline.scene != scene)
        pipeline = polygon::Pipeline(scene, polygon::parameters(steps));
    if (pipeline.projected.empty() || pipeline.camera.azimuth != view.azimuth ||
        pipeline.camera.elevation != view.elevation) pipeline.project(view);
    if (!p.patch) return pipeline.freePoint(p);
    for (int i = 0; i < int(scene.size()); ++i)
        if (p.patch == &scene[i]) return pipeline.lookup(i, p.u, p.v);
    throw std::invalid_argument("Source patch is missing from the scene");
}
