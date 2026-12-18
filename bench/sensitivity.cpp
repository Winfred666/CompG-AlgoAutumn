#include "dense.hpp"
#include <algorithm>
#include <map>

namespace {
using Evidence = std::map<std::string,std::array<int,steps>>;

Evidence intersections(const fs::path& tables, const std::vector<Case>& cases) {
    Evidence hits;
    std::string line,id,source,part,b1,b2;
    for (auto& entry : fs::directory_iterator(tables)) {
        auto path=entry.path();
        if (path.extension()!=".csv" || path.stem().string().find("intersections")!=0) continue;
        std::ifstream file(path);
        std::getline(file,line);
        while (std::getline(file,line)) {
            std::replace(line.begin(),line.end(),',',' ');
            int i,same;
            if (!(std::istringstream(line)>>id>>source>>i>>part>>b1>>b2>>same) || (same!=0 && same!=1))
                throw std::runtime_error("Invalid intersection in "+path.string());
            hits[id+","+source].at(i) |= same ? 1 : 2;
        }
    }
    std::ifstream totals(tables / "occlusion.csv");
    std::getline(totals,line);
    std::map<std::string,std::array<int,3>> counts;
    for (auto& c : cases) counts[c.id]={};
    for (auto& [key,flags] : hits) {
        auto& count=counts.at(key.substr(0,key.find(',')));
        for (int f : flags) if (f) ++count[f-1];
    }
    while (std::getline(totals,line)) {
        std::replace(line.begin(),line.end(),',',' ');
        int visible,same,other,both,distinct;
        if (!(std::istringstream(line)>>id>>visible>>same>>other>>both>>distinct))
            throw std::runtime_error("Invalid occlusion totals");
        auto found=counts.find(id);
        if (found==counts.end()) continue;
        if (found->second!=std::array<int,3>{same-both,other-both,both} || same+other-both!=distinct)
            throw std::runtime_error("Incomplete intersections for "+id);
        counts.erase(found);
    }
    if (!counts.empty()) throw std::runtime_error("Missing intersection tables");
    return hits;
}

void loadSegments(const fs::path& dir, Panel& p, Evidence& hits, std::ostream& excluded) {
    auto id=p.test.id;
    std::ifstream file(dir / "segments" / (id+".csv"));
    std::string line,source;
    std::getline(file,line);
    for (auto& r : p.data) r.state="complete";
    for (size_t j=0; j<p.curves.size(); ++j) {
        auto expected=p.source(j), key=id+","+expected;
        auto hit=hits.find(key);
        for (int i=0; i<steps; ++i) {
            int index;
            std::array<char,4> labels;
            std::getline(file,line);
            std::replace(line.begin(),line.end(),',',' ');
            std::istringstream row(line);
            if (!(row>>source>>index) || index!=i || source!=expected)
                throw std::runtime_error("Expected segment "+key+","+std::to_string(i));
            for (int b=0; b<4; ++b) {
                char& c=labels[b];
                if (!(row>>c) || (c!='0' && c!='1' && (b || c!='?')))
                    throw std::runtime_error("Expected complete predictions for "+key);
                p.data[b].labels+=c;
            }
            int flag=hit==hits.end() ? 0 : hit->second[i];
            p.blocked.push_back(flag);
            if (!flag) continue;
            if (labels[0]!='1') throw std::runtime_error("Intersection outside OCCT-visible set "+key);
            excluded << key << ',' << i << ',' << (flag&1) << ',' << (flag>>1) << ','
                     << labels[1] << ',' << labels[2] << ',' << labels[3] << '\n';
        }
        if (hit!=hits.end()) hits.erase(hit);
    }
    if (std::getline(file,line)) throw std::runtime_error("Unexpected extra segments in "+id);
}

void writeScores(std::ostream& out, std::string id, std::string region, const Masks& masks) {
    for (int m : {0,1}) {
        auto& a=masks[m];
        auto visible=a.scores[1].tp+a.scores[1].fn;
        out << id << ',' << region << (m ? ",retained," : ",frozen,") << a.common() << ',' << visible
            << ',' << masks[0].common()-a.common() << ',' << a.sharedFN << ',' << masks[0].sharedFN-a.sharedFN
            << ',' << a.disagree() << ',';
        fraction(out,a.disagree(),a.common());
        for (int b=1; b<4; ++b) {
            auto s=a.scores[b];
            out << ',' << s.tp << ',' << s.fp << ',' << s.fn << ',' << s.tn << ',';
            f1(out,s);
        }
        double gap=a.scores[3].f1()-a.scores[2].f1();
        if (std::isfinite(gap)) out << ',' << gap << ',' << (gap>0 ? "B2" : gap<0 ? "B1" : "tie");
        else out << ",,";
        out << '\n';
    }
}
}

void sensitivity(const fs::path& dir, const std::vector<Case>& cases) {
    auto hits=intersections(dir / "tables",cases);
    auto dest=dir / "sensitivity";
    auto rows=layout(dest);
    auto excluded=output(dest / "excluded.csv"), scores=output(dest / "scores.csv");
    excluded << "case,source,i,on_source,on_other,b0,b1,b2\n";
    scores << "case,region,mask,common_valid,occt_visible,excluded,shared_fn_occt,excluded_shared_fn_occt,disagree,disagreement";
    for (auto name : {"B0","B1","B2"})
        scores << ',' << name << "_tp," << name << "_fp_occt," << name << "_fn_occt," << name << "_tn," << name << "_f1";
    scores << ",B2_minus_B1,higher\n";
    std::vector<Panel> panels;
    panels.reserve(2);
    std::vector<Masks> whole;
    std::map<std::string,Masks> totals;
    Masks all;
    for (auto& c : cases) {
        auto& p=panels.emplace_back(c);
        loadSegments(dir,p,hits,excluded);
        std::vector<Masks> stats(p.crops.size());
        auto& level=totals[c.id.substr(0,1)+"*"];
        for (size_t i=0; i<p.blocked.size(); ++i) {
            if (p.data[0].labels[i]=='?') continue;
            Point mid=p.project(i/steps,(i%steps+.5)/steps);
            auto add=[&](Masks& masks) {
                masks[0].add(p.data,i);
                if (!p.blocked[i]) masks[1].add(p.data,i);
            };
            add(level);
            add(all);
            for (size_t k=0; k<stats.size(); ++k)
                if (!k || p.crops[k].contains(mid)) add(stats[k]);
        }
        for (size_t k=0; k<stats.size(); ++k) writeScores(scores,c.id,p.crops[k].name,stats[k]);
        whole.push_back(stats.front());
        if (panels.size()==2) {
            spread(dest,rows,panels,"sensitivity-"+panels.front().test.id+"-"+c.id,true);
            panels.clear();
        }
    }
    if (!hits.empty()) throw std::runtime_error("Unmatched intersection "+hits.begin()->first);
    for (auto& [id,a] : totals) writeScores(scores,id,"whole",a);
    writeScores(scores,"ALL","whole",all);
    shifts(dest,cases,whole);
}
