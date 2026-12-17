#pragma once
#include "stl/mesh.hpp"

namespace stl {

// Closed, outward-wound test shapes. Used by the unit tests and by stlgen.
Mesh makeBox(const Vec3& min, const Vec3& max);
Mesh makeIcosphere(double radius, int subdivisions);
Mesh makeTorus(double majorRadius, double minorRadius, int ringSegments, int tubeSegments);

}  // namespace stl
