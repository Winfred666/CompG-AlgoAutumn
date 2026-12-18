#include "model.hpp"
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom_BezierSurface.hxx>
#include <STEPControl_Reader.hxx>
#include <Standard_HashUtils.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <fstream>

void Model::buildFaces() {
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    for (const Patch& patch : patches) {
        TColgp_Array2OfPnt poles(1, 4, 1, 4);
        for (int i = 0; i < 16; ++i) {
            auto [x,y,z] = patch[i];
            poles.SetValue(i/4+1, i%4+1, {x,y,z});
        }
        TopoDS_Face face = BRepBuilderAPI_MakeFace(new Geom_BezierSurface(poles), Precision::Confusion());
        builder.Add(compound, face);
    }
    shape = compound;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
}

Model loadModel(const std::string& name, const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open " + path);
    std::string bytes{std::istreambuf_iterator<char>(file), {}};
    std::istringstream input(bytes);
    Model model;
    model.name = name;
    model.version = opencascade::hashBytes(bytes.data(), bytes.size());
    if (name == "utah") {
        model.patches = loadPatches(input);
        if (model.patches.size() != 32) throw std::runtime_error("Expected 32 teapot patches");
        model.buildFaces();
    } else {
        STEPControl_Reader reader;
        if (reader.ReadStream(path.c_str(), input) != IFSelect_RetDone || !reader.TransferRoots())
            throw std::runtime_error("Cannot transfer " + path);
        model.shape = reader.OneShape();
        TopExp::MapShapes(model.shape, TopAbs_EDGE, model.edges);
        TopExp::MapShapes(model.shape, TopAbs_FACE, model.faces);
    }
    return model;
}

std::vector<Curve> Model::curves(int density) const {
    return curves(std::vector<int>(patches.size(), density));
}

std::vector<Curve> Model::curves(const std::vector<int>& densities) const {
    std::vector<Curve> result;
    for (size_t p = 0; p < patches.size(); ++p) {
        int density = densities.at(p);
        for (int k = 0; k <= density + 1; ++k)
            for (int axis : {0, 1})
                result.push_back({&patches[p], axis, double(k) / (density + 1), {}});
    }
    for (int i = 1; i <= edges.Size(); ++i) {
        auto& curve = result.emplace_back();
        curve.edge = BRep_Tool::Curve(TopoDS::Edge(edges(i)), curve.first, curve.last);
    }
    return result;
}
