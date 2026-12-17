#pragma once
#include <functional>
#include <vector>

#include "stl/mesh.hpp"

namespace stl {

// Closed, outward-wound test shapes. Used by the unit tests and by stlgen.
Mesh makeBox(const Vec3& min, const Vec3& max);
Mesh makeIcosphere(double radius, int subdivisions);
Mesh makeTorus(double majorRadius, double minorRadius, int ringSegments, int tubeSegments);

struct Point2 {
    double x = 0, y = 0;
};

// Extrudes a simple polygon (counter-clockwise, no holes, not necessarily convex)
// from z = 0 to z = height. Caps are triangulated by ear clipping.
Mesh makeExtrusion(const std::vector<Point2>& polygon, double height);

// Revolves a closed profile around the z axis, like a lathe. Profile points are
// (r, z) with r >= 0, counter-clockwise in that plane; points with r == 0 sit on
// the axis and become single poles, so the result stays watertight.
Mesh makeRevolution(const std::vector<Point2>& profile, int segments);

Mesh makeCylinder(double radius, double height, int segments);
Mesh makeCone(double radius, double height, int segments);
Mesh makeTube(double outerRadius, double innerRadius, double height, int segments);
Mesh makeLBracket(double width, double height, double thickness, double depth);

// A copy of the mesh with every vertex passed through f (rotate, scale, move...).
Mesh transformed(const Mesh& mesh, const std::function<Vec3(const Vec3&)>& f);

}  // namespace stl
