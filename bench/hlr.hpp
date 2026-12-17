#pragma once
#include "reference.hpp"

void plate();
Reference exactVisibility(const Model& model, Camera view, const std::vector<Curve>& curves);
