#include "../src/visibility.hpp"
#include "reference.hpp"
#include "scores.hpp"
#include <Bnd_Box2d.hxx>
#include <Standard_Version.hxx>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>

using Clock = std::chrono::steady_clock;
constexpr std::array<Camera, 3> views{{{0, 0}, {35, 25}, {70, 50}}};

void label(std::ostream& out, int x, int y, int size, const std::string& value) {
    out << "<text x='" << x << "' y='" << y << "' font-size='" << size
        << "' fill='#16324a'>" << value << "</text>";
}

void tile(std::ostream& out, int x, int y) {
    out << "<rect x='" << x-166 << "' y='" << y-119 << "' width='332' height='238' fill='white'/>";
}

void panel(std::ostream& out, ReferenceCache& cache, const Model& model, Camera view, int density) {
    const auto& scene = model.patches;
    auto curves = model.curves(density);
    auto labels = midpointLabels(cache.get(model, view, density, curves));
    if (view.azimuth == 0 && density == 0) {
        auto body = [&](int patch, int i) {
            for (size_t j = 0; j < curves.size(); ++j) {
                const auto& c = curves[j];
                if (c.patch == &scene.at(patch) && c.axis == 1 && c.s == 0) return labels[j][i];
            }
            throw std::runtime_error("Missing body edge");
        };
        auto front = body(0, 15), back = body(7, 16);
        if (front != true || back != false) throw std::runtime_error("Overlapping body edges");
        Scores swapped;
        swapped.add(*front, false);
        swapped.add(*back, true);
        if (swapped.fn != 1 || swapped.fp != 1) throw std::runtime_error("Visibility counts");
    }
    Scores scores;
    int kept = 0, unsupported = 0;
    auto start = Clock::now();
    for (size_t j = 0; j < curves.size(); ++j) {
        const Curve& curve = curves[j];
        bool border = curve.boundary();
        out << "<path stroke='" << (border ? "#153752" : "#008b82") << "' d='";
        bool drawing = false;
        for (int i = 0; i < steps; ++i) {
            bool draw = visible(curve.sample((i + 0.5) / steps), scene, view);
            if (labels[j][i]) scores.add(*labels[j][i], draw);
            else ++unsupported;
            if (!draw) {
                drawing = false;
                continue;
            }
            ++kept;
            if (!drawing) {
                Point p = view.project(curve.sample(double(i) / steps));
                out << 'M' << p.x << ' ' << -p.y;
            }
            Point q = view.project(curve.sample(double(i + 1) / steps));
            out << 'L' << q.x << ' ' << -q.y;
            drawing = true;
        }
        out << "'/>";
    }
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
    std::cout << variant << ',' << view.azimuth << ',' << view.elevation << ',' << density << ',' << scene.size()
              << ',' << steps * curves.size() << ',' << kept << ',' << us << ',' << unsupported
              << ',' << scores.tp << ',' << scores.fp << ',' << scores.fn << ',' << scores.tn
              << ',' << scores.precision() << ',' << scores.recall() << ',' << scores.f1() << '\n';
}

