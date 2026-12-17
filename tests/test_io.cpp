#include <gtest/gtest.h>

#include "stl/shapes.hpp"
#include "stl/stl_io.hpp"

using namespace stl;

TEST(StlIo, BinaryRoundTrip) {
    Mesh cube = makeBox({0, 0, 0}, {1, 2, 3});
    StlFormat fmt;
    Mesh back = parseStl(serializeStl(cube, StlFormat::Binary), &fmt);
    EXPECT_EQ(fmt, StlFormat::Binary);
    EXPECT_EQ(back.triangleCount(), 12u);
    EXPECT_EQ(back.vertexCount(), 8u);  // shared corners got welded back together
    for (std::size_t i = 0; i < cube.triangleCount(); ++i) EXPECT_EQ(back.corners(i), cube.corners(i));
}

TEST(StlIo, AsciiRoundTrip) {
    Mesh cube = makeBox({-1, -1, -1}, {1, 1, 1});
    StlFormat fmt;
    Mesh back = parseStl(serializeStl(cube, StlFormat::Ascii), &fmt);
    EXPECT_EQ(fmt, StlFormat::Ascii);
    EXPECT_EQ(back.triangleCount(), 12u);
    EXPECT_EQ(back.vertexCount(), 8u);
    EXPECT_EQ(back.name, "box");
}

TEST(StlIo, BinaryHeaderStartingWithSolidIsStillBinary) {
    // Our writer deliberately puts "solid" at the start of the binary header,
    // which trips up naive parsers that only check the first five bytes.
    std::string bytes = serializeStl(makeBox({0, 0, 0}, {1, 1, 1}), StlFormat::Binary);
    ASSERT_EQ(bytes.compare(0, 5, "solid"), 0);
    StlFormat fmt;
    parseStl(bytes, &fmt);
    EXPECT_EQ(fmt, StlFormat::Binary);
}

TEST(StlIo, AsciiAndBinaryGiveSameVertices) {
    Mesh sphere = makeIcosphere(7.3, 2);
    Mesh a = parseStl(serializeStl(sphere, StlFormat::Ascii));
    Mesh b = parseStl(serializeStl(sphere, StlFormat::Binary));
    ASSERT_EQ(a.vertexCount(), b.vertexCount());
    for (std::size_t i = 0; i < a.vertexCount(); ++i) EXPECT_EQ(a.vertices()[i], b.vertices()[i]);
}

TEST(StlIo, KeepsStoredNormals) {
    const char* text =
        "solid t\n facet normal 0 0 -1\n  outer loop\n   vertex 0 0 0\n   vertex 1 0 0\n"
        "   vertex 0 1 0\n  endloop\n endfacet\nendsolid t\n";
    Mesh m = parseStl(text);
    ASSERT_EQ(m.triangleCount(), 1u);
    EXPECT_EQ(m.storedNormals()[0], Vec3(0, 0, -1));
    EXPECT_EQ(m.computedNormal(0), Vec3(0, 0, 1));
}

TEST(StlIo, MalformedAsciiThrows) {
    EXPECT_THROW(parseStl("solid x\n facet normal 0 0 1\n outer loop\n vertex 0 0 zero\n"), StlError);
    EXPECT_THROW(parseStl("solid x\n facet normal 0 0 1\n outer loop\n vertex 0 0 0\n"), StlError);
    EXPECT_THROW(parseStl("solid x\n banana\n"), StlError);
}

TEST(StlIo, TruncatedBinaryThrows) {
    std::string bytes = serializeStl(makeBox({0, 0, 0}, {1, 1, 1}), StlFormat::Binary);
    bytes.resize(bytes.size() - 10);
    bytes[0] = 'X';  // so it doesn't fall back to ASCII parsing
    EXPECT_THROW(parseStl(bytes), StlError);
}

TEST(StlIo, MissingFileThrows) { EXPECT_THROW(readStl("/no/such/file.stl"), StlError); }

TEST(StlIo, NegativeZeroWelds) {
    Mesh m;
    m.addTriangle({0, 0, 0}, {1, 0, 0}, {0, 1, 0});
    m.addTriangle({-0.0, 0, 0}, {0, 1, 0}, {0, 0, 1});
    EXPECT_EQ(m.vertexCount(), 4u);
}
