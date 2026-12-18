#include "dense.hpp"

void Paired::add(const std::array<Result,4>& data, int i) {
    char gt=data[0].labels[i];
    for (int b=1; b<=3; ++b) scores[b].add(gt=='1',data[b].labels[i]=='1');
    bool a=gt==data[2].labels[i], b=gt==data[3].labels[i];
    ++(a ? (b ? both : only1) : (b ? only2 : neither));
    sharedFN += gt=='1' && !a && !b;
}

struct Counts {
    int total=0, valid=0, switches=0;
    std::array<int,4> known{}, known5{}, supported{}, supported5{};
    std::array<Scores,4> scores{};
    Paired pair;

    void add(const std::array<Result,4>& data, int i, bool adjacent) {
        char gt=data[0].labels[i];
        ++total;
        valid += gt!='?';
        switches += adjacent && gt!='?' && data[0].labels[i-1]!='?' && gt!=data[0].labels[i-1];
        bool common = gt!='?';
        for (int b=1; b<=3; ++b) {
            char p=data[b].labels[i];
            if (p=='?') {
                common=false;
                continue;
            }
            ++known[b];
            known5[b] += i<data[b].five;
            if (gt=='?') continue;
            ++supported[b];
            supported5[b] += i<data[b].five;
            scores[b].add(gt=='1',p=='1');
        }
        if (common) pair.add(data,i);
    }
};

void fraction(std::ostream& out, int a, int b) {
    if (b) out << double(a)/b;
}

void f1(std::ostream& out, Scores s) {
    if (2*s.tp+s.fp+s.fn) out << s.f1();
}

void report(const fs::path& dir, const std::vector<Case>& cases) {
    std::vector<Summary> stats;
    auto scores=output(dir / "scores.csv"), pairs=output(dir / "paired.csv");
    scores << "case,region,method,status,seconds,samples,valid,switches,known,unknown,coverage,known_valid,valid_coverage,"
              "status_5s,known_5s,unknown_5s,coverage_5s,known_valid_5s,valid_coverage_5s,tp,fp,fn,tn,visible_f1,partial_tp,partial_fp,partial_fn,partial_tn\n";
    pairs << "case,region,status,common_valid,both_correct,only_B1_correct,only_B2_correct,both_wrong,disagree,disagreement";
    for (auto name : {"B0","B1","B2"}) pairs << ',' << name << "_fp," << name << "_fn," << name << "_f1";
    pairs << '\n';
    fs::create_directories(dir / "segments");
    for (auto c : cases) {
        auto& summary=stats.emplace_back();
        Panel p(c);
        p.load(dir);
        auto file=output(dir / "segments" / (c.id+".csv"));
        file << "source,i,gt,b0,b1,b2,b0_5s,b1_5s,b2_5s,x0,y0,x1,y1,xm,ym\n" << std::fixed << std::setprecision(5);
        std::vector<Counts> counts(p.crops.size());
        for (size_t j=0; j<p.curves.size(); ++j) {
            auto source=p.source(j);
            auto prev=p.project(j,0);
            std::vector<bool> inside(p.crops.size());
            for (int i=0; i<steps; ++i) {
                int id=j*steps+i;
                auto mid=p.project(j,(i+.5)/steps), end=p.project(j,(i+1.)/steps);
                file << source << ',' << i;
                for (auto& r : p.data) file << ',' << r.labels[id];
                for (int b=1; b<=3; ++b) {
                    auto& r=p.data[b];
                    file << ',' << (id<r.five ? r.labels[id] : '?');
                }
                file << ',' << prev.x << ',' << prev.y << ',' << end.x << ',' << end.y
                     << ',' << mid.x << ',' << mid.y << '\n';
                prev=end;
                for (size_t k=0; k<p.crops.size(); ++k) {
                    bool in=k==0 || p.crops[k].contains(mid);
                    if (in) counts[k].add(p.data,id,inside[k]);
                    inside[k]=in;
                }
            }
        }
        for (size_t k=0; k<counts.size(); ++k) {
            const auto& a=counts[k];
            std::string key=c.id+","+p.crops[k].name+",";
            bool complete=true;
            for (int b=1; b<=3; ++b) {
                const auto& r=p.data[b];
                bool done=r.state=="complete";
                complete &= done;
                scores << key << methods[b] << ',' << r.state << ',' << r.time << ',' << a.total << ','
                       << a.valid << ',' << a.switches << ',' << a.known[b] << ',' << a.total-a.known[b] << ',';
                fraction(scores,a.known[b],a.total);
                scores << ',' << a.supported[b] << ',';
                fraction(scores,a.supported[b],a.valid);
                scores << ',' << (r.time>5 ? "timeout" : r.state) << ',' << a.known5[b] << ',' << a.total-a.known5[b] << ',';
                fraction(scores,a.known5[b],a.total);
                scores << ',' << a.supported5[b] << ',';
                fraction(scores,a.supported5[b],a.valid);
                auto s=a.scores[b];
                if (!k) summary.methods[b-1] = {done ? s.f1() : -1,r.state=="failed" ? -1 : r.time,
                    double(a.known5[b])/a.total,double(a.known[b])/a.total,r.state=="timeout"};
                scores << (done ? "," : ",,,,,,") << s.tp << ',' << s.fp << ',' << s.fn << ',' << s.tn;
                if (done) {
                    scores << ',';
                    f1(scores,s);
                    scores << ",,,,";
                }
                scores << '\n';
            }
            const auto& pair=a.pair;
            int diff=pair.disagree(), common=pair.common();
            if (!k) summary.disagreement = common && complete ? double(diff)/common : -1;
            pairs << key << (complete ? "complete" : "partial") << ',' << common << ',' << pair.both
                  << ',' << pair.only1 << ',' << pair.only2 << ',' << pair.neither << ',' << diff << ',';
            fraction(pairs,diff,common);
            for (int b=1; b<=3; ++b) {
                auto s=pair.scores[b];
                pairs << ',' << s.fp << ',' << s.fn << ',';
                f1(pairs,s);
            }
            pairs << '\n';
        }
    }
    chart(dir,stats);
}
