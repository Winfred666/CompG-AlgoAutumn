#include "pomni.hpp"
#include <gp_XYZ.hxx>
#include <algorithm>

namespace {
using V = gp_XYZ;
using Row = std::array<V,4>;
const V X{1,0,0}, Y{0,1,0}, Z{0,0,1};
constexpr double pi = 3.141592653589793, k = 0.5522847498307936;

struct Ring {
    V c, a, b;
    Row arc(int j, int n) const {
        double h = 4./3 * std::tan(pi/(2*n));
        auto angle = [&](int i) { return 2*pi*(i%n)/n; };
        auto p = [&](double t) { return c+a*std::cos(t)+b*std::sin(t); };
        auto d = [&](double t) { return (b*std::cos(t)-a*std::sin(t))*h; };
        double u = angle(j), v = angle(j+1);
        return {p(u),p(u)+d(u),p(v)-d(v),p(v)};
    }
};

struct Tailor {
    Pomni& figure;
    std::string side;

    void patch(const std::string& part, const std::array<Row,4>& net) {
        figure.parts.push_back(part+side);
        auto& p = figure.model.patches.emplace_back();
        for (int i = 0; i < 16; ++i) {
            auto& q = net[i/4][i%4];
            p[i] = {q.X(),q.Y(),q.Z()};
        }
    }

    void loft(const std::string& part, std::initializer_list<Ring> rings, int n = 4) {
        for (auto row = rings.begin(); rings.end()-row >= 4; row += 3)
            for (int j = 0; j < n; ++j)
                patch(part, {row[0].arc(j,n),row[1].arc(j,n),row[2].arc(j,n),row[3].arc(j,n)});
    }

    void oval(const std::string& part, V c, V a, V b, V h, int n = 3) {
        loft(part, {{c-h,{},{}},{c-h,a*k,b*k},{c-h*k,a,b},{c,a,b},
                    {c+h*k,a,b},{c+h,a*k,b*k},{c+h,{},{}}},n);
    }

    void cord(const std::string& part, V p, V q, double r, double s) {
        V d = (q-p)/3;
        V a = d.Crossed(std::abs(d.X()) < d.Modulus()*.85 ? X : Y).Normalized();
        V b = d.Crossed(a).Normalized();
        loft(part, {{p,a*r,b*r},{p+d,a*r,b*r},{q-d,a*s,b*s},{q,a*s,b*s}},3);
    }

    template<class F>
    void fit(const std::string& part, F point) {
        std::array<Row,4> net;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                net[i][j] = point(i/3.,j/3.);
        for (int axis = 0; axis < 2; ++axis) {
            for (auto& r : net) {
                auto [a,b,c,d] = r;
                r[1] = (b*18-c*9-a*5+d*2)/6;
                r[2] = (c*18-b*9-d*5+a*2)/6;
            }
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < i; ++j) std::swap(net[i][j],net[j][i]);
        }
        patch(part, net);
    }

    static V skin(double x, double z, double lift) {
        double t = 1-std::pow(x/26,2)-std::pow((z-158.3)/26.7,2);
        return {x,-1-24.5*std::sqrt(std::max(t,0.))-lift,z};
    }

    void eye(double s) {
        auto lens = [&](double r, double a) {
            double x = s*(12.5 + 10.55*r*std::cos(a));
            double z = 161.4 + 11.65*r*std::sin(a) - .55*r*std::cos(a);
            return skin(x,z,3.4*(1-r*r)+.06);
        };
        auto band = [&](const char* name, double inner, double outer) {
            for (int j = 0; j < 6; ++j)
                fit(name,[&](double u,double v) {
                    double r = u == 1 ? outer : inner + u*(outer-inner);
                    double a = pi/3*(j+v == 6 ? 0 : j+v);
                    return lens(r,a+.34*std::max(0.,1-r/.395));
                });
        };
        band("pinwheel",0,.395);
        band("pupil",.395,.445);
        band("eye",.445,.929);
        band("lid",.929,1.02);
        for (int j = 0; j < 3; ++j)
            fit("lash",[&](double u,double v) {
                double a = (s>0 ? 1 : -1)*(.32+.43*j+.065*v);
                return skin(s*(12.5+10.55*(.93+.18*u)*std::cos(a)),
                            161.4+(.93+.18*u)*(11.65*std::sin(a)-.55*std::cos(a)),.34);
            });
        for (int j = 0; j < 4; ++j)
            fit("cheek",[&](double u,double v) {
                double a = pi/2*(j+v == 4 ? 0 : j+v);
                double dx = 4.5*u*std::cos(a);
                return skin(s*(17+dx),150.05+dx*.46+2.65*u*std::sin(a),.22-.3*std::pow(u,8));
            });
    }

