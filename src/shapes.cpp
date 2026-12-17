#include "stl/shapes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace stl {

Mesh makeBox(const Vec3& lo, const Vec3& hi) {
    Mesh m;
    m.name = "box";
    std::uint32_t idx[8];
    for (int i = 0; i < 8; ++i)  // bit 0 = x, bit 1 = y, bit 2 = z
        idx[i] = m.addVertex({(i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z});
    // Each quad is counter-clockwise when seen from outside.
    const int quads[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4},
                             {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& q : quads) {
        m.addTriangle(idx[q[0]], idx[q[1]], idx[q[2]]);
        m.addTriangle(idx[q[0]], idx[q[2]], idx[q[3]]);
    }
    return m;
}

Mesh makeIcosphere(double radius, int subdivisions) {
    const double t = (1.0 + std::sqrt(5.0)) / 2.0;
    std::vector<Vec3> verts = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0},
                               {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t},
                               {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    for (auto& v : verts) v = v.normalized();
    std::vector<std::array<std::uint32_t, 3>> faces = {
        {0, 11, 5}, {0, 5, 1},  {0, 1, 7},   {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
        {11, 10, 2}, {10, 7, 6}, {7, 1, 8},  {3, 9, 4},  {3, 4, 2},   {3, 2, 6}, {3, 6, 8},
        {3, 8, 9},  {4, 9, 5},  {2, 4, 11}, {6, 2, 10}, {8, 6, 7},   {9, 8, 1}};

    for (int s = 0; s < subdivisions; ++s) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> midpoint;
        auto mid = [&](std::uint32_t a, std::uint32_t b) {
            auto key = std::minmax(a, b);
            auto it = midpoint.find(key);
            if (it != midpoint.end()) return it->second;
            verts.push_back(((verts[a] + verts[b]) * 0.5).normalized());
            auto i = static_cast<std::uint32_t>(verts.size() - 1);
            midpoint[key] = i;
            return i;
        };
        std::vector<std::array<std::uint32_t, 3>> next;
        for (auto [a, b, c] : faces) {
            auto ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            next.push_back({a, ab, ca});
            next.push_back({b, bc, ab});
            next.push_back({c, ca, bc});
            next.push_back({ab, bc, ca});
        }
        faces = std::move(next);
    }

    Mesh m;
    m.name = "icosphere";
    std::vector<std::uint32_t> idx;
    for (const auto& v : verts) idx.push_back(m.addVertex(v * radius));
    for (auto [a, b, c] : faces) m.addTriangle(idx[a], idx[b], idx[c]);
    return m;
}

Mesh makeTorus(double R, double r, int nu, int nv) {
    Mesh m;
    m.name = "torus";
    const double pi = std::acos(-1.0);
    std::vector<std::uint32_t> idx(std::size_t(nu) * nv);
    for (int i = 0; i < nu; ++i)
        for (int j = 0; j < nv; ++j) {
            double u = 2 * pi * i / nu, v = 2 * pi * j / nv;
            idx[i * nv + j] = m.addVertex(
                {(R + r * std::cos(v)) * std::cos(u), (R + r * std::cos(v)) * std::sin(u), r * std::sin(v)});
        }
    auto at = [&](int i, int j) { return idx[(i % nu) * nv + (j % nv)]; };
    for (int i = 0; i < nu; ++i)
        for (int j = 0; j < nv; ++j) {
            // d/du x d/dv points outward, so (u, then v) order is CCW from outside.
            m.addTriangle(at(i, j), at(i + 1, j), at(i + 1, j + 1));
            m.addTriangle(at(i, j), at(i + 1, j + 1), at(i, j + 1));
        }
    return m;
}

}  // namespace stl

