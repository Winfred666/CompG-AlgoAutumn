#include "hlr.hpp"
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepOffsetAPI_MakeFilling.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_BezierSurface.hxx>
#include <HLRBRep_Algo.hxx>
#include <HLRBRep_Data.hxx>
#include <HLRBRep_EdgeData.hxx>
#include <HLRBRep_HLRToShape.hxx>
#include <HLRTopoBRep_OutLiner.hxx>
#include <Standard_Version.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <algorithm>
#include <iostream>
#include <map>

static_assert(OCC_VERSION_HEX == 0x070902);

static void exact(const Handle(HLRBRep_Algo)& algo, const HLRAlgo_Projector& projector) {
    algo->Projector(projector);
    algo->Update();
    algo->Hide();
}

void plate() {
    BRepOffsetAPI_MakeFilling fill(3, 10, 3);
    gp_Pnt corners[] = {{0,0,0}, {100,0,0}, {100,100,0}, {0,100,0}};
    for (int i = 0; i < 4; ++i) {
        auto a = corners[i], b = corners[(i + 1) % 4];
        gp_Vec offset = gp_Vec(a, b).Crossed(gp::DZ()) / 10;
        BRepBuilderAPI_MakePolygon loop(a, a.Translated(offset), b.Translated(offset), b, true);
        fill.Add(loop.Edge(), BRepBuilderAPI_MakeFace(loop.Wire(), true), GeomAbs_G1);
    }
    fill.Add(gp_Pnt(50, 50, 100));
    fill.Build();
    HLRAlgo_Projector projector(gp_Ax2(gp::Origin(), {1,-1,1}, {1,1,0}));
    Handle(HLRBRep_Algo) algo = new HLRBRep_Algo;
    algo->Add(fill.Shape());
    exact(algo, projector);
    HLRBRep_HLRToShape result(algo);
    double length = 0;
    for (auto part : {result.VCompound(), result.OutLineVCompound(), result.Rg1LineVCompound()}) {
        if (part.IsNull()) continue;
        BRepLib::BuildCurves3d(part);
        GProp_GProps props;
        BRepGProp::LinearProperties(part, props);
        length += props.Mass();
    }
    std::cerr << "OCCT " OCC_VERSION_COMPLETE " exact_hlr/Plate length=" << length << '\n';
    if (!(std::abs(length - 404.283) / 404.283 <= 1e-2)) throw std::runtime_error("Plate regression");
}

static void classify(Curve& curve, HLRBRep_EdgeData& edge) {
    if (edge.Vertical()) return;
    auto& status = edge.Status();
    float ta, tb;
    double a, b;
    status.Bounds(a, ta, b, tb);
    for (int i = 0; i < steps; ++i) {
        double t = (i + 0.5) / steps;
        if (t <= a || t >= b) continue;
        Point p = curve.sample(t);
        if (!edge.Geometry().Value3D(t).IsEqual({p.x,p.y,p.z}, Precision::Confusion()))
            throw std::runtime_error("HLR source mismatch");
        bool visible = false;
        for (int j = 1; j <= status.NbVisiblePart(); ++j) {
            double lo, hi;
            status.VisiblePart(j, lo, ta, hi, tb);
            if (t == lo || t == hi) throw std::runtime_error("Midpoint at HLR transition");
            if (lo < t && t < hi) visible = true;
        }
        if (curve.reference[i]) throw std::runtime_error("Overlapping HLR ranges");
        curve.reference[i] = visible;
    }
}

static void excludeConflictingSeams(std::vector<Curve>& curves) {
    using Poles = std::array<std::array<double, 3>, 4>;
    std::map<Poles, std::pair<Curve*, bool>> seams;
    for (Curve& curve : curves) {
        if (!curve.boundary()) continue;
        Poles poles;
        for (int j = 0; j < 4; ++j) {
            auto p = curve.pole(j);
            poles[j] = {p.x, p.y, p.z};
        }
        Poles reversed = poles;
        std::reverse(reversed.begin(), reversed.end());
        bool flip = reversed < poles;
        auto [it, first] = seams.try_emplace(std::min(poles, reversed), &curve, flip);
        if (first) continue;
        auto [other, otherFlip] = it->second;
        for (int i = 0; i < steps; ++i) {
            auto& a = curve.reference[i];
            auto& b = other->reference[flip == otherFlip ? i : steps-1-i];
            if (a != b) a = b = std::nullopt;
        }
    }
}

