#include "stl/classifier.hpp"

#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <array>
#include <sstream>
#include <stdexcept>

#include "stl/features.hpp"

namespace stl {

struct PartClassifier::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "stl-classifier"};
    Ort::Session session{nullptr};
    std::vector<std::string> labels;
    std::string inputName;
    std::vector<std::string> outputNames;
    std::size_t featureCount = 0;
};

namespace {

std::string metadata(Ort::Session& s, const char* key) {
    Ort::AllocatorWithDefaultOptions alloc;
    Ort::ModelMetadata md = s.GetModelMetadata();
    Ort::AllocatedStringPtr value = md.LookupCustomMetadataMapAllocated(key, alloc);
    return value ? std::string(value.get()) : std::string();
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, sep)) out.push_back(item);
    return out;
}

}  // namespace

std::string PartClassifier::defaultModelPath() { return STL_DEFAULT_MODEL; }

PartClassifier::PartClassifier(const std::string& modelPath) : impl_(std::make_unique<Impl>()) {
    Ort::SessionOptions opts;
    opts.SetIntraOpNumThreads(1);  // a 22 KiB MLP: threads cost more than they save
    try {
#ifdef _WIN32
        std::wstring wpath(modelPath.begin(), modelPath.end());
        impl_->session = Ort::Session(impl_->env, wpath.c_str(), opts);
#else
        impl_->session = Ort::Session(impl_->env, modelPath.c_str(), opts);
#endif
    } catch (const Ort::Exception& e) {
        throw std::runtime_error("cannot load model '" + modelPath + "': " + e.what());
    }

    Ort::Session& s = impl_->session;
    impl_->labels = split(metadata(s, "labels"), ',');
    if (impl_->labels.empty()) throw std::runtime_error("model has no 'labels' metadata");
    std::string version = metadata(s, "feature_version");
    if (version != std::to_string(kFeatureVersion))
        throw std::runtime_error("model was trained on feature version " + version + ", this build computes " +
                                 std::to_string(kFeatureVersion) + " (retrain with ml/train.py)");
    impl_->featureCount = std::stoul(metadata(s, "feature_count"));
    if (impl_->featureCount != featureNames().size())
        throw std::runtime_error("model expects " + std::to_string(impl_->featureCount) + " features");

    Ort::AllocatorWithDefaultOptions alloc;
    impl_->inputName = s.GetInputNameAllocated(0, alloc).get();
    for (std::size_t i = 0; i < s.GetOutputCount(); ++i)
        impl_->outputNames.push_back(s.GetOutputNameAllocated(i, alloc).get());
    if (impl_->outputNames.size() != 2) throw std::runtime_error("expected outputs (label, probabilities)");
}

PartClassifier::~PartClassifier() = default;
PartClassifier::PartClassifier(PartClassifier&&) noexcept = default;
PartClassifier& PartClassifier::operator=(PartClassifier&&) noexcept = default;

const std::vector<std::string>& PartClassifier::labels() const { return impl_->labels; }

PartClassifier::Prediction PartClassifier::classify(const Mesh& mesh) const {
    return classifyFeatures(shapeFeatures(mesh));
}

PartClassifier::Prediction PartClassifier::classifyFeatures(const std::vector<float>& features) const {
    if (features.size() != impl_->featureCount) throw std::invalid_argument("wrong number of features");
    std::vector<float> input = features;  // CreateTensor wants a mutable buffer
    std::array<std::int64_t, 2> shape{1, std::int64_t(input.size())};
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value tensor = Ort::Value::CreateTensor<float>(mem, input.data(), input.size(), shape.data(), shape.size());

    const char* inNames[] = {impl_->inputName.c_str()};
    const char* outNames[] = {impl_->outputNames[0].c_str(), impl_->outputNames[1].c_str()};
    auto outputs = impl_->session.Run(Ort::RunOptions{nullptr}, inNames, &tensor, 1, outNames, 2);
    const float* probs = outputs[1].GetTensorData<float>();

    Prediction p;
    for (std::size_t i = 0; i < impl_->labels.size(); ++i) p.ranked.push_back({impl_->labels[i], probs[i]});
    std::sort(p.ranked.begin(), p.ranked.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    p.label = p.ranked[0].first;
    p.confidence = p.ranked[0].second;
    return p;
}

}  // namespace stl
