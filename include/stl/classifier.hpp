#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "stl/mesh.hpp"

namespace stl {

// Runs the trained part-family model (models/part_classifier.onnx) through
// ONNX Runtime. ONNX Runtime headers stay out of this header (pimpl), so code
// using the classifier doesn't need them to compile.
class PartClassifier {
public:
    struct Prediction {
        std::string label;
        float confidence = 0;
        std::vector<std::pair<std::string, float>> ranked;  // all classes, most likely first
    };

    // Throws std::runtime_error if the model can't be loaded or was trained
    // on a different feature version than this build computes.
    explicit PartClassifier(const std::string& modelPath = defaultModelPath());
    ~PartClassifier();
    PartClassifier(PartClassifier&&) noexcept;
    PartClassifier& operator=(PartClassifier&&) noexcept;

    Prediction classify(const Mesh& mesh) const;
    Prediction classifyFeatures(const std::vector<float>& features) const;
    const std::vector<std::string>& labels() const;

    // The model in the source tree, baked in at build time.
    static std::string defaultModelPath();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace stl
