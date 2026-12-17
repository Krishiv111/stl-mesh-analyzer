// stldataset: generate labelled training data for the part classifier.
//
//   stldataset out.csv [--per-class 500] [--seed 1] [--stl-dir dir]
//
// Writes one row per random part: class id, class name, then shapeFeatures().
// --stl-dir also saves the first few meshes of each class as STL files.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

#include "stl/features.hpp"
#include "stl/parts.hpp"
#include "stl/stl_io.hpp"

using namespace stl;

int main(int argc, char** argv) {
    std::string out, stlDir;
    int perClass = 500;
    unsigned seed = 1;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--per-class" && i + 1 < argc) perClass = std::stoi(argv[++i]);
        else if (a == "--seed" && i + 1 < argc) seed = unsigned(std::stoul(argv[++i]));
        else if (a == "--stl-dir" && i + 1 < argc) stlDir = argv[++i];
        else out = a;
    }
    if (out.empty()) {
        std::cerr << "usage: stldataset out.csv [--per-class N] [--seed S] [--stl-dir dir]\n";
        return 1;
    }
    std::ofstream csv(out);
    csv << "feature_version=" << kFeatureVersion << '\n';
    csv << "class_id,class_name";
    for (const auto& n : featureNames()) csv << ',' << n;
    csv << '\n';
    if (!stlDir.empty()) std::filesystem::create_directories(stlDir);

    std::mt19937 rng(seed);
    const auto& classes = partClasses();
    for (int c = 0; c < int(classes.size()); ++c) {
        for (int i = 0; i < perClass; ++i) {
            Mesh m = randomPart(c, rng);
            if (!stlDir.empty() && i < 3)
                writeStl(m, (std::filesystem::path(stlDir) / (classes[c] + "_" + std::to_string(i) + ".stl")).string(),
                         StlFormat::Binary);
            csv << c << ',' << classes[c];
            for (float v : shapeFeatures(m)) csv << ',' << v;
            csv << '\n';
        }
        std::cerr << "  " << classes[c] << ": " << perClass << '\n';
    }
    std::cerr << "wrote " << out << '\n';
    return 0;
}
