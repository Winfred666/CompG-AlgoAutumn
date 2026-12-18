#include "drawing.hpp"
#include "reference.hpp"
#include "scores.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr auto solver = "B2";

static Frame bounds(const Scene& scene) {
    double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
    for (const auto& grid : scene.projected)
        for (auto p : grid) {
            left = std::min(left,p.x);
            right = std::max(right,p.x);
            top = std::min(top,-p.y);
            bottom = std::max(bottom,-p.y);
        }
    return {left-5, top-5, right-left+10, bottom-top+10};
}

static std::string paths(const Scene& scene) {
    std::ostringstream layer[3];
    for (auto& out : layer) out << std::fixed << std::setprecision(4);
    for (size_t p = 0; p < scene.lines.size(); ++p)
        for (const auto& line : scene.lines[p]) {
            auto& out = layer[line.layer];
            auto vertex = [&](int j) { return scene.projected[p][line.start+j*line.delta]; };
            auto point = [&](double t) {
                double u = t*line.count;
                int j = std::min(int(u),line.count-1);
                auto a = vertex(j), b = vertex(j+1);
                return Point{a.x+(u-j)*(b.x-a.x), a.y+(u-j)*(b.y-a.y), 0};
            };
            for (auto [lo,hi] : line.spans) {
                auto a = point(lo), b = point(hi);
                out << 'M' << a.x << ' ' << -a.y;
                for (int j = int(lo*line.count)+1; j < hi*line.count; ++j) {
                    auto p = vertex(j);
                    out << 'L' << p.x << ' ' << -p.y;
                }
                out << 'L' << b.x << ' ' << -b.y;
            }
        }
    std::ostringstream out;
    out << "<g fill='none' stroke-linecap='round' stroke-linejoin='round'>\n";
    auto stroke = [&](polygon::Layer index, const char* name, const char* color, double width) {
        out << "<path class='" << name << "' stroke='" << color << "' stroke-width='" << width
            << "' d='" << layer[index].str() << "'/>\n";
    };
    stroke(polygon::Iso, "isocurves", "#387db0", 0.42);
    stroke(polygon::Boundary, "boundaries", "#273e55", 0.74);
    stroke(polygon::Silhouette, "silhouettes", "#101c2a", 1.22);
    return out.str() + "</g>\n";
}

struct Figure {
    Frame frame;
    std::string ink, shade;

    void draw(std::ostream& out, bool shaded, double x, double y, double scale) const {
        auto [left,top,w,h] = frame;
        out << "<svg x='" << x << "' y='" << y << "' width='" << w*scale << "' height='" << h*scale
            << "' viewBox='" << left << ' ' << top << ' ' << w << ' ' << h << "'>\n";
        if (shaded)
            out << "<image preserveAspectRatio='none' xlink:href='data:image/png;base64," << shade
                << "' x='" << left << "' y='" << top << "' width='" << w << "' height='" << h << "'/>\n";
        out << ink << "</svg>\n";
    }
};

static std::ofstream page(const fs::path& file, double w, double h) {
    std::ofstream out(file);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << std::setprecision(12)
        << "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink'"
        << " width='" << w << "' height='" << h << "' viewBox='0 0 " << w << ' ' << h << "'>\n"
        << "<rect fill='white' width='100%' height='100%'/>\n";
    return out;
}

static void save(const fs::path& dir, const std::string& name, const std::string& title, const Figure& fig) {
    bool shaded = !fig.shade.empty();
    auto out = page(dir/(name + (shaded ? "-diffuse.svg" : "-lines.svg")),
                    1200, 1200*fig.frame.height/fig.frame.width);
    out << "<title>" << solver << " · " << title << (shaded ? " · Diffuse" : " · Lines") << "</title>\n";
    fig.draw(out, shaded, 0, 0, 1200/fig.frame.width);
    out << "</svg>\n";
    out.close();
}

static void sheet(const fs::path& file, const std::vector<Figure>& figs, bool zoom = false) {
    constexpr double gap = 5;
    double height = 0, width = gap*(figs.size()-1);
    for (const auto& f : figs) height = std::max(height, f.frame.height);
    auto scale = [&](const Figure& f) { return zoom ? height/f.frame.height : 1.; };
    for (const auto& f : figs) width += f.frame.width*scale(f);
    auto out = page(file, width, 2*height+gap);
    double x = 0;
    for (const auto& f : figs) {
        double k = scale(f), y = (height-f.frame.height*k)/2;
        f.draw(out, false, x, y, k);
        f.draw(out, true, x, y+height+gap, k);
        x += f.frame.width*k+gap;
    }
    out << "</svg>\n";
    out.close();
}