    void face() {
        oval("face",{0,-1,158.3},X*26,Y*24.5,Z*26.7,4);
        fit("mouth",[](double u,double v) {
            double x = (u-.5)*5.5;
            return skin(x,139.9-.08*x*x+(v-.5)*.6,.27);
        });
        for (double s : {-1.,1.}) {
            side = s<0 ? ".L" : ".R";
            eye(s);
        }
        side.clear();
    }

    void glove(V w, double s, bool resting) {
        V h = resting ? (X*s*.095-Z).Normalized() : (Z+X*(s<0 ? .37 : -.53)).Normalized();
        V a = h.Crossed(Y)*s;
        V b = Y;
        oval("wrist",w,a*7.65,b*6.5,h*4.3);
        oval("palm",w+h*7,a*6.95,b*4.15,h*8.2,4);
        for (int i : {-1,0,1}) {
            double r = i == -1 ? 1.94 : 2.13;
            V base = w+h*10+a*(i*4.05);
            V end = w+h*(i == -1 ? 22. : i == 0 ? 25. : 24.1)+a*(i*5.15)+b*1.6;
            if (resting) end += a*(1.4+.4*i)+b*1.6;
            V u = a*r, v = b*r;
            loft(i<0 ? "little" : i>0 ? "index" : "middle",
                 {{base,u*.94,v},{base+h*5-b*1.5,u*1.09,v},{end-h*3.8-b*1.6,u,v},{end,u,v},
                  {end+h*1.2+b*.5,u,v},{end+h*r+b*.85,u*k,v*k},{end+h*r+b*.85,{},{}}},3);
        }
        V base = w+h*6+a*4, end = w+h*14+a*9+b*3;
        if (resting) end += h*2-a*1.5;
        loft("thumb",{{base,h*2.8,b*2.8},{base+a*5,h*3,b*3},{end-h*4-b*3,a*2.4,b*2.4},
                      {end,a*2.2,b*2.2},{end+h+b,a*2.2,b*2.2},{end+h*2+b*2,a*1.2,b*1.2},
                      {end+h*2+b*2,{},{}}},3);
    }

    void arm(double s, bool resting, bool hand) {
        side = s<0 ? ".L" : ".R";
        V wrist = resting ? V(s*26.6,-13,82) : s<0 ? V(4,-32.5,138) : V(-8,-39,124);
        if (hand) {
            glove(wrist,s,resting);
        } else {
            V cuff = resting ? V(s*26,-.5,106) : V(s*18,-15,s<0 ? 115 : 110);
            V elbow = resting ? V(s*26,-4,98) : V(s*10,-23,s<0 ? 118 : 108);
            V shoulder{s*24.5,1,124};
            V h = (cuff-shoulder).Normalized();
            V a = h.Crossed(X).Normalized(), b = a.Crossed(h);
            oval("sleeve",cuff-h*13.6,a*13.75,b*13.5,h*15.7,6);
            oval("hem",cuff,a*7.5,b*7.5,h*3.75);
            V f = (wrist-elbow).Normalized();
            V u = h.Crossed(f).Normalized()*2.45;
            V v = h.Crossed(u), m = (h+f).Normalized().Crossed(u), n = f.Crossed(u);
            loft("arm",{{cuff,u,v},{cuff+h*3,u,v},{elbow-(h+f)*1.4,u,m},{elbow,u,m},
                        {elbow+(h+f)*2,u,m},{wrist-f*6,u,n},{wrist,u,n}},3);
        }
        side.clear();
    }

    void torso() {
        oval("neck",{0,0,134},X*7,Y*7,Z*7);
        loft("tunic",{{{0,0,67},{},{}},{{0,0,67},X*9,Y*12},{{0,0,79},X*18,Y*16},
                      {{0,0,94},X*15.7,Y*15},{{0,0,109},X*15,Y*14},{{0,0,120},X*23,Y*20},
                      {{0,0,134},X*11,Y*10}},8);
        for (double z : {95.,116.}) oval("button",{0,-17,z},X*6.3,Y*6.2,Z*6.4);
        for (double s : {-1.,1.}) {
            side = s<0 ? ".L" : ".R";
            for (int j = 0; j < 4; ++j)
                fit("collar",[&](double u, double v) {
                    double a = j ? .22+(j-1+u)*(pi-.22)/3 : .22*u;
                    double tip = j ? std::max(0.,2-j-u) : u;
                    double fold = std::sin(a*8)*(.4+.7*v);
                    double r = 10.8+v*(7.1+tip*2.5)+fold*.65;
                    return V(s*(r*std::sin(a)+v*(pi-a)*.37),-r*std::cos(a),
                             137.8-v*(6.4+tip*7.3)+fold+3.8*v*(1-v));
                });
        }
        side.clear();
    }

