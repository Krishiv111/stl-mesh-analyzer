#include <gtest/gtest.h>

#include <cmath>

#include "stl/features.hpp"
#include "stl/parts.hpp"
#include "stl/quality.hpp"
#include "stl/shapes.hpp"

using namespace stl;

namespace {
Vec3 rotate(const Vec3& v, double ax, double ay) {
    // rotate about x, then about y
    Vec3 r{v.x, v.y * std::cos(ax) - v.z * std::sin(ax), v.y * std::sin(ax) + v.z * std::cos(ax)};
    return {r.x * std::cos(ay) + r.z * std::sin(ay), r.y, -r.x * std::sin(ay) + r.z * std::cos(ay)};
}
}  // namespace

TEST(Features, FixedLengthAndNamed) {
    auto f = shapeFeatures(makeBox({0, 0, 0}, {1, 2, 3}));
    EXPECT_EQ(f.size(), featureNames().size());
    EXPECT_EQ(f.size(), 10u + kD2Bins);
}

TEST(Features, Deterministic) {
    Mesh m = makeTorus(5, 1, 48, 24);
    EXPECT_EQ(shapeFeatures(m), shapeFeatures(m));
}

TEST(Features, SphereValues) {
    auto f = shapeFeatures(makeIcosphere(3, 4));
    EXPECT_NEAR(f[0], 1.0, 0.05);   // equal spread along all axes
    EXPECT_NEAR(f[1], 1.0, 0.05);
    EXPECT_NEAR(f[4], 1.0, 0.02);   // compactness
    EXPECT_EQ(f[6], 0.0f);          // genus
}

TEST(Features, RotationTranslationScaleInvariant) {
    Mesh base = makeLBracket(40, 30, 5, 20);
    Mesh moved = transformed(base, [](const Vec3& v) { return rotate(v, 0.7, -1.9) * 3.5 + Vec3{100, -40, 7}; });
    auto a = shapeFeatures(base), b = shapeFeatures(moved);
    ASSERT_EQ(a.size(), b.size());
    // Random sampling picks different points after the transform, so allow a little noise.
    for (std::size_t i = 0; i < a.size(); ++i) EXPECT_NEAR(a[i], b[i], 0.02) << featureNames()[i];
}

TEST(Features, D2IsAHistogram) {
    auto f = shapeFeatures(makeCylinder(1, 6, 64));
    double sum = 0;
    for (int i = 0; i < kD2Bins; ++i) sum += f[10 + i];
    EXPECT_NEAR(sum, 1.0, 1e-4);
}

TEST(Features, TellsShapesApart) {
    auto plate = shapeFeatures(makeBox({0, 0, 0}, {50, 40, 2}));
    auto rod = shapeFeatures(makeCylinder(2, 60, 64));
    EXPECT_LT(plate[3], 0.1);           // thin: third extent tiny
    EXPECT_GT(plate[2], 0.7);           // ...but second one large
    EXPECT_LT(rod[2], 0.1);             // long: both small
    EXPECT_EQ(shapeFeatures(makeTube(5, 4, 10, 64))[6], 1.0f);  // a hole through it
}

TEST(Parts, EveryRandomPartIsAClosedSolid) {
    std::mt19937 rng(7);
    for (int c = 0; c < int(partClasses().size()); ++c)
        for (int i = 0; i < 5; ++i) {
            Mesh m = randomPart(c, rng);
            SCOPED_TRACE(partClasses()[c]);
            QualityReport q = checkQuality(m);
            EXPECT_TRUE(q.watertight());
            EXPECT_TRUE(q.consistentlyOriented());
            EXPECT_FALSE(q.insideOut);
            EXPECT_EQ(q.genus, partClasses()[c] == "ring" || partClasses()[c] == "tube" ? 1 : 0);
        }
}
