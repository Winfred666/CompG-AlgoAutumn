#pragma once
#include "../surface.hpp"

inline constexpr auto variant = "B0";
inline constexpr auto method = "All curves visible";

inline bool visible(Point, const std::vector<Patch>&, const Camera&) {
    return true;
}
