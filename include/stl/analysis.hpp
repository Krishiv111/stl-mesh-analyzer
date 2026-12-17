#pragma once
#include "stl/mesh.hpp"

namespace stl {

struct BoundingBox {
    Vec3 min, max;
    bool empty = true;

    Vec3 size() const { return empty ? Vec3{} : max - min; }
    Vec3 center() const { return empty ? Vec3{} : (min + max) * 0.5; }
    double diagonal() const { return size().length(); }
};

BoundingBox boundingBox(const Mesh& mesh);

double triangleArea(const Mesh& mesh, std::size_t tri);
double surfaceArea(const Mesh& mesh);

// Signed volume via the divergence theorem: each triangle plus the origin forms a
// tetrahedron with signed volume a·(b×c)/6. Outside the solid the tets cancel,
// inside they add up. Positive for a closed, outward-wound mesh; negative if the
// mesh is inside-out; meaningless if the mesh has holes.
double signedVolume(const Mesh& mesh);

// Center of mass of the solid (uniform density), from the same tetrahedra:
// a volume-weighted average of each tet's centroid. If the volume is ~0 (an open
// sheet, say) this falls back to the area-weighted centroid of the surface.
Vec3 centerOfMass(const Mesh& mesh);

}  // namespace stl