void cadRow(std::ostream& out, ReferenceCache& cache, const Model& model, int y) {
    auto curves = model.curves(0);
    label(out, 14, y - 16, 17, model.name);
    label(out, 14, y + 9, 14, std::to_string(curves.size()) + " edges");
    label(out, 14, y + 29, 14, std::to_string(model.faces.Size()) + " faces");
    std::array<Point, views.size()> centers;
    double scale = std::numeric_limits<double>::max();
    for (size_t col = 0; col < views.size(); ++col) {
        Bnd_Box2d box;
        for (const Curve& c : curves) {
            if (c.edge.IsNull()) continue;
            for (int i = 0; i <= steps; ++i) {
                auto p = views[col].project(c.sample(c.first + (c.last - c.first) * i / steps));
                box.Update(p.x, p.y);
            }
        }
        double xmin, ymin, xmax, ymax;
        box.Get(xmin, ymin, xmax, ymax);
        centers[col] = {(xmin+xmax)/2, (ymin+ymax)/2, 0};
        scale = std::min({scale, 302/(xmax-xmin), 196/(ymax-ymin)});
    }
    for (size_t col = 0; col < views.size(); ++col) {
        int x = 272 + 342 * col;
        auto view = views[col];
        auto reference = cache.get(model, view, 0, curves);
        tile(out, x, y);
        int hidden = 0, visible = 0, unsupported = 0;
        std::ostringstream lines[2];
        for (auto& line : lines) line << std::fixed << std::setprecision(3);
        for (size_t i = 0; i < curves.size(); ++i) {
            for (auto part : reference[i]) {
                if (!part.visible) {
                    ++unsupported;
                    continue;
                }
                *part.visible ? ++visible : ++hidden;
                auto& line = lines[*part.visible];
                for (int j = 0; j <= steps; ++j) {
                    double t = part.first + (part.last - part.first) * j / steps;
                    auto p = view.project(curves[i].sample(t));
                    line << (j ? 'L' : 'M') << x + (p.x - centers[col].x) * scale
                         << ' ' << y - 10 - (p.y - centers[col].y) * scale;
                }
            }
        }
        out << "<path fill='none' stroke='#ce632b' stroke-width='1.25' stroke-dasharray='4 3' d='"
            << lines[false].str() << "'/><path fill='none' stroke='#153752' stroke-width='1.55' d='"
            << lines[true].str() << "'/>";
        if (!visible || !hidden) throw std::runtime_error("Missing CAD visibility intervals");
        label(out, x - 139, y + 107, 14, std::to_string(visible) + " visible · " +
              std::to_string(hidden) + " hidden · " + std::to_string(unsupported) + " unsupported");
    }
}

int main(int argc, char** argv) try {
    if (argc != 6) throw std::runtime_error("Expected patch file, STEP directory, reference directory, mode and output SVG");
    auto scene = loadModel("utah", argv[1]);
    std::filesystem::path step = argv[2];
    ReferenceCache cache{argv[3], argv[4]};
    std::ofstream out(argv[5]);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << std::fixed << std::setprecision(3)
        << "<svg xmlns='http://www.w3.org/2000/svg' width='1140' height='1290' viewBox='0 0 1140 1290'>"
        << "<rect width='1140' height='1290' fill='#f4f6f8'/><g font-family='DejaVu Sans,sans-serif'>";
    label(out, 26, 40, 24, std::string(variant) + "   /   Utah teapot     ·     " + method);
    label(out, 754, 39, 16, "32 patches    /    32 segments per curve");
    std::cout << "variant,azimuth_deg,elevation_deg,interior_iso,patches,segments,kept,draw_us,unsupported,tp,fp,fn,tn,precision,recall,f1\n";
    for (size_t col = 0; col < views.size(); ++col) {
        Camera view = views[col];
        int x = 272 + 342 * col;
        for (int y : {86, 729})
            label(out, x - 55, y, 17, std::to_string(int(view.azimuth)) + "° az   " +
                  std::to_string(int(view.elevation)) + "° el");
        for (int row : {0, 1}) {
            int y = 218 + row * 246;
            if (!col) label(out, 19, y + 6, 17, row ? "2 iso" : "0 iso");
            tile(out, x, y);
            out << "<g transform='translate(" << x << ' ' << y + 7
                << ") scale(0.95)' fill='none' stroke-width='1.35'>";
            panel(out, cache, scene, view, 2 * row);
            out << "</g>";
        }
    }
    out << "<path stroke='#153752' stroke-width='3' d='M110 617h30'/>"
        << "<path stroke='#008b82' stroke-width='3' d='M366 617h30'/>";
    label(out, 151, 623, 16, "Patch boundary");
    label(out, 407, 623, 16, "Interior isocurve");
    label(out, 731, 623, 16, "Orthographic   /   Fixed scale");
    label(out, 26, 683, 24, "OCCT " OCC_VERSION_COMPLETE "   /   Exact HLR     ·     Native STEP edges");
    label(out, 754, 682, 16, "Reference only    /    Interval counts");
    cadRow(out, cache, loadModel("linkrods", step / "linkrods.step"), 861);
    cadRow(out, cache, loadModel("screw", step / "screw.step"), 1107);
    out << "<path stroke='#153752' stroke-width='3' d='M110 1260h30'/>"
        << "<path stroke='#ce632b' stroke-width='3' stroke-dasharray='6 4' d='M366 1260h30'/>";
    label(out, 151, 1266, 16, "Visible edge");
    label(out, 407, 1266, 16, "Hidden edge");
    label(out, 731, 1266, 16, "Orthographic   /   Fixed scale per row");
    out << "</g></svg>\n";
    out.close();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
