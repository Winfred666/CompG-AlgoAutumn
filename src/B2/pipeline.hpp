#pragma once
#include "../surface.hpp"
#include <algorithm>
#if __has_include(<HLRAlgo_PolyAlgo.hxx>)
#include <HLRAlgo_EdgeStatus.hxx>
#include <HLRAlgo_PolyAlgo.hxx>
#include <HLRAlgo_PolyMask.hxx>
#include <HLRAlgo_PolyShellData.hxx>
#endif

namespace polygon {
constexpr int bands = 3, cells = 32, steps = bands * cells, stride = steps + 1;
constexpr int tileSize = 16, tilesAcross = steps / tileSize;
constexpr int curves = 2 * (bands + 1);
constexpr double tolerance = 1e-8;
using Grid = std::array<Point, stride * stride>;
using Intervals = std::vector<std::pair<double, double>>;

struct Mesh {
    std::vector<Grid> nodes;
    std::array<std::vector<std::array<int, 3>>, tilesAcross * tilesAcross> tiles;
    explicit Mesh(const std::vector<Patch>& scene) : nodes(scene.size()) {
        for (std::size_t p = 0; p < scene.size(); ++p)
            for (int i = 0; i <= steps; ++i)
                for (int j = 0; j <= steps; ++j)
                    nodes[p][i*stride+j] = evaluate(scene[p], double(i)/steps, double(j)/steps);
        for (int i = 0; i < steps; ++i)
            for (int j = 0; j < steps; ++j) {
                int a = i*stride+j, b = a+stride;
                auto& tile = tiles[i/tileSize*tilesAcross + j/tileSize];
                tile.push_back({a, b, b+1});
                tile.push_back({a, b+1, a+1});
            }
    }
};

inline double area(const Point& a, const Point& b, const Point& c) {
    return (b.x-a.x)*(c.y-a.y) - (b.y-a.y)*(c.x-a.x);
}

#if __has_include(<HLRAlgo_PolyAlgo.hxx>)
struct ProjectedVertices {
    std::vector<std::pair<double, double>> xy;
    explicit ProjectedVertices(const std::vector<Grid>& grids) {
        xy.reserve(grids.size() * stride * stride);
        for (const auto& grid : grids)
            for (const auto& p : grid) xy.emplace_back(p.x, p.y);
        std::sort(xy.begin(), xy.end());
    }

