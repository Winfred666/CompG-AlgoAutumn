#include "dense.hpp"
#include "hlr.hpp"
#include <Standard_Version.hxx>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <numeric>

constexpr int budget = 900;
using Clock = std::chrono::steady_clock;

static std::vector<Case> suite(bool pilot) {
    std::vector<Case> tests;
    for (int i : {1,2,3,4}) {
        auto add = [&](const char* id, double az, double el) {
            tests.push_back({"ABCD"[i-1]+std::string(id),std::min(i,3),i==4 ? 4 : 2,{az,el}});
        };
        if (pilot) {
            add("P",23,-11);
            continue;
        }
        add("F",0,0);
        add("L",-35,8);
        add("R",35,8);
        add("S",90,0);
        add("U",0,36);
        add("D",0,-30);
        add("T",79,6);
        add("K",-145,18);
    }
    return tests;
}

Panel::Panel(Case c) : test(c), figure(c.level), curves(figure.model.curves(c.n)) {
    double l=1e6, r=-1e6, b=1e6, t=-1e6;
    Point rim{c.level==1 ? 1e6 : -1e6,0,0};
    for (size_t i = 0; i < figure.model.patches.size(); ++i) {
        auto part = figure.parts[i].substr(0,figure.parts[i].find('.'));
        for (int u = 0; u <= steps; ++u)
            for (int v = 0; v <= steps; ++v) {
                Point p = c.camera.project(evaluate(figure.model.patches[i],double(u)/steps,double(v)/steps));
                l = std::min(l,p.x);
                r = std::max(r,p.x);
                b = std::min(b,p.y);
                t = std::max(t,p.y);
                bool outline = c.level==1 ? part=="face" : c.level==2 ? part=="sleeve"
                                                         : part=="horn" || part=="face";
                if (outline && (c.level==1 ? p.x<rim.x : p.x>rim.x)) rim=p;
            }
    }
    double aspect = c.level==3 ? 1.38 : 1.04;
    double w = 1.047*std::max(r-l,(t-b)/aspect);
    crops.push_back({"whole",(l+r)/2,(t+b)/2,w,w*aspect});
    auto detail = [&](const char* name, Point p, double width) {
        crops.push_back({name,p.x,p.y,width,width*.45});
    };
    detail("gap",c.camera.project({13.2,-32.4,156}),20);
    if (c.level>1) detail("collar",c.camera.project({0,-17,129}),39);
    rim.x += c.level==1 ? 5 : -5;
    detail("rim",rim,26);
}

std::string Panel::source(size_t j) const {
    auto& c = curves[j];
    int a = std::lround(c.s*(test.n+1)), b = test.n+1;
    int d = std::gcd(a,b);
    return std::to_string(c.patch-figure.model.patches.data()+1) + "uv"[c.axis]
         + std::to_string(a/d) + "/" + std::to_string(b/d);
}