static void diagnose(const fs::path& file, const Scene& scene, const std::vector<Curve>& curves,
                     const std::vector<Labels>& labels, Camera view, Clock::time_point start) {
    Scores s;
    int unsupported = 0;
    size_t j = 0;
    std::ostringstream errors;
    errors << "type,patch,varying,fixed,midpoint,x,y\n";
    for (size_t patch = 0; patch < scene.lines.size(); ++patch)
        for (const auto& line : scene.lines[patch]) {
            if (line.layer == polygon::Silhouette) continue;
            const auto& c = curves.at(j);
            for (int i = 0; i < steps; ++i) {
                auto expected = labels[j][i];
                if (!expected) {
                    ++unsupported;
                    continue;
                }
                double t = (i+0.5)/steps;
                bool keep = std::any_of(line.spans.begin(), line.spans.end(),
                                        [t](auto r) { return r.first <= t && t <= r.second; });
                s.add(*expected, keep);
                if (keep != *expected) {
                    auto p = view.project(c.sample(t));
                    errors << (keep ? "FP" : "FN") << ',' << patch+1 << ','
                           << "uv"[c.axis] << ',' << c.s << ',' << t << ',' << p.x << ',' << p.y << '\n';
                }
            }
            ++j;
        }
    if (j != curves.size()) throw std::runtime_error("Missing scored curves");
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
    std::cout << solver << ',' << view.azimuth << ',' << view.elevation << ',' << density
              << ',' << s.tp+s.fp+s.fn+s.tn << ',' << unsupported << ',' << s.tp << ',' << s.fp
              << ',' << s.fn << ',' << s.tn << ',' << std::setprecision(9) << s.f1() << ',' << us << '\n';
    std::ofstream out(file);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << errors.str();
    out.close();
}

static void render(const fs::path& dir, std::vector<Figure>& figs, const std::string& name,
                   const Model& model, Camera view, const std::vector<int>& densities,
                   ReferenceCache* cache = nullptr, std::optional<Frame> detail = {}) {
    auto curves = model.curves(densities);
    std::vector<Labels> labels;
    if (cache) labels = midpointLabels(cache->get(model, view, density, curves));
    std::ostringstream title;
    title << name << " · " << view.azimuth << "°/" << view.elevation << "° · n =";
    if (std::all_of(densities.begin(), densities.end(), [&](int n) { return n == densities.front(); }))
        title << ' ' << densities.front();
    else
        for (int n : densities) title << ' ' << n;
    auto start = Clock::now();
    auto scene = tessellate(model, curves, view);
    polygon::clip(scene.mesh, scene.projected, scene.lines);
    Figure fig{bounds(scene),paths(scene),{}};
    save(dir, name, title.str(), fig);
    if (cache) diagnose(dir/(name+"-errors.csv"), scene, curves, labels, view, start);
    fig.shade = diffuse(scene,fig.frame);
    save(dir, name, title.str(), fig);
    figs.push_back(std::move(fig));
    if (detail) {
        Figure crop{*detail, figs.back().ink, {}};
        save(dir, "detail", title.str()+" · Detail", crop);
        crop.shade = diffuse(scene,*detail);
        save(dir, "detail", title.str()+" · Detail", crop);
        figs.push_back(std::move(crop));
    }
}

static void overlap(Model& model, Camera view) {
    auto [x,y,z] = view.axes();
    auto back = model.patches;
    for (auto& patch : back)
        for (auto& p : patch) {
            p.x += 136*x.x + 44*y.x - 310*z.x;
            p.y += 136*x.y + 44*y.y - 310*z.y;
            p.z += 136*x.z + 44*y.z - 310*z.z;
        }
    model.patches.insert(model.patches.end(),back.begin(),back.end());
}

int main(int argc, char** argv) try {
    if (argc != 6) throw std::runtime_error("Expected data, references, mode, output directory and mixed densities");
    auto model = loadModel("utah", argv[1]);
    ReferenceCache cache{argv[2],argv[3]};
    fs::path dir = argv[4];
    fs::create_directories(dir);
    std::vector<int> mixed(model.patches.size());
    std::istringstream input(argv[5]);
    for (size_t i = 0; i < mixed.size(); ++i) {
        if (!*argv[5]) mixed[i] = i < 12 ? 4 : i < 20 ? 3 : 1;
        else if (!(input >> mixed[i]) || mixed[i] < 0) throw std::runtime_error("Expected one density per patch");
    }
    if (!(input >> std::ws).eof()) throw std::runtime_error("Extra densities");
    std::cout << "solver,azimuth_deg,elevation_deg,interior_iso,supported,unsupported,tp,fp,fn,tn,f1,draw_us\n";
    std::vector<Figure> figs;
    for (auto view : views) {
        auto name = "utah-" + std::to_string(int(view.azimuth)) + "-" + std::to_string(int(view.elevation));
        render(dir, figs, name, model, view, std::vector<int>(model.patches.size(),density), &cache);
    }
    render(dir, figs, "mixed", model, views[2], mixed);
    sheet(dir/"utah.svg", figs);
    figs.clear();
    overlap(model, views[1]);
    render(dir, figs, "overlap", model, views[1], std::vector<int>(model.patches.size(),density),
           nullptr, Frame{36,-70,86,71});
    sheet(dir/"occlusion.svg", figs, true);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
