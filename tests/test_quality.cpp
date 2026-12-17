#include <gtest/gtest.h>

#include <cmath>

#include "stl/analysis.hpp"
#include "stl/quality.hpp"
#include "stl/shapes.hpp"

using namespace stl;

TEST(Quality, CleanCube) {
    QualityReport q = checkQuality(makeBox({0, 0, 0}, {1, 1, 1}));
    EXPECT_TRUE(q.ok());
    EXPECT_TRUE(q.watertight());
    EXPECT_EQ(q.edges, 18u);
    EXPECT_EQ(q.components, 1u);
    EXPECT_EQ(q.eulerCharacteristic, 2);
    EXPECT_EQ(q.genus, 0);
}

TEST(Quality, SphereAndTorusTopology) {
    QualityReport s = checkQuality(makeIcosphere(1, 3));
    EXPECT_TRUE(s.ok());
    EXPECT_EQ(s.genus, 0);

    QualityReport t = checkQuality(makeTorus(3, 1, 24, 12));
    EXPECT_TRUE(t.ok());
    EXPECT_EQ(t.eulerCharacteristic, 0);
    EXPECT_EQ(t.genus, 1);
}

TEST(Quality, HoleIsNotWatertight) {
    Mesh cube = makeBox({0, 0, 0}, {1, 1, 1});
    Mesh open;
    for (std::size_t i = 0; i < 10; ++i) {
        auto [a, b, c] = cube.corners(i);
        open.addTriangle(a, b, c);
    }
    QualityReport q = checkQuality(open);
    EXPECT_FALSE(q.watertight());
    EXPECT_EQ(q.boundaryEdges, 4u);  // the square rim of the missing face
    EXPECT_EQ(q.genus, -1);
    EXPECT_FALSE(q.ok());
}

TEST(Quality, FindsFlippedTriangles) {
    Mesh m = makeIcosphere(1, 2);
    m.flipTriangle(0);
    m.flipTriangle(100);
    m.flipTriangle(200);
    QualityReport q = checkQuality(m);
    EXPECT_TRUE(q.watertight());
    EXPECT_EQ(q.flippedTriangles, 3u);
    EXPECT_EQ(q.inconsistentEdges, 9u);  // 3 edges each, none adjacent
    EXPECT_FALSE(q.ok());
}

TEST(Quality, FlippedMajorityCountsMinority) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    for (std::size_t i = 0; i < 10; ++i) m.flipTriangle(i);
    // 10 of 12 flipped: flipping the other 2 is the cheaper fix.
    EXPECT_EQ(checkQuality(m).flippedTriangles, 2u);
}

TEST(Quality, InsideOut) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    for (std::size_t i = 0; i < m.triangleCount(); ++i) m.flipTriangle(i);
    QualityReport q = checkQuality(m);
    EXPECT_TRUE(q.consistentlyOriented());
    EXPECT_TRUE(q.insideOut);
    EXPECT_FALSE(q.ok());
}

TEST(Quality, DuplicateTriangle) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    auto [a, b, c] = m.corners(0);
    m.addTriangle(a, c, b);  // same triangle, opposite winding
    QualityReport q = checkQuality(m);
    EXPECT_EQ(q.duplicateTriangles, 1u);
    EXPECT_EQ(q.nonManifoldEdges, 3u);
}

TEST(Quality, DegenerateTriangle) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    m.addTriangle({0, 0, 0}, {0.5, 0, 0}, {1, 0, 0});  // collinear
    QualityReport q = checkQuality(m);
    EXPECT_EQ(q.degenerateTriangles, 1u);
    EXPECT_TRUE(q.watertight());  // degenerate faces are ignored for topology
}

TEST(Quality, StoredNormalMismatch) {
    Mesh m;
    Mesh cube = makeBox({0, 0, 0}, {1, 1, 1});
    for (std::size_t i = 0; i < cube.triangleCount(); ++i) {
        auto [a, b, c] = cube.corners(i);
        Vec3 n = cube.computedNormal(i);
        m.addTriangle(a, b, c, i < 4 ? n * -1.0 : n);
    }
    QualityReport q = checkQuality(m);
    EXPECT_EQ(q.normalMismatches, 4u);
    EXPECT_TRUE(q.watertight());
    EXPECT_TRUE(q.consistentlyOriented());
}

TEST(Quality, TwoSeparateParts) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    Mesh other = makeBox({5, 5, 5}, {6, 6, 6});
    for (std::size_t i = 0; i < other.triangleCount(); ++i) {
        auto [a, b, c] = other.corners(i);
        m.addTriangle(a, b, c);
    }
    QualityReport q = checkQuality(m);
    EXPECT_EQ(q.components, 2u);
    EXPECT_EQ(q.genus, 0);
    EXPECT_TRUE(q.ok());
}

TEST(Quality, DetailsPointAtTheProblems) {
    Mesh m = makeBox({0, 0, 0}, {1, 1, 1});
    for (std::size_t i = 0; i < 10; ++i) m.flipTriangle(i);
    QualityDetails d;
    checkQuality(m, &d);
    ASSERT_EQ(d.flippedTriangles.size(), 2u);
    EXPECT_EQ(d.flippedTriangles[0] + d.flippedTriangles[1], 10u + 11u);
    EXPECT_TRUE(d.boundaryEdges.empty());

    Mesh open;
    for (std::size_t i = 0; i < 10; ++i) {
        auto [a, b, c] = makeBox({0, 0, 0}, {1, 1, 1}).corners(i);
        open.addTriangle(a, b, c);
    }
    d = QualityDetails{};
    checkQuality(open, &d);
    EXPECT_EQ(d.boundaryEdges.size(), 4u);
}

TEST(Shapes, GeneratorsAreCleanSolids) {
    const double pi = std::acos(-1.0);
    struct Case {
        const char* name;
        Mesh mesh;
        double volume;
        long genus;
    };
    Case cases[] = {
        {"cylinder", makeCylinder(2, 5, 256), pi * 4 * 5, 0},
        {"cone", makeCone(3, 4, 256), pi * 9 * 4 / 3, 0},
        {"tube", makeTube(3, 2, 4, 256), pi * (9 - 4) * 4, 1},
        {"l_bracket", makeLBracket(10, 8, 2, 5), (10 * 2 + 2 * 6) * 5, 0},
    };
    for (auto& c : cases) {
        SCOPED_TRACE(c.name);
        QualityReport q = checkQuality(c.mesh);
        EXPECT_TRUE(q.ok());
        EXPECT_EQ(q.genus, c.genus);
        EXPECT_NEAR(signedVolume(c.mesh), c.volume, 0.002 * c.volume);
    }
}

TEST(Shapes, NonConvexExtrusionCap) {
    // A "U": the ear clipper has to skip the reflex corners.
    Mesh m = makeExtrusion({{0, 0}, {3, 0}, {3, 3}, {2, 3}, {2, 1}, {1, 1}, {1, 3}, {0, 3}}, 1);
    EXPECT_TRUE(checkQuality(m).ok());
    EXPECT_NEAR(signedVolume(m), 7, 1e-9);
}

TEST(Shapes, TransformedKeepsTopology) {
    Mesh m = transformed(makeTube(3, 2, 4, 32), [](const Vec3& v) { return Vec3{v.z, v.x * 2, v.y}; });
    QualityReport q = checkQuality(m);
    EXPECT_TRUE(q.ok());
    EXPECT_EQ(q.genus, 1);
}
