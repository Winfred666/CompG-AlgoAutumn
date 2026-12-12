#include "../src/visibility.hpp"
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
    int tp = 0, fp = 0, fn = 0, tn = 0;
    for (int i = 0; i < 128; ++i) {
        Point p{(i + 0.5) / 64 - 1, 0, 60};
        bool expected = p.x < 0;
        bool kept = visible(p, scene, view);
        if (expected) kept ? ++tp : ++fn;
        else kept ? ++fp : ++tn;
    }
    std::cout << "case,tp,fp,fn,tn,visible_f1\nhalf_cover,"
              << tp << ',' << fp << ',' << fn << ',' << tn << ','
              << 2.0 * tp / (2 * tp + fp + fn) << '\n';
    if (std::string(variant) == "B0" && fp != 64) return 1;
    return fn == 0 ? 0 : 1;
}
