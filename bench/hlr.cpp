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
#include <HLRAlgo_EdgeIterator.hxx>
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

using Parts = std::array<Intrv_Intervals, 2>;

static void classify(Parts& parts, const Curve& curve, HLRBRep_EdgeData& edge) {
    if (edge.Vertical() || (!curve.patch && curve.edge.IsNull())) return;
    auto& status = edge.Status();
    float ta, tb;
    double a, b;
    status.Bounds(a, ta, b, tb);
    double t = (a + b) / 2;
    Point p = curve.sample(t);
    if (!edge.Geometry().Value3D(t).IsEqual({p.x,p.y,p.z}, Precision::Confusion()))
        throw std::runtime_error("HLR source mismatch");
    HLRAlgo_EdgeIterator it;
    for (it.InitVisible(status); it.MoreVisible(); it.NextVisible()) {
        it.Visible(a, ta, b, tb);
        parts[true].Unite({a, b});
    }
    for (it.InitHidden(status); it.MoreHidden(); it.NextHidden()) {
        it.Hidden(a, ta, b, tb);
        parts[false].Unite({a, b});
    }
}

static Intrv_Intervals reversed(const Intrv_Intervals& parts) {
    Intrv_Intervals result;
    for (int i = parts.NbIntervals(); i > 0; --i) {
        const auto& part = parts.Value(i);
        result.Unite({1 - part.End(), 1 - part.Start()});
    }
    return result;
}

static void excludeConflictingSeams(const std::vector<Curve>& curves, std::vector<Parts>& parts) {
    using Poles = std::array<std::array<double, 3>, 4>;
    std::map<Poles, std::pair<size_t, bool>> seams;
    for (size_t i = 0; i < curves.size(); ++i) {
        const Curve& curve = curves[i];
        if (!curve.boundary()) continue;
        Poles poles;
        for (int j = 0; j < 4; ++j) {
            auto p = curve.pole(j);
            poles[j] = {p.x, p.y, p.z};
        }
        Poles reverse = poles;
        std::reverse(reverse.begin(), reverse.end());
        bool flip = reverse < poles;
        auto [it, first] = seams.try_emplace(std::min(poles, reverse), i, flip);
        if (first) continue;
        auto [other, otherFlip] = it->second;
        for (bool visible : {false, true}) {
            auto& a = parts[i][visible];
            auto& b = parts[other][visible];
            a.Intersect(flip == otherFlip ? b : reversed(b));
            b = flip == otherFlip ? a : reversed(a);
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

static std::vector<Interval> partition(const Curve& curve, const Parts& parts) {
    std::vector<Interval> result;
    Intrv_Intervals unknown(Intrv_Interval(curve.first, curve.last));
    auto append = [&](const Intrv_Intervals& ranges, std::optional<bool> visible) {
        for (int j = 1; j <= ranges.NbIntervals(); ++j) {
            const auto& r = ranges.Value(j);
            result.push_back({r.Start(), r.End(), visible});
        }
    };
    for (bool visible : {false, true}) {
        append(parts[visible], visible);
        unknown.Subtract(parts[visible]);
    }
    append(unknown, std::nullopt);
    std::sort(result.begin(), result.end(), [](auto a, auto b) { return a.first < b.first; });
    double next = curve.first;
    for (auto& range : result) {
        if (std::abs(range.first - next) > Precision::PConfusion() || range.last <= next)
            throw std::runtime_error("Invalid HLR interval");
        range.first = next;
        next = range.last;
    }
    if (next != curve.last) throw std::runtime_error("Incomplete HLR curve");
    return result;
}

Reference exactVisibility(const Model& model, Camera view, const std::vector<Curve>& curves) {
    auto [x,y,z] = view.axes();
    HLRAlgo_Projector projector(gp_Ax2({0,0,60}, {z.x,z.y,z.z}, {x.x,x.y,x.z}));
    Handle(HLRTopoBRep_OutLiner) outline = new HLRTopoBRep_OutLiner(model.shape);
    auto& topology = outline->DataStructure();
    TopTools_IndexedMapOfShape sources = model.edges;
    if (!model.patches.empty()) {
        BRepTopAdaptor_MapOfShapeTool tools;
        outline->Fill(projector, tools, 0);
        size_t count = curves.size() / model.patches.size();
        for (TopExp_Explorer it(outline->OutLinedShape(), TopAbs_FACE); it.More(); it.Next()) {
            auto face = TopoDS::Face(it.Current());
            auto original = TopoDS::Face(topology.NewSOldS(face));
            int index = model.faces.FindIndex(original) - 1;
            for (size_t j = 0; j < count; ++j) {
                size_t id = index * count + j;
                if (sources.Add(sourceEdge(curves.at(id), original, face, topology)) != int(id + 1))
                    throw std::runtime_error("Missing source edge");
            }
        }
    }
    Handle(HLRBRep_Algo) algo = new HLRBRep_Algo;
    algo->Load(outline);
    exact(algo, projector);
    auto data = algo->DataStructure();
    if (data->NbFaces() != model.faces.Size()) throw std::runtime_error("Incomplete HLR scene");
    std::vector<Parts> parts(curves.size());
    for (int i = 1; i <= data->NbEdges(); ++i) {
        auto edge = TopoDS::Edge(data->EdgeMap()(i));
        if (BRep_Tool::Degenerated(edge)) continue;
        int id = sources.FindIndex(edge);
        if (!id) id = sources.FindIndex(topology.NewSOldS(edge));
        if (id) classify(parts[id-1], curves[id-1], data->EDataArray()(i));
    }
    if (!model.patches.empty()) excludeConflictingSeams(curves, parts);
    Reference result;
    for (size_t i = 0; i < curves.size(); ++i) result.push_back(partition(curves[i], parts[i]));
    return result;
}
