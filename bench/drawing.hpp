#pragma once
#include "model.hpp"
#include "../src/B2/pipeline.hpp"

constexpr int density = 4;
using Scene = polygon::Pipeline;

Scene tessellate(const Model& model, const std::vector<Curve>& curves, Camera view);

struct Frame {
    double left, top, width, height;
};

std::string diffuse(const Scene& scene, Frame frame);
