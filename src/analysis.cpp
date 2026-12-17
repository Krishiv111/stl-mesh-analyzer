#include "stl/analysis.hpp"

#include <algorithm>
#include <cmath>

namespace stl {

BoundingBox boundingBox(const Mesh& mesh) {
    BoundingBox box;
    for (const Vec3& v : mesh.vertices()) {
        if (box.empty) {
            box.min = box.max = v;
            box.empty = false;
            continue;
        }
        box.min = {std::min(box.min.x, v.x), std::min(box.min.y, v.y), std::min(box.min.z, v.z)};
        box.max = {std::max(box.max.x, v.x), std::max(box.max.y, v.y), std::max(box.max.z, v.z)};
    }
    return box;
}

double triangleArea(const Mesh& mesh, std::size_t tri) {
    auto [a, b, c] = mesh.corners(tri);
    return 0.5 * cross(b - a, c - a).length();
}

double surfaceArea(const Mesh& mesh) {
    double total = 0;
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) total += triangleArea(mesh, i);
    return total;
}

namespace {
// Work relative to the bounding-box center. The answer is the same in exact math,
// but a part sitting at (10000, 10000, 0) mm would otherwise lose digits to
// cancellation between huge positive and negative tetrahedra.
struct Tets {
    double volume = 0;
    Vec3 weightedCentroid;  // sum of vol_i * centroid_i, relative to origin
    Vec3 origin;
};

Tets accumulate(const Mesh& mesh) {
    Tets t;
    t.origin = boundingBox(mesh).center();
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
        auto [a, b, c] = mesh.corners(i);
        a = a - t.origin;
        b = b - t.origin;
        c = c - t.origin;
        double v = dot(a, cross(b, c)) / 6.0;
        t.volume += v;
        t.weightedCentroid += (a + b + c) * (v / 4.0);  // tet centroid = (0+a+b+c)/4
    }
    return t;
}
}  // namespace

double signedVolume(const Mesh& mesh) { return accumulate(mesh).volume; }

Vec3 centerOfMass(const Mesh& mesh) {
    if (mesh.empty()) return {};
    Tets t = accumulate(mesh);
    double scale = boundingBox(mesh).diagonal();
    if (std::abs(t.volume) > 1e-12 * scale * scale * scale)
        return t.origin + t.weightedCentroid / t.volume;

    // Not a solid: use the surface centroid instead.
    double area = 0;
    Vec3 sum;
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
        auto [a, b, c] = mesh.corners(i);
        double w = triangleArea(mesh, i);
        area += w;
        sum += (a + b + c) * (w / 3.0);
    }
    return area > 0 ? sum / area : boundingBox(mesh).center();
}

}  // namespace stl