    void cap() {
        V c{0,0,160}, d{0,-19.7,25.4}, normal = X.Crossed(d).Normalized();
        V a = X*29.5;
        loft("brim",{{c+normal*2,a*.83,d*.83},{c+normal*4,a*.97,d*.97},
                     {c+normal*3,a*1.035,d*1.035},{c,a*1.035,d*1.035},
                     {c-normal*3,a*1.035,d*1.035},{c-normal*4,a*.96,d*.96},
                     {c-normal*2,a*.84,d*.84}});
        for (double s : {-1.,1.}) {
            side = s<0 ? ".L" : ".R";
            V x = X*s;
            V front = c+d, back = c-d, edge = c+a*s, tip{59*s,22,149};
            V top{0,4,196.5}, rear{0,30,177};
            std::array<Row,5> seam{{
                {front,{0,-15,192},{0,-7,196},top},
                {top,{0,16,196},{0,26,190},rear},
                {rear,{0,34,161},{0,28,145},back},
                {back,back+x*29.5*k,edge-d*k,edge},
                {edge,edge+d*k,front+x*29.5*k,front}
            }};
            V p{34*s,-9,181}, q{34*s,3,200}, r{34*s,23,191}, t{34*s,27,166}, u{34*s,8,164};
            std::array<Row,5> peak{{
                {p,p+Z*9,q-Y*8,q},
                {q,q+Y*7,r+Z*6,r},
                {r,r-Z*8,t+Z*7,t},
                {t,t-Y*5-Z*6,u+Y*9,u},
                {u,u-Y*10,p-Z*10,p}
            }};
            for (int j = 0; j < 5; ++j) {
                Row b, e, f, g;
                for (int i = 0; i < 4; ++i) {
                    V start = seam[j][i], end = peak[j][i];
                    double dx = std::abs(end.X()-start.X());
                    b[i] = start+x*(.5*dx);
                    e[i] = end-x*(.18*dx)+Z*(end.Z()<170 ? -5 : -1);
                    f[i] = end+x*10+Z*(end.Z()>185 ? -2 : 7);
                    g[i] = tip+(end-tip)*.25+Z*13;
                }
                patch("crown",{seam[j],b,e,peak[j]});
                patch("horn",{peak[j],f,g,{tip,tip,tip,tip}});
            }
            oval("bell",tip-Z*1.3,X*4,Y*4,Z*4.1,4);
            fit("bob",[&](double u,double v) {
                double a = .1+.5*u;
                double r = 25.5+7.1*v+.38*std::sin(v*pi);
                return V(s*r*std::cos(a),-1-r*std::sin(a),172+u*3-v*(39+9*u));
            });
            fit("fringe",[&](double u,double v) {
                double x = s*(.32+u*((s<0 ? 7. : 5.2)+2.2*v)+v*.9);
                double z = 183.4-(s<0 ? 11 : 6.5)*v-.5*u;
                return skin(x,z,-.35+2.4*v+.9*std::sin(pi*u));
            });
        }
        side.clear();
    }

    void leg(double s) {
        side = s<0 ? ".L" : ".R";
        V a = X*s;
        V ankle{17*s,-1,23};
        V hip{11.8*s,.4,73};
        V h = (ankle-hip).Normalized(), b = h.Crossed(Y);
        oval("trouser",hip,b*11.4,Y*11.6,h*12.3,6);
        V seam = hip-Z*1.6-a*2;
        V d = (a+Z).Normalized();
        oval("piping",seam+Z*3,d*14.35,Y*13.45,(a-Z)*2.45,4);
        V knee = hip+h*12.3;
        oval("knee",knee,b*6.25,Y*6.25,h*3.7);
        cord("leg",knee,ankle,2.45,2.6);
        V foot = (a*.53-Y*.848).Normalized(), across = Z.Crossed(foot);
        auto ring = [&](double z, double offset, double w, double l) {
            return Ring{ankle+Z*(z-23)+foot*offset,across*w,foot*l};
        };
        loft("boot",{ring(0,6,0,0),ring(0,6,6,10),ring(0,6,8,14),ring(1.2,6,8,14),
                     ring(6,5,8.5,13),ring(15,2,7.5,10),ring(18,0,5.7,6)});
        loft("top", {ring(15,0,7.4,8.1),ring(21,0,6.5,7.3),ring(21,0,6.3,6.3),
                     ring(28,-1,5.7,5.7),ring(29,-1,5.7,5.7),ring(26,0,3.4,3.4),ring(23,0,2,2)});
        side.clear();
    }
};
}

Pomni::Pomni(int level, bool resting) {
    Tailor build{*this,{}};
    build.face();
    build.arm(-1,resting,true);
    if (level >= 2) {
        build.torso();
        build.arm(1,resting,true);
        for (double s : {-1.,1.}) build.arm(s,resting,false);
    }
    if (level >= 3) {
        build.cap();
        for (double s : {-1.,1.}) build.leg(s);
    }
}
