#include <gtest/gtest.h>

#include <random>

#include "stl/classifier.hpp"
#include "stl/parts.hpp"
#include "stl/shapes.hpp"

using namespace stl;

TEST(Classifier, LabelsMatchPartClasses) {
    PartClassifier clf;
    EXPECT_EQ(clf.labels(), partClasses());
}

TEST(Classifier, RecognisesFreshRandomParts) {
    PartClassifier clf;
    std::mt19937 rng(4242);  // a seed the model never trained on
    int correct = 0, total = 0;
    for (int c = 0; c < int(partClasses().size()); ++c) {
        int classCorrect = 0;
        for (int i = 0; i < 10; ++i) {
            auto p = clf.classify(randomPart(c, rng));
            classCorrect += p.label == partClasses()[c];
        }
        EXPECT_GE(classCorrect, 8) << partClasses()[c];
        correct += classCorrect;
        total += 10;
    }
    EXPECT_GE(double(correct) / total, 0.95);
}

TEST(Classifier, HandMadeShapes) {
    PartClassifier clf;
    EXPECT_EQ(clf.classify(makeTorus(30, 8, 64, 24)).label, "ring");
    EXPECT_EQ(clf.classify(makeBox({0, 0, 0}, {120, 80, 4})).label, "plate");
    EXPECT_EQ(clf.classify(makeIcosphere(12, 3)).label, "sphere");
    EXPECT_EQ(clf.classify(makeTube(10, 8, 60, 48)).label, "tube");
}

TEST(Classifier, ProbabilitiesSumToOne) {
    PartClassifier clf;
    auto p = clf.classify(makeCone(10, 25, 48));
    double sum = 0;
    for (auto& [name, prob] : p.ranked) sum += prob;
    EXPECT_NEAR(sum, 1.0, 1e-4);
    EXPECT_EQ(p.label, p.ranked.front().first);
}

TEST(Classifier, BadModelPathThrows) { EXPECT_THROW(PartClassifier("/no/such/model.onnx"), std::runtime_error); }
