#include "dense.hpp"
#include <algorithm>

namespace {
constexpr int cell=391, gutter=9;

std::ofstream svg(const fs::path& file, double height) {
    auto out=output(file);
    out << "<svg xmlns='http://www.w3.org/2000/svg' width='160mm' height='" << height/10
        << "mm' viewBox='0 0 1600 " << height << "'>\n<rect width='100%' height='100%' fill='white'/>\n"
        << std::fixed << std::setprecision(2);
    return out;
}

void tile(std::ostream& out, const Panel& p, int b, const Crop& box, double y, bool errors) {
    bool evidence=!b && !p.blocked.empty();
    double k=cell/box.w, h=box.h*k;
    auto point = [&](size_t j, double t) {
        Point q=p.project(j,t);
        return Point{cell*.5+(q.x-box.x)*k,h*.5-(q.y-box.y)*k,0};
    };
    out << "<svg x='" << 4+b*(cell+gutter) << "' y='" << y << "' width='" << cell
        << "' height='" << h << "' overflow='hidden' fill='none' stroke-linejoin='round' stroke-linecap='round'>\n";
    std::ostringstream paths[4];
    for (auto& path : paths) path << std::fixed << std::setprecision(2);
    for (size_t j=0; j<p.curves.size(); ++j) {
        Point a=point(j,0);
        bool running[4]{};
        for (int i=0; i<steps; ++i) {
            Point z=point(j,(i+1.)/steps);
            int id=j*steps+i;
            char gt=p.data[0].labels[id], pred=p.data[b].labels[id];
            bool intersects = std::max(a.x,z.x)>=-2 && std::min(a.x,z.x)<=cell+2 &&
                              std::max(a.y,z.y)>=-2 && std::min(a.y,z.y)<=h+2;
            auto line = [&](int layer, bool draw) {
                if (draw && intersects) {
                    if (!running[layer]) paths[layer] << 'M' << a.x << ' ' << a.y;
                    paths[layer] << 'L' << z.x << ' ' << z.y;
                }
                running[layer]=draw && intersects;
            };
            bool blocked=!p.blocked.empty() && p.blocked[id];
            line(p.curves[j].boundary(),!blocked && gt!='?' && (errors ? gt : pred)=='1');
            if (evidence) line(2,blocked);
            if (errors) {
                line(2,!blocked && gt=='0' && pred=='1');
                line(3,!blocked && gt=='1' && pred=='0');
            }
            a=z;
        }
    }
    auto ink = [&](int i, const char* color, double stroke) {
        out << "<path stroke='" << color << "' stroke-width='" << stroke << "'"
            << (i==3 ? " stroke-dasharray='3 1.8' stroke-linecap='butt'" : "") << " d='" << paths[i].str() << "'/>\n";
    };
    ink(0,errors || evidence ? "#dce3e6" : "#448ba8",.68);
    ink(1,errors || evidence ? "#c6d0d7" : "#20394e",1.1);
    if (evidence) ink(2,"#00766b",1.6);
    if (errors) {
        ink(2,"#ca4b1a",1.6);
        ink(3,"#183552",1.8);
    }
    if (p.data[b].state!="complete")
        out << "<path stroke='#555' stroke-width='2' d='M4 4l12 12M4 16L16 4'/>";
    out << "</svg>\n";
}

std::string color(double t, bool diverging) {
    int lo=diverging ? 0xf5f5f4 : 0xeef4f4;
    int hi=diverging && t<0 ? 0xad4013 : 0x093f62;
    std::ostringstream s;
    s << '#' << std::hex << std::setfill('0');
    for (int i : {16,8,0}) {
        int a=lo>>i&255, b=hi>>i&255;
        s << std::setw(2) << std::lround(a+std::abs(t)*(b-a));
    }
    return s.str();
}
}

