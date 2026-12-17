#include "stl/mesh.hpp"

#include <cstring>
#include <functional>
#include <stdexcept>
#include <utility>

namespace stl {

std::size_t Mesh::KeyHash::operator()(const std::array<double, 3>& k) const {
    std::size_t h = 0;
    for (double d : k) {
        std::uint64_t bits;
        std::memcpy(&bits, &d, sizeof bits);
        h ^= std::hash<std::uint64_t>{}(bits) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    }
    return h;
}

std::uint32_t Mesh::addVertex(const Vec3& p) {
    // "+ 0.0" turns -0.0 into +0.0 so the two weld together.
    std::array<double, 3> key{p.x + 0.0, p.y + 0.0, p.z + 0.0};
    auto it = lookup_.find(key);
    if (it != lookup_.end()) return it->second;
    auto idx = static_cast<std::uint32_t>(vertices_.size());
    vertices_.push_back({key[0], key[1], key[2]});
    lookup_.emplace(key, idx);
    return idx;
}

void Mesh::addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& storedNormal) {
    Triangle t;
    t.v = {addVertex(a), addVertex(b), addVertex(c)};
    triangles_.push_back(t);
    storedNormals_.push_back(storedNormal);
}

void Mesh::addTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    if (a >= vertices_.size() || b >= vertices_.size() || c >= vertices_.size())
        throw std::out_of_range("Mesh::addTriangle: vertex index out of range");
    Triangle t;
    t.v = {a, b, c};
    triangles_.push_back(t);
    storedNormals_.push_back({});
}

std::array<Vec3, 3> Mesh::corners(std::size_t tri) const {
    const Triangle& t = triangles_.at(tri);
    return {vertices_[t.v[0]], vertices_[t.v[1]], vertices_[t.v[2]]};
}

Vec3 Mesh::computedNormal(std::size_t tri) const {
    auto [a, b, c] = corners(tri);
    return cross(b - a, c - a).normalized();
}

void Mesh::flipTriangle(std::size_t tri) {
    Triangle& t = triangles_.at(tri);
    std::swap(t.v[1], t.v[2]);
    storedNormals_[tri] = storedNormals_[tri] * -1.0;
}

}  // namespace stl
