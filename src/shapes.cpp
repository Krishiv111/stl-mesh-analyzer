#include "stl/shapes.hpp"

#include <cmath>
#include <cstdint>
#include <map>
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