static TopoDS_Edge sourceEdge(const Curve& curve, const TopoDS_Face& original,
                              TopoDS_Face face, HLRTopoBRep_Data& topology) {
    gp_Pnt2d start(curve.axis ? curve.s : 0, curve.axis ? 0 : curve.s);
    gp_Dir2d direction(1-curve.axis, curve.axis);
    if (curve.boundary()) {
        for (TopExp_Explorer it(original, TopAbs_EDGE); it.More(); it.Next()) {
            auto edge = TopoDS::Edge(it.Current());
            double a, b;
            auto line = BRep_Tool::CurveOnSurface(edge, original, a, b);
            if (line->Value(0).IsEqual(start, Precision::PConfusion()) &&
                line->Value(1).IsEqual(start.Translated(gp_Vec2d(direction)), Precision::PConfusion()))
                return edge;
        }
        throw std::runtime_error("Missing patch boundary");
    }
    Handle(Geom2d_Line) line = new Geom2d_Line(start, direction);
    TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(line, BRep_Tool::Surface(original), 0., 1.);
    edge.Orientation(TopAbs_INTERNAL);
    TopoDS_Wire wire;
    BRep_Builder builder;
    builder.MakeWire(wire);
    builder.Add(wire, edge);
    face.Free(true);
    builder.Add(face, wire);
    topology.AddIsoL(original).Append(edge);
    return edge;
}

std::vector<Curve> benchmark(const std::vector<Patch>& scene, Camera view, int density) {
    BRep_Builder builder;
    TopoDS_Compound shape;
    builder.MakeCompound(shape);
    TopTools_IndexedMapOfShape faces;
    for (const Patch& patch : scene) {
        TColgp_Array2OfPnt poles(1, 4, 1, 4);
        for (int i = 0; i < 16; ++i) {
            auto [x,y,z] = patch[i];
            poles.SetValue(i/4+1, i%4+1, {x,y,z});
        }
        TopoDS_Face face = BRepBuilderAPI_MakeFace(new Geom_BezierSurface(poles), Precision::Confusion());
        faces.Add(face);
        builder.Add(shape, face);
    }
    auto [x,y,z] = view.axes();
    HLRAlgo_Projector projector(gp_Ax2({0,0,60}, {z.x,z.y,z.z}, {x.x,x.y,x.z}));
    Handle(HLRTopoBRep_OutLiner) outline = new HLRTopoBRep_OutLiner(shape);
    BRepTopAdaptor_MapOfShapeTool tools;
    outline->Fill(projector, tools, 0);
    auto& topology = outline->DataStructure();
    TopTools_IndexedMapOfShape sources;
    std::vector<Curve> curves;
    for (TopExp_Explorer it(outline->OutLinedShape(), TopAbs_FACE); it.More(); it.Next()) {
        auto face = TopoDS::Face(it.Current());
        auto original = TopoDS::Face(topology.NewSOldS(face));
        int index = faces.FindIndex(original) - 1;
        for (int k = 0; k <= density + 1; ++k) {
            double s = double(k) / (density + 1);
            for (int axis : {0, 1}) {
                curves.push_back({scene.at(index), axis, s});
                sources.Add(sourceEdge(curves.back(), original, face, topology));
                if (sources.Size() != int(curves.size())) throw std::runtime_error("Missing source edge");
            }
        }
    }
    Handle(HLRBRep_Algo) algo = new HLRBRep_Algo;
    algo->Load(outline);
    exact(algo, projector);
    auto data = algo->DataStructure();
    if (data->NbFaces() != int(scene.size())) throw std::runtime_error("Incomplete HLR scene");
    for (int i = 1; i <= data->NbEdges(); ++i) {
        auto edge = TopoDS::Edge(data->EdgeMap()(i));
        if (BRep_Tool::Degenerated(edge)) continue;
        int id = sources.FindIndex(edge);
        if (!id) id = sources.FindIndex(topology.NewSOldS(edge));
        if (id) classify(curves[id-1], data->EDataArray()(i));
    }
    excludeConflictingSeams(curves);
    return curves;
}