void spread(const fs::path& dir, std::ostream& rows, const std::vector<Panel>& panels, std::string page, bool errors) {
    double height=0;
    for (auto& p : panels)
        for (auto& crop : p.crops) height+=cell*crop.h/crop.w+gutter;
    auto out=svg(dir / "plates" / (page+".svg"),height);
    double y=4;
    int row=0;
    for (const auto& p : panels)
        for (auto& box : p.crops) {
            double h=cell*box.h/box.w;
            rows << page << ',' << ++row << ',' << p.test.id << ',' << box.name << ",4," << y
                 << ',' << cell << ',' << h << ',' << cell+gutter << '\n';
            for (int b=0; b<4; ++b) tile(out,p,b,box,y,errors && b);
            y+=h+gutter;
        }
    out << "</svg>\n";
}

std::ofstream layout(const fs::path& dir) {
    fs::create_directories(dir / "plates");
    auto rows=output(dir / "layout.csv");
    rows << "page,row,case,region,x0,y0,cell_width,cell_height,pitch\n";
    return rows;
}

void plates(const fs::path& dir, const std::vector<Case>& cases) {
    auto rows=layout(dir);
    auto sheet = [&](std::string name, const std::vector<size_t>& indices, bool details) {
        std::vector<Panel> panels;
        panels.reserve(indices.size());
        for (auto i : indices) {
            auto& p=panels.emplace_back(cases.at(i));
            p.load(dir);
            if (!details) p.crops.resize(1);
        }
        spread(dir,rows,panels,(details ? "grid-" : "atlas-")+name,false);
        if (details) spread(dir,rows,panels,"error-"+name,true);
    };
    for (size_t i=0; i<cases.size(); i+=2)
        sheet(cases[i].id+"-"+cases[i+1].id,{i,i+1},true);
    if (cases.size()==32) {
        sheet("front",{0,8,16,24},false);
        sheet("dense-1",{24,25,26,27},false);
        sheet("dense-2",{28,29,30,31},false);
    }
}

void chart(const fs::path& dir, const std::vector<Summary>& stats) {
    fs::create_directories(dir / "plates");
    auto out=svg(dir / "plates/metrics.svg",1280);
    int cols=stats.size()/4;
    double difference=.01, gap=.001;
    for (const auto& s : stats) {
        if (s.disagreement<0) continue;
        difference=std::max(difference,s.disagreement);
        gap=std::max(gap,std::abs(s.methods[2].f1-s.methods[1].f1));
    }
    difference=std::ceil(difference*100)/100;
    gap=std::ceil(gap*1000)/1000;
    output(dir / "ranges.csv") << "metric,low,high,transform\nf1,0,1,linear\nseconds,0.0001,1000,log10\n"
        << "coverage5,0,1,linear\ncoverage,0,1,linear\ndisagreement,0," << difference
        << ",linear\nf1_B2_minus_B1," << -gap << ',' << gap << ",linear\n";
    for (int q=0; q<6; ++q) {
        int x0=10+820*(q%2), y0=6+500*(q/2), rows=q>=4 ? 1 : 3;
        double dy=rows==1 ? 45 : 32, dx=760./cols;
        auto rect=[&](double x,double y,double w,double h,double t) {
            out << "<rect x='" << x << "' y='" << y << "' width='" << w << "' height='" << h
                << "' fill='" << color(t,q==5) << "'/>\n";
        };
        for (int level=0; level<4; ++level)
            for (int j=0; j<cols; ++j)
                for (int b=0; b<rows; ++b) {
                    const auto& s=stats[level*cols+j];
                    auto& m=s.methods[b];
                    double x=x0+j*dx, y=y0+level*(rows*dy+7)+b*dy;
                    double value[]={m.f1,m.seconds,m.five,m.coverage,s.disagreement,s.disagreement};
                    double z=value[q];
                    if (z<0) {
                        out << "<path stroke='#555' stroke-width='2' d='M" << x+dx/2-6 << ' '
                            << y+dy/2-6 << "l12 12m-12 0l12-12'/>\n";
                        continue;
                    }
                    if (q==1) z=std::clamp((std::log10(std::max(z,1e-4))+4)/7,0.,1.);
                    if (q==4) z/=difference;
                    if (q==5) z=(s.methods[2].f1-s.methods[1].f1)/gap;
                    rect(x,y,dx-3,dy-3,z);
                    if ((q==1 ? m.seconds : z)==0) out << "<circle cx='" << x+dx/2 << "' cy='" << y+dy/2
                                  << "' r='5' fill='none' stroke='#253a4c' stroke-width='2'/>\n";
                    if (q==5 && z!=0)
                        out << "<path fill='" << (std::abs(z)>.6 ? "white" : "#243843") << "' d='M"
                            << x+dx/2+(z>0 ? 5 : -5) << ' ' << y+dy/2-1.5
                            << (z>0 ? "l-12-7v14Z" : "l12-7v14Z") << "'/>\n";
                    if ((q==1 && m.timedOut) || (q==2 && m.seconds>5))
                        out << "<path fill='#c6581b' stroke='white' d='M" << x << ' ' << y << "h14l-14 14Z'/>\n";
                }
        int y=y0+4*(rows*dy+7)+9;
        out << "<defs><linearGradient id='r" << q << "'><stop stop-color='" << color(q==5 ? -1 : 0,q==5)
            << "'/>";
        if (q==5) out << "<stop offset='.5' stop-color='" << color(0,true) << "'/>";
        out << "<stop offset='1' stop-color='" << color(1,false) << "'/></linearGradient></defs>"
            << "<rect x='" << x0 << "' y='" << y << "' width='760' height='13' fill='url(#r" << q << ")'/>\n";
        int ticks=q==1 ? 7 : 4;
        for (int i=0; i<=ticks; ++i)
            out << "<path stroke='#333' stroke-width='1.6' d='M" << x0+i*759./ticks << ' ' << y+13 << "v7'/>\n";
    }
    out << "</svg>\n";
}