    std::vector<double> splits(const Point& a, const Point& b) const {
        std::vector<double> cuts{1};
        double dx = b.x-a.x, dy = b.y-a.y, length2 = dx*dx+dy*dy;
        if (length2 <= tolerance*tolerance) return cuts;
        double limit = tolerance * std::sqrt(length2);
        auto it = std::lower_bound(xy.begin(), xy.end(),
            std::make_pair(std::min(a.x,b.x)-tolerance, std::min(a.y,b.y)-tolerance));
        for (; it != xy.end() && it->first <= std::max(a.x,b.x)+tolerance; ++it) {
            double x = it->first-a.x, y = it->second-a.y;
            if (std::abs(dx*y - dy*x) > limit) continue;
            double t = (dx*x + dy*y)/length2;
            if (tolerance < t && t < 1-tolerance) cuts.push_back(t);
        }
        std::sort(cuts.begin(), cuts.end());
        return cuts;
    }
};

inline gp_XYZ interpolate(const Point& a, const Point& b, double t) {
    return {(1-t)*a.x+t*b.x, (1-t)*a.y+t*b.y, (1-t)*a.z+t*b.z};
}

inline std::vector<Intervals> clip(const Mesh& mesh, const std::vector<Grid>& projected) {
    struct Piece { int curve; double first, last; };
    std::vector<Piece> pieces;
    pieces.reserve(projected.size() * curves * steps);
    ProjectedVertices vertices(projected);
    HLRAlgo_PolyAlgo hlr;
    hlr.Init(projected.size());
    for (int p = 0; p < int(projected.size()); ++p) {
        const Grid& grid = projected[p];
        auto& shell = hlr.ChangePolyShell()(p+1);
        shell = new HLRAlgo_PolyShellData(mesh.tiles.size());
        Handle(TColgp_HArray1OfXYZ) xyz = new TColgp_HArray1OfXYZ(0, grid.size()-1);
        for (int i = 0; i < int(grid.size()); ++i)
            xyz->SetValue(i, {grid[i].x, grid[i].y, grid[i].z});
        int face = 0;
        for (const auto& tile : mesh.tiles) {
            auto& data = shell->PolyData()(++face);
            data = new HLRAlgo_PolyData;
            data->FaceIndex(p+1);
            data->HNodes(xyz);
            data->HTData(new HLRAlgo_HArray1OfTData(1, tile.size()));
            int n = 0, hiding = 0;
            for (auto [a,b,c] : tile) {
                double w = area(grid[a], grid[b], grid[c]);
                if (w < 0) std::swap(b,c);
                int flags = w == 0 ? 0 : HLRAlgo_PolyMask_FMskHiding;
                data->TData()(++n) = {a, b, c, flags};
                if (flags) ++hiding;
            }
            if (hiding) data->HPHDat(new HLRAlgo_HArray1OfPHDat(1, hiding));
        }
        for (int k = 0; k < curves; ++k) {
            int fixed = k/2 * cells, delta = k%2 ? 1 : stride;
            int a = k%2 ? fixed*stride : fixed;
            for (int j = 0; j < steps; ++j, a += delta) {
                int b = a + delta;
                const auto& x = mesh.nodes[p][a];
                const auto& y = mesh.nodes[p][b];
                const auto& u = grid[a];
                const auto& v = grid[b];
                double from = 0;
                for (double to : vertices.splits(u,v)) {
                    if (to-from < tolerance) continue;
                    HLRAlgo_BiPoint edge;
                    edge.Points() = {interpolate(x,y,from), interpolate(x,y,to),
                                     interpolate(u,v,from), interpolate(u,v,to)};
                    edge.Indices().ShapeIndex = pieces.size();
                    edge.Indices().FaceConex1 = p+1;
                    edge.Indices().Face1Pt1 = a;
                    edge.Indices().Face1Pt2 = b;
                    shell->Edges().Append(edge);
                    pieces.push_back({p*curves+k, (j+from)/steps, (j+to)/steps});
                    from = to;
                }
            }
        }
    }
    hlr.Update();
    std::vector<Intervals> result(projected.size() * curves);
    for (hlr.InitHide(); hlr.MoreHide(); hlr.NextHide()) {
        HLRAlgo_EdgeStatus status;
        int id;
        bool reg1, regn, outline, internal;
        hlr.Hide(status, id, reg1, regn, outline, internal);
        auto [curve, first, last] = pieces[id];
        auto& parts = result[curve];
        for (int i = 1; i <= status.NbVisiblePart(); ++i) {
            double a, b;
            float ta, tb;
            status.VisiblePart(i, a, ta, b, tb);
            double lo = (1-a)*first+a*last, hi = (1-b)*first+b*last;
            if (!parts.empty() && parts.back().second == lo) parts.back().second = hi;
            else parts.emplace_back(lo, hi);
        }
    }
    return result;
}
#else
inline std::vector<Intervals> clip(const Mesh&, const std::vector<Grid>&) {
    throw std::runtime_error("Curve intervals require OCCT polygon HLR");
}
#endif

struct Pipeline {
    std::vector<Patch> scene;
    Mesh mesh;
    Camera camera{};
    std::vector<Grid> projected;
    std::vector<Intervals> intervals;
    explicit Pipeline(const std::vector<Patch>& patches) : scene(patches), mesh(scene) {}
    void project(Camera view) {
        camera = view;
        projected.resize(scene.size());
        for (std::size_t p = 0; p < scene.size(); ++p)
            std::transform(mesh.nodes[p].begin(), mesh.nodes[p].end(), projected[p].begin(),
                           [&](const Point& pt) { return view.project(pt); });
        intervals.clear();
    }

    bool freePoint(Point p) const {
        p = camera.project(p);
        for (const Grid& grid : projected)
            for (const auto& tile : mesh.tiles)
                for (auto [i,j,k] : tile) {
                    const auto& a = grid[i];
                    const auto& b = grid[j];
                    const auto& c = grid[k];
                    double w = area(a,b,c);
                    if (!w) continue;
                    double u = area(b,c,p)/w, v = area(c,a,p)/w, t = area(a,b,p)/w;
                    if (u >= 0 && v >= 0 && t >= 0 && u*a.z+v*b.z+t*c.z > p.z+tolerance) return false;
                }
        return true;
    }

    bool lookup(int patch, double u, double v) {
        if (intervals.empty()) intervals = clip(mesh, projected);
        for (int k = 0; k < curves; ++k) {
            if ((k%2 ? u : v) != double(k/2)/bands) continue;
            double t = k%2 ? v : u;
            for (auto [lo, hi] : intervals[patch*curves+k])
                if (lo <= t && t <= hi) return true;
            return false;
        }
        throw std::invalid_argument("Sample is outside the source curves");
    }
};
}
