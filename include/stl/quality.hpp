#pragma once
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "stl/mesh.hpp"

namespace stl {

struct QualityReport {
    std::size_t vertices = 0;
    std::size_t edges = 0;
    std::size_t triangles = 0;
    std::size_t components = 0;          // connected pieces (sharing an edge)

    std::size_t degenerateTriangles = 0; // zero area (repeated or collinear corners)
    std::size_t duplicateTriangles = 0;  // extra copies of the same 3 vertices
    std::size_t boundaryEdges = 0;       // used by exactly 1 triangle -> a hole
    std::size_t nonManifoldEdges = 0;    // used by 3+ triangles
    std::size_t inconsistentEdges = 0;   // 2 triangles walk it the same direction
    std::size_t flippedTriangles = 0;    // fewest flips that make winding consistent
    std::size_t normalMismatches = 0;    // file's stored normal points against the winding
    bool insideOut = false;              // closed and consistent, but negative volume

    long eulerCharacteristic = 0;        // V - E + F
    long genus = -1;                     // holes-through (torus = 1); -1 if not closed

    bool watertight() const { return boundaryEdges == 0 && nonManifoldEdges == 0 && triangles > 0; }
    bool consistentlyOriented() const { return inconsistentEdges == 0 && flippedTriangles == 0; }
    bool ok() const {
        return watertight() && consistentlyOriented() && !insideOut && degenerateTriangles == 0 &&
               duplicateTriangles == 0 && normalMismatches == 0;
    }
};

// Where the problems are, for tools that want to show them (e.g. the viewer).
struct QualityDetails {
    std::vector<std::pair<std::uint32_t, std::uint32_t>> boundaryEdges;     // vertex index pairs
    std::vector<std::pair<std::uint32_t, std::uint32_t>> nonManifoldEdges;
    std::vector<std::uint32_t> flippedTriangles;  // the minority side of each part
};

QualityReport checkQuality(const Mesh& mesh, QualityDetails* details = nullptr);

}  // namespace stl
