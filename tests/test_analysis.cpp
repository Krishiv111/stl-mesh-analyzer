#include <gtest/gtest.h>

#include <cmath>

#include "stl/analysis.hpp"
#include "stl/shapes.hpp"

using namespace stl;

namespace {
const double kPi = std::acos(-1.0);
void expectNear(const Vec3& a, const Vec3& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}
}  // namespace

TEST(Analysis, UnitCube) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    EXPECT_DOUBLE_EQ(surfaceArea(m), 6.0);
    EXPECT_NEAR(signedVolume(m), 1.0, 1e-12);
    expectNear(centerOfMass(m), {0.5, 0.5, 0.5}, 1e-12);
    BoundingBox b = boundingBox(m);
    EXPECT_EQ(b.min, Vec3(0, 0, 0));
    EXPECT_EQ(b.max, Vec3(1, 1, 1));
}

TEST(Analysis, RectangularBox) {
    Mesh m = makeBox({1, 2, 3}, {3, 5, 7});  // 2 x 3 x 4
    EXPECT_NEAR(surfaceArea(m), 2 * (6 + 8 + 12), 1e-9);
    EXPECT_NEAR(signedVolume(m), 24, 1e-9);
    expectNear(centerOfMass(m), {2, 3.5, 5}, 1e-9);
}

TEST(Analysis, FarFromOriginStaysAccurate) {
    Mesh m = makeBox({1e6, 1e6, 1e6}, {1e6 + 1, 1e6 + 1, 1e6 + 1});
    EXPECT_NEAR(signedVolume(m), 1.0, 1e-6);
    expectNear(centerOfMass(m), {1e6 + 0.5, 1e6 + 0.5, 1e6 + 0.5}, 1e-6);
}

TEST(Analysis, SphereApproachesFormulas) {
    const double r = 10;
    Mesh m = makeIcosphere(r, 5);
    EXPECT_NEAR(signedVolume(m), 4.0 / 3.0 * kPi * r * r * r, 0.005 * 4.0 / 3.0 * kPi * r * r * r);
    EXPECT_NEAR(surfaceArea(m), 4 * kPi * r * r, 0.005 * 4 * kPi * r * r);
    expectNear(centerOfMass(m), {0, 0, 0}, 1e-9);
}

TEST(Analysis, TorusVolume) {
    const double R = 20, r = 5;
    Mesh m = makeTorus(R, r, 256, 128);
    double exact = 2 * kPi * kPi * R * r * r;
    EXPECT_NEAR(signedVolume(m), exact, 0.005 * exact);
}

TEST(Analysis, InsideOutGivesNegativeVolume) {
    Mesh m = makeBox({0, 0, 0}, {2, 2, 2});
    for (std::size_t i = 0; i < m.triangleCount(); ++i) m.flipTriangle(i);
    EXPECT_NEAR(signedVolume(m), -8, 1e-9);
    expectNear(centerOfMass(m), {1, 1, 1}, 1e-9);  // sign cancels out
}

TEST(Analysis, OpenSheetUsesSurfaceCentroid) {
    Mesh m;
    m.addTriangle({0, 0, 0}, {2, 0, 0}, {2, 2, 0});
    m.addTriangle({0, 0, 0}, {2, 2, 0}, {0, 2, 0});
    EXPECT_NEAR(signedVolume(m), 0, 1e-12);
    expectNear(centerOfMass(m), {1, 1, 0}, 1e-12);
}

TEST(Analysis, EmptyMesh) {
    Mesh m;
    EXPECT_TRUE(boundingBox(m).empty);
    EXPECT_EQ(surfaceArea(m), 0);
    EXPECT_EQ(signedVolume(m), 0);
}