namespace stl {

namespace {

double cross2(const Point2& o, const Point2& a, const Point2& b) {
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

bool insideTriangle(const Point2& p, const Point2& a, const Point2& b, const Point2& c) {
    return cross2(a, b, p) >= 0 && cross2(b, c, p) >= 0 && cross2(c, a, p) >= 0;
}

// Ear clipping: repeatedly cut off a convex corner whose triangle contains no
// other polygon vertex. O(n^3) worst case, which is fine for cap polygons.
std::vector<std::array<std::size_t, 3>> triangulate(const std::vector<Point2>& poly) {
    std::vector<std::size_t> idx(poly.size());
    for (std::size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::vector<std::array<std::size_t, 3>> out;
    while (idx.size() > 3) {
        bool clipped = false;
        for (std::size_t i = 0; i < idx.size(); ++i) {
            std::size_t a = idx[(i + idx.size() - 1) % idx.size()], b = idx[i], c = idx[(i + 1) % idx.size()];
            if (cross2(poly[a], poly[b], poly[c]) <= 0) continue;  // reflex corner
            bool empty = true;
            for (std::size_t j : idx)
                if (j != a && j != b && j != c && insideTriangle(poly[j], poly[a], poly[b], poly[c])) {
                    empty = false;
                    break;
                }
            if (!empty) continue;
            out.push_back({a, b, c});
            idx.erase(idx.begin() + static_cast<std::ptrdiff_t>(i));
            clipped = true;
            break;
        }
        if (!clipped) throw std::invalid_argument("triangulate: polygon is not simple and counter-clockwise");
    }
    out.push_back({idx[0], idx[1], idx[2]});
    return out;
}

}  // namespace

Mesh makeExtrusion(const std::vector<Point2>& poly, double h) {
    Mesh m;
    m.name = "extrusion";
    std::vector<std::uint32_t> bottom, top;
    for (const Point2& p : poly) {
        bottom.push_back(m.addVertex({p.x, p.y, 0}));
        top.push_back(m.addVertex({p.x, p.y, h}));
    }
    for (auto [a, b, c] : triangulate(poly)) {
        m.addTriangle(top[a], top[b], top[c]);           // faces +z
        m.addTriangle(bottom[a], bottom[c], bottom[b]);  // faces -z
    }
    for (std::size_t i = 0; i < poly.size(); ++i) {
        std::size_t j = (i + 1) % poly.size();
        // For a CCW polygon the outside is on the right of each edge.
        m.addTriangle(bottom[i], bottom[j], top[j]);
        m.addTriangle(bottom[i], top[j], top[i]);
    }
    return m;
}

Mesh makeRevolution(const std::vector<Point2>& profile, int segments) {
    Mesh m;
    m.name = "revolution";
    const double pi = std::acos(-1.0);
    auto at = [&](const Point2& p, int k) {
        if (p.x == 0) return m.addVertex({0, 0, p.y});  // pole: one shared vertex
        double t = 2 * pi * (k % segments) / segments;
        return m.addVertex({p.x * std::cos(t), p.x * std::sin(t), p.y});
    };
    for (std::size_t i = 0; i < profile.size(); ++i) {
        const Point2& a = profile[i];
        const Point2& b = profile[(i + 1) % profile.size()];
        if (a.x == 0 && b.x == 0) continue;  // segment along the axis sweeps nothing
        for (int k = 0; k < segments; ++k) {
            // Normal = (sweep direction) x (profile direction): outward for a CCW profile.
            auto a0 = at(a, k), a1 = at(a, k + 1), b0 = at(b, k), b1 = at(b, k + 1);
            if (a.x != 0) m.addTriangle(a0, a1, b1);
            if (b.x != 0) m.addTriangle(a0, b1, b0);
        }
    }
    return m;
}

Mesh makeCylinder(double r, double h, int segments) {
    Mesh m = makeRevolution({{0, 0}, {r, 0}, {r, h}, {0, h}}, segments);
    m.name = "cylinder";
    return m;
}

Mesh makeCone(double r, double h, int segments) {
    Mesh m = makeRevolution({{0, 0}, {r, 0}, {0, h}}, segments);
    m.name = "cone";
    return m;
}

Mesh makeTube(double ro, double ri, double h, int segments) {
    Mesh m = makeRevolution({{ri, 0}, {ro, 0}, {ro, h}, {ri, h}}, segments);
    m.name = "tube";
    return m;
}

Mesh makeLBracket(double w, double h, double t, double depth) {
    Mesh m = makeExtrusion({{0, 0}, {w, 0}, {w, t}, {t, t}, {t, h}, {0, h}}, depth);
    m.name = "l_bracket";
    return m;
}

Mesh transformed(const Mesh& mesh, const std::function<Vec3(const Vec3&)>& f) {
    Mesh out;
    out.name = mesh.name;
    for (const Vec3& v : mesh.vertices()) out.addVertex(f(v));
    for (const Triangle& t : mesh.triangles()) out.addTriangle(t.v[0], t.v[1], t.v[2]);
    return out;
}

}  // namespace stl
