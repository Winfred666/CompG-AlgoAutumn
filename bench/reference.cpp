#include "hlr.hpp"
#include <Standard_Version.hxx>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace fs = std::filesystem;

static const std::string header =
    "model\tocct\tinput_hash\tazimuth_deg\televation_deg\tselection\tpatch_or_edge\tvarying_axis\tfixed_value\tfirst\tlast\tvisibility";

static std::string source(const std::string& key, const Model& model, const Curve& c, size_t i) {
    std::ostringstream out;
    out << key << '\t';
    if (c.patch)
        out << c.patch - model.patches.data() + 1 << '\t' << "uv"[c.axis] << '\t' << std::setprecision(17) << c.s;
    else
        out << i + 1 << "\t-\t-";
    return out.str() + '\t';
}

static Reference replay(const fs::path& path, const std::string& key, const Model& model,
                        const std::vector<Curve>& curves) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Missing reference " + path.string());
    std::string line;
    auto invalid = std::runtime_error("Invalid reference " + path.string());
    if (!std::getline(in, line) || line != header) throw invalid;
    Reference result(curves.size());
    for (size_t i = 0; i < curves.size(); ++i) {
        auto prefix = source(key, model, curves[i], i);
        double next = curves[i].first;
        do {
            if (!std::getline(in, line) || line.compare(0, prefix.size(), prefix)) throw invalid;
            std::istringstream row(line.substr(prefix.size()));
            Interval part;
            std::string label;
            if (!(row >> part.first >> part.last >> label) || part.first != next ||
                part.last <= next || part.last > curves[i].last || !(row >> std::ws).eof())
                throw invalid;
            if (label == "visible") part.visible = true;
            else if (label == "hidden") part.visible = false;
            else if (label != "unsupported") throw invalid;
            result[i].push_back(part);
            next = part.last;
        } while (next < curves[i].last);
    }
    if (std::getline(in, line)) throw invalid;
    std::cerr << "replay " << path << '\n';
    return result;
}

Reference ReferenceCache::get(const Model& model, Camera view, int density, const std::vector<Curve>& curves) {
    std::ostringstream id;
    id << model.name << '\t' << OCC_VERSION_COMPLETE << '\t' << model.version << '\t'
       << view.azimuth << '\t' << view.elevation << '\t'
       << (model.patches.empty() ? "edges" : "iso" + std::to_string(density));
    std::string name = id.str();
    std::replace(name.begin(), name.end(), '\t', '-');
    fs::path path = directory / (name + ".tsv");
    if (mode == "replay" || (mode == "auto" && fs::exists(path)))
        return replay(path, id.str(), model, curves);
    if (mode != "auto" && mode != "fresh") throw std::runtime_error("Expected auto, fresh or replay");
    if (!generated) {
        plate();
        fs::create_directories(directory);
        generated = true;
    }
    auto result = exactVisibility(model, view, curves);
    std::ofstream out(path);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << header << '\n' << std::setprecision(17);
    for (size_t i = 0; i < curves.size(); ++i) {
        auto prefix = source(id.str(), model, curves[i], i);
        for (auto part : result[i])
            out << prefix << part.first << '\t' << part.last << '\t'
                << (!part.visible ? "unsupported" : *part.visible ? "visible" : "hidden") << '\n';
    }
    out.close();
    std::cerr << "exact HLR " << path << '\n';
    return result;
}

std::vector<Labels> midpointLabels(const Reference& reference) {
    std::vector<Labels> labels(reference.size());
    for (size_t i = 0; i < reference.size(); ++i)
        for (auto part : reference[i])
            for (int j = 0; j < steps; ++j) {
                double t = (j + 0.5) / steps;
                if (part.first < t && t < part.last) labels[i][j] = part.visible;
            }
    return labels;
}
