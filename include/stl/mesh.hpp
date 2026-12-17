#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "stl/vec3.hpp"

namespace stl {

// One triangle, as indices into Mesh::vertices(). Order = winding (CCW from outside).
struct Triangle {
    std::array<std::uint32_t, 3> v{};
};

// An indexed triangle mesh.
//
// STL files are "triangle soup": every facet repeats its three corner coordinates.
// Mesh welds identical coordinates into shared vertices as triangles are added,
// which is what makes edge/topology checks possible later.
class Mesh {
public:
    // Adds a triangle by its corner positions. storedNormal is the normal the file
    // claimed for this facet (may be zero; many exporters don't bother).
    void addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& storedNormal = {});

    // Adds a triangle by existing vertex indices (used by the shape generators).
    void addTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c);
    std::uint32_t addVertex(const Vec3& p);

    const std::vector<Vec3>& vertices() const { return vertices_; }
    const std::vector<Triangle>& triangles() const { return triangles_; }
    const std::vector<Vec3>& storedNormals() const { return storedNormals_; }

    std::size_t vertexCount() const { return vertices_.size(); }
    std::size_t triangleCount() const { return triangles_.size(); }
    bool empty() const { return triangles_.empty(); }

    std::array<Vec3, 3> corners(std::size_t tri) const;
    // Unit normal from the winding order (right-hand rule). Zero for degenerate triangles.
    Vec3 computedNormal(std::size_t tri) const;

    // Reverses the winding of one triangle (flips its normal).
    void flipTriangle(std::size_t tri);

    std::string name;

private:
    struct KeyHash {
        std::size_t operator()(const std::array<double, 3>& k) const;
    };

    std::vector<Vec3> vertices_;
    std::vector<Triangle> triangles_;
    std::vector<Vec3> storedNormals_;
    std::unordered_map<std::array<double, 3>, std::uint32_t, KeyHash> lookup_;
};

}  // namespace stl
