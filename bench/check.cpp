#include "../src/visibility.hpp"
#include "scores.hpp"
#include <iostream>

int main() {
    Patch front{};
    for (int i = 0; i < 16; ++i) {
        front[i] = {i / 4 / 3.0, -1.0, 59 + 2 * (i % 4) / 3.0};
    }
    Camera view{0, 0};
    std::vector<Patch> scene{front};
    Point center = evaluate(front, 0.5, 0.5);
    if (std::abs(center.x - 0.5) > 1e-9 || std::abs(center.z - 60) > 1e-9) return 1;
    if (view.project(center).z <= view.project({0.5, 0, 60}).z) return 1;
    Scores scores;
    for (int i = 0; i < 128; ++i) {
        Point p{(i + 0.5) / 64 - 1, 0, 60};
        scores.add(p.x < 0, visible(p, scene, view));
    }
    std::cout << "case,tp,fp,fn,tn,visible_f1\nhalf_cover,"
              << scores.tp << ',' << scores.fp << ',' << scores.fn << ',' << scores.tn << ','
              << scores.f1() << '\n';
    if (std::string(variant) == "B0" && scores.fp != 64) return 1;
    return scores.fn == 0 ? 0 : 1;
}
