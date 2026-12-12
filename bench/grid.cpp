#include "../src/visibility.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>

using Clock = std::chrono::steady_clock;

void label(std::ostream& out, int x, int y, int size, const std::string& value) {
    out << "<text x='" << x << "' y='" << y << "' font-size='" << size
        << "' fill='#16324a'>" << value << "</text>";
}

void panel(std::ostream& out, const std::vector<Patch>& scene, Camera view, int density) {
    constexpr int steps = 32;
    int kept = 0, total = 0;
    auto start = Clock::now();
    for (const auto& patch : scene) {
        for (int k = 0; k <= density + 1; ++k) {
            double s = double(k) / (density + 1);
            bool border = k == 0 || k == density + 1;
            for (int axis : {0, 1}) {
                auto sample = [&](double t) { return axis ? evaluate(patch, s, t) : evaluate(patch, t, s); };
                out << "<path stroke='" << (border ? "#153752" : "#008b82") << "' d='";
                bool drawing = false;
                for (int i = 0; i < steps; ++i) {
                    ++total;
                    if (!visible(sample((i + 0.5) / steps), scene, view)) {
                        drawing = false;
                        continue;
                    }
                    ++kept;
                    if (!drawing) {
                        Point p = view.project(sample(double(i) / steps));
                        out << 'M' << p.x << ' ' << -p.y;
                    }
                    Point q = view.project(sample(double(i + 1) / steps));
                    out << 'L' << q.x << ' ' << -q.y;
                    drawing = true;
                }
                out << "'/>";
            }
        }
    }
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
    std::cout << variant << ',' << view.azimuth << ',' << view.elevation << ',' << density << ',' << scene.size()
              << ',' << total << ',' << kept << ',' << us << '\n';
}

int main(int argc, char** argv) try {
    if (argc != 3) throw std::runtime_error("Expected patch file and output SVG");
    auto scene = loadPatches(argv[1]);
    if (scene.size() != 32) throw std::runtime_error("Expected 32 teapot patches");
    std::ofstream out(argv[2]);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << std::fixed << std::setprecision(3)
        << "<svg xmlns='http://www.w3.org/2000/svg' width='1140' height='650' viewBox='0 0 1140 650'>"
        << "<rect width='1140' height='650' fill='#f4f6f8'/><g font-family='DejaVu Sans,sans-serif'>";
    label(out, 26, 40, 24, std::string(variant) + "   /   Utah teapot     ·     " + method);
    label(out, 754, 39, 16, "32 patches    /    32 segments per curve");
    std::cout << "variant,azimuth_deg,elevation_deg,interior_iso,patches,segments,kept,draw_us\n";
    std::array<Camera, 3> views{{{0, 0}, {35, 25}, {70, 50}}};
    for (int col = 0; col < 3; ++col) {
        Camera view = views[col];
        int x = 272 + 342 * col;
        label(out, x - 55, 86, 17, std::to_string(int(view.azimuth)) + "° az   " +
              std::to_string(int(view.elevation)) + "° el");
        for (int row : {0, 1}) {
            int y = 218 + row * 246;
            if (!col) label(out, 19, y + 6, 17, row ? "2 iso" : "0 iso");
            out << "<rect x='" << x-166 << "' y='" << y-119
                << "' width='332' height='238' fill='white'/>"
                << "<g transform='translate(" << x << ' ' << y + 7
                << ") scale(0.95)' fill='none' stroke-width='1.35'>";
            panel(out, scene, view, 2 * row);
            out << "</g>";
        }
    }
    out << "<path stroke='#153752' stroke-width='3' d='M110 617h30'/>"
        << "<path stroke='#008b82' stroke-width='3' d='M366 617h30'/>";
    label(out, 151, 623, 16, "Patch boundary");
    label(out, 407, 623, 16, "Interior isocurve");
    label(out, 731, 623, 16, "Orthographic   /   Fixed scale");
    out << "</g></svg>\n";
    out.close();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
