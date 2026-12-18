#pragma once
#include "../src/surface.hpp"
#include <Geom_Curve.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

inline constexpr std::array<Camera, 3> views{{{0, 0}, {35, 25}, {70, 50}}};

struct Curve {
    const Patch* patch = nullptr;
    int axis = 0;
    double s = 0;
    Handle(Geom_Curve) edge;
    double first = 0, last = 1;

    bool boundary() const { return s == 0 || s == 1; }

    const Point& pole(int i) const {
        return (*patch)[axis ? 12 * int(s) + i : 4 * i + 3 * int(s)];
    }

    Point sample(double t) const {
        if (patch) return axis ? evaluate(*patch, s, t) : evaluate(*patch, t, s);
        gp_Pnt p = edge->Value(t);
        return {p.X(), p.Y(), p.Z()};
    }
};

struct Model {
    std::string name;
    size_t version;
    std::vector<Patch> patches;
    TopoDS_Shape shape;
    TopTools_IndexedMapOfShape faces, edges;

    void buildFaces();
    std::vector<Curve> curves(int density) const;
    std::vector<Curve> curves(const std::vector<int>& densities) const;
};

Model loadModel(const std::string& name, const std::string& path);
