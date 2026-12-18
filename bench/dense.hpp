#pragma once
#include "pomni.hpp"
#include "reference.hpp"
#include "scores.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>

namespace fs = std::filesystem;

struct Case {
    std::string id;
    int level, n;
    Camera camera;
};

struct Crop {
    std::string name;
    double x, y, w, h;

    bool contains(Point p) const {
        return std::abs(p.x-x)*2 <= w && std::abs(p.y-y)*2 <= h;
    }
};

struct Result {
    std::string state;
    double time;
    int five;
    std::string labels;
};

struct Panel {
    Case test;
    Pomni figure;
    std::vector<Curve> curves;
    std::vector<Crop> crops;
    std::array<Result,4> data;
    std::vector<bool> blocked;

    explicit Panel(Case test);
    std::string source(size_t j) const;
    Point project(size_t j, double t) const { return test.camera.project(curves[j].sample(t)); }
    void load(const fs::path& dir);
};

inline std::ofstream output(const fs::path& file) {
    std::ofstream out(file);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << std::setprecision(12);
    return out;
}

inline constexpr std::array<const char*,4> methods{"GT","B0","B1","B2"};
struct Metrics {
    double f1, seconds, five, coverage;
    bool timedOut;
};

struct Summary {
    std::array<Metrics,3> methods;
    double disagreement;
};

struct Paired {
    std::array<Scores,4> scores{};
    int both=0, only1=0, only2=0, neither=0, sharedFN=0;

    void add(const std::array<Result,4>& data, int i);
    int disagree() const { return only1+only2; }
    int common() const { return both+disagree()+neither; }
};

void fraction(std::ostream& out, int a, int b);
void f1(std::ostream& out, Scores s);
std::ofstream layout(const fs::path& dir);
void spread(const fs::path& dir, std::ostream& rows, const std::vector<Panel>& panels, std::string page, bool errors);
using Masks = std::array<Paired,2>;
void shifts(const fs::path& dir, const std::vector<Case>& cases, const std::vector<Masks>& counts);
void sensitivity(const fs::path& dir, const std::vector<Case>& cases);
void chart(const fs::path& dir, const std::vector<Summary>& rows);
void report(const fs::path& dir, const std::vector<Case>& cases);
void plates(const fs::path& dir, const std::vector<Case>& cases);
