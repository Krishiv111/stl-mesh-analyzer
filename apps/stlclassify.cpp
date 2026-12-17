// stlclassify: guess what kind of part an STL file is.
//
//   stlclassify part.stl [more.stl ...] [--model path.onnx] [--json]
//
// The model knows 8 simple part families (block, plate, rod, sphere, cone,
// ring, tube, bracket). Anything else still gets the closest family, so treat
// low confidence as "none of these".
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

#include "stl/classifier.hpp"
#include "stl/stl_io.hpp"

using namespace stl;

int main(int argc, char** argv) {
    std::vector<std::string> files;
    std::string model = PartClassifier::defaultModelPath();
    bool json = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--model" && i + 1 < argc) model = argv[++i];
        else if (a == "--json") json = true;
        else files.push_back(a);
    }
    if (files.empty()) {
        std::cerr << "usage: stlclassify <file.stl>... [--model path.onnx] [--json]\n";
        return 1;
    }

    try {
        PartClassifier clf(model);
        int rc = 0;
        if (json) std::printf("[\n");
        for (std::size_t f = 0; f < files.size(); ++f) {
            Mesh mesh;
            try {
                mesh = readStl(files[f]);
            } catch (const std::exception& e) {
                std::cerr << "stlclassify: " << e.what() << '\n';
                rc = 1;
                continue;
            }
            auto p = clf.classify(mesh);
            if (json) {
                std::printf("  {\"file\": \"%s\", \"label\": \"%s\", \"confidence\": %.4f, \"scores\": {",
                            files[f].c_str(), p.label.c_str(), p.confidence);
                for (std::size_t i = 0; i < p.ranked.size(); ++i)
                    std::printf("%s\"%s\": %.4f", i ? ", " : "", p.ranked[i].first.c_str(), p.ranked[i].second);
                std::printf("}}%s\n", f + 1 < files.size() ? "," : "");
                continue;
            }
            std::printf("%s\n  -> %s (%.1f%%)%s\n", files[f].c_str(), p.label.c_str(), 100 * p.confidence,
                        p.confidence < 0.6f ? "  low confidence: may be none of the known part types" : "");
            for (std::size_t i = 1; i < 3 && i < p.ranked.size(); ++i)
                std::printf("     %-8s %5.1f%%\n", p.ranked[i].first.c_str(), 100 * p.ranked[i].second);
        }
        if (json) std::printf("]\n");
        return rc;
    } catch (const std::exception& e) {
        std::cerr << "stlclassify: " << e.what() << '\n';
        return 1;
    }
}