void shifts(const fs::path& dir, const std::vector<Case>& cases, const std::vector<Masks>& counts) {
    auto out=svg(dir / "plates/shifts.svg",1280);
    auto points=output(dir / "points.csv");
    points << "case,method,mask,x_mm,y_mm,visible_f1\n";
    for (int level=0; level<4; ++level) {
        int y=25+320*level;
        for (int t=0; t<=6; ++t) {
            out << "<path stroke='#cbd6db' stroke-width='1.2' d='M16 " << y+45*t << "h1568'/>\n"
                << "<path stroke='#485c66' stroke-width='1.8' d='M6 " << y+45*t << "h10'/>\n";
        }
        for (int j=0; j<8; ++j) {
            auto& pair=counts.at(8*level+j);
            int center=114+196*j;
            if (j) out << "<path stroke='#d4dfe3' stroke-width='1.2' stroke-dasharray='5 5' d='M"
                       << center-98 << ' ' << y << "v270'/>\n";
            for (int b : {2,3}) {
                int x=center+(b==2 ? -31 : 31);
                auto ink=b==2 ? "#a04418" : "#103d5d";
                auto position=[&](int m) { return y+2250*(1-pair[m].scores[b].f1()); };
                out << "<path stroke='" << ink << "' stroke-width='2.8' d='M" << x << ' ' << position(0)
                    << "V" << position(1) << "'/>\n";
                for (int m : {0,1}) {
                    points << cases.at(8*level+j).id << ',' << methods[b] << (m ? ",retained," : ",frozen,")
                           << x*.1 << ',' << position(m)*.1 << ',' << pair[m].scores[b].f1() << '\n';
                    if (b==2) out << "<circle cx='" << x << "' cy='" << position(m) << "' r='9'";
                    else out << "<rect x='" << x-8 << "' y='" << position(m)-8 << "' width='16' height='16'";
                    out << " stroke='" << ink << "' stroke-width='3' fill='" << (m ? ink : "white") << "'/>\n";
                }
            }
        }
    }
    out << "</svg>\n";
}