static void freeze(const fs::path& dir, const std::vector<Case>& cases) {
    fs::create_directories(dir / "reference");
    auto scenes = output(dir / "cases.csv"), masks = output(dir / "mask.csv");
    auto sources = output(dir / "curves.csv"), boxes = output(dir / "crops.csv");
    scenes << "case,level,n,azimuth,elevation,patches,curves,samples,valid,midpoint_switches,interval_switches,gt_seconds,occt,budget_s,checkpoint_s\n";
    masks << "case,source,valid_0_to_31\n";
    sources << "set,source,patch,part,varying,fixed\n";
    boxes << "case,region,center_x,center_y,width,height\n";
    plate();
    char previous=0;
    for (auto c : cases) {
        Panel panel(c);
        auto& model = panel.figure.model;
        for (auto& box : panel.crops)
            boxes << c.id << ',' << box.name << ',' << box.x << ',' << box.y << ',' << box.w << ',' << box.h << '\n';
        auto start = Clock::now();
        model.buildFaces();
        auto ref = exactVisibility(model,c.camera,panel.curves);
        auto labels = midpointLabels(ref);
        double seconds = std::chrono::duration<double>(Clock::now()-start).count();
        std::string gt;
        int valid=0, switches=0, changes=0;
        for (size_t j=0; j<labels.size(); ++j) {
            auto id = panel.source(j);
            if (c.id[0]!=previous) {
                auto& curve = panel.curves[j];
                auto p = curve.patch-model.patches.data();
                sources << c.id[0] << ',' << id << ',' << p+1 << ',' << panel.figure.parts[p] << ','
                        << "uv"[curve.axis] << ',' << std::setprecision(17) << curve.s << '\n';
            }
            masks << c.id << ',' << id << ',';
            for (size_t i=1; i<ref[j].size(); ++i) {
                auto a=ref[j][i-1].visible, b=ref[j][i].visible;
                changes += a && b && a!=b;
            }
            for (int i=0; i<steps; ++i) {
                auto value = labels[j][i];
                gt += !value ? '?' : *value ? '1' : '0';
                masks << int(value.has_value());
                valid += value.has_value();
                switches += i && value && labels[j][i-1] && value!=labels[j][i-1];
            }
            masks << '\n';
        }
        previous=c.id[0];
        output(dir / "reference" / c.id) << "complete " << seconds << ' ' << 0 << ' ' << gt << '\n';
        scenes << c.id << ',' << c.level << ',' << c.n << ',' << c.camera.azimuth << ',' << c.camera.elevation
               << ',' << model.patches.size() << ',' << labels.size() << ',' << gt.size() << ',' << valid
               << ',' << switches << ',' << changes << ',' << seconds << ',' << OCC_VERSION_COMPLETE << ',' << budget << ",5\n";
        std::cerr << c.id << " GT " << valid << "/" << gt.size() << " " << seconds << "s\n";
    }
}

static void measure(const fs::path& dir, const std::vector<Case>& cases) {
    fs::create_directories(dir / "raw");
    for (auto& c : cases)
        for (int b=1; b<=3; ++b) {
            std::ostringstream command;
            command << "build/" << methods[b] << "/predict " << c.level << ' ' << c.n << ' '
                    << c.camera.azimuth << ' ' << c.camera.elevation << ' ' << budget;
            auto file = output(dir / "raw" / (c.id+methods[b]));
            auto pipe = popen(command.str().c_str(),"r");
            if (!pipe) throw std::runtime_error("Cannot launch solver");
            std::string result;
            char buffer[8192];
            while (fgets(buffer,sizeof buffer,pipe)) result += buffer;
            if (pclose(pipe)) result = "failed 0 0 " + std::string(steps*Panel(c).curves.size(),'?');
            file << result;
            std::cerr << c.id << ' ' << methods[b] << ' ' << result.substr(0,result.rfind(' ')) << '\n';
        }
}

void Panel::load(const fs::path& dir) {
    for (int b=0; b<4; ++b) {
        auto path = b ? dir / "raw" / (test.id+methods[b]) : dir / "reference" / test.id;
        std::ifstream file(path);
        auto& r = data[b];
        if (!(file >> r.state >> r.time >> r.five >> r.labels) || r.labels.size()!=curves.size()*steps)
            throw std::runtime_error("Missing or incomplete result "+path.string());
    }
}

int main(int argc,char** argv) try {
    if (argc!=3) throw std::runtime_error("Expected phase and output directory");
    std::string phase = argv[1];
    bool pilot = phase=="pilot";
    auto cases = suite(pilot);
    fs::path dir = argv[2];
    if (pilot || phase=="freeze") freeze(dir,cases);
    if (pilot || phase=="run") measure(dir,cases);
    if (pilot || phase=="plot") {
        report(dir,cases);
        if (pilot) cases.resize(2);
        plates(dir,cases);
    } else if (phase=="sensitivity") {
        sensitivity(dir,cases);
    } else if (phase!="freeze" && phase!="run") {
        throw std::runtime_error("Expected pilot, freeze, run, plot or sensitivity");
    }
} catch (const Standard_Failure& e) {
    std::cerr << e.GetMessageString() << '\n';
    return 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
