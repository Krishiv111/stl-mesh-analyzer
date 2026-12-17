#include "stl/quality.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "stl/analysis.hpp"

namespace stl {
namespace {

// An undirected edge key: the two vertex indices packed smaller-first.
std::uint64_t edgeKey(std::uint32_t a, std::uint32_t b) {
    if (a > b) std::swap(a, b);
    return (std::uint64_t(a) << 32) | b;
}

struct EdgeUse {
    std::uint32_t tri;
    bool forward;  // true if this triangle walks the edge low-index -> high-index
};

bool hasRepeatedIndex(const Triangle& t) {
    return t.v[0] == t.v[1] || t.v[1] == t.v[2] || t.v[0] == t.v[2];
}

}  // namespace

QualityReport checkQuality(const Mesh& mesh, QualityDetails* details) {
    QualityReport r;
    r.vertices = mesh.vertexCount();
    r.triangles = mesh.triangleCount();
    const auto& tris = mesh.triangles();
    if (tris.empty()) return r;

    // --- per-triangle checks ---
    double diag = boundingBox(mesh).diagonal();
    double areaEps = 1e-12 * diag * diag;
    std::vector<bool> degenerate(tris.size(), false);
    for (std::size_t i = 0; i < tris.size(); ++i) {
        if (hasRepeatedIndex(tris[i]) || triangleArea(mesh, i) <= areaEps) {
            degenerate[i] = true;
            ++r.degenerateTriangles;
            continue;
        }
        const Vec3& stored = mesh.storedNormals()[i];
        if (stored != Vec3{} && dot(stored, mesh.computedNormal(i)) < 0) ++r.normalMismatches;
    }

    // Duplicates: same vertex set, in any order or winding.
    {
        struct Hash {
            std::size_t operator()(const std::array<std::uint32_t, 3>& k) const {
                return (std::size_t(k[0]) * 73856093u) ^ (std::size_t(k[1]) * 19349663u) ^
                       (std::size_t(k[2]) * 83492791u);
            }
        };
        std::unordered_set<std::array<std::uint32_t, 3>, Hash> seen;
        for (const Triangle& t : tris) {
            auto k = t.v;
            std::sort(k.begin(), k.end());
            if (!seen.insert(k).second) ++r.duplicateTriangles;
        }
    }

    // --- edge table ---
    std::unordered_map<std::uint64_t, std::vector<EdgeUse>> edges;
    edges.reserve(tris.size() * 2);
    for (std::uint32_t i = 0; i < tris.size(); ++i) {
        if (degenerate[i]) continue;
        const auto& v = tris[i].v;
        for (int k = 0; k < 3; ++k) {
            std::uint32_t a = v[k], b = v[(k + 1) % 3];
            edges[edgeKey(a, b)].push_back({i, a < b});
        }
    }
    r.edges = edges.size();

    // Neighbours across each edge, plus a parity: "must g's flip state differ from f's?"
    // Two triangles sharing an edge are consistently wound iff they walk it in
    // opposite directions. If they walk it the same way, exactly one must be flipped.
    std::vector<std::vector<std::pair<std::uint32_t, bool>>> adj(tris.size());
    for (const auto& [key, uses] : edges) {
        std::pair<std::uint32_t, std::uint32_t> ends{std::uint32_t(key >> 32), std::uint32_t(key)};
        if (uses.size() == 1) {
            ++r.boundaryEdges;
            if (details) details->boundaryEdges.push_back(ends);
        } else if (uses.size() > 2) {
            ++r.nonManifoldEdges;
            if (details) details->nonManifoldEdges.push_back(ends);
        }
        if (uses.size() == 2 && uses[0].forward == uses[1].forward) ++r.inconsistentEdges;

        for (std::size_t i = 0; i < uses.size(); ++i)
            for (std::size_t j = i + 1; j < uses.size(); ++j) {
                bool mustDiffer = uses[i].forward == uses[j].forward;
                // Only manifold edges carry a usable orientation constraint.
                bool constrains = uses.size() == 2;
                adj[uses[i].tri].push_back({uses[j].tri, constrains && mustDiffer});
                adj[uses[j].tri].push_back({uses[i].tri, constrains && mustDiffer});
            }
    }

    // --- components + orientation via BFS ---
    // Seed each component as "not flipped", propagate flip states across edges,
    // then count the smaller side: that's the fewest triangles you'd have to flip.
    std::vector<int> flip(tris.size(), -1);
    for (std::uint32_t seed = 0; seed < tris.size(); ++seed) {
        if (degenerate[seed] || flip[seed] != -1) continue;
        ++r.components;
        std::size_t size = 0, flipped = 0;
        std::vector<std::uint32_t> members;
        std::queue<std::uint32_t> q;
        flip[seed] = 0;
        q.push(seed);
        while (!q.empty()) {
            auto f = q.front();
            q.pop();
            ++size;
            flipped += flip[f];
            if (details) members.push_back(f);
            for (auto [g, differ] : adj[f]) {
                if (flip[g] != -1) continue;
                flip[g] = flip[f] ^ int(differ);
                q.push(g);
            }
        }
        r.flippedTriangles += std::min(flipped, size - flipped);
        if (details) {
            int minority = flipped <= size - flipped ? 1 : 0;
            for (auto f : members)
                if (flip[f] == minority) details->flippedTriangles.push_back(f);
        }
    }

    // --- topology ---
    std::unordered_set<std::uint32_t> used;
    std::size_t faces = 0;
    for (std::size_t i = 0; i < tris.size(); ++i) {
        if (degenerate[i]) continue;
        ++faces;
        for (auto v : tris[i].v) used.insert(v);
    }
    r.eulerCharacteristic = long(used.size()) - long(r.edges) + long(faces);
    if (r.watertight() && r.duplicateTriangles == 0) {
        // For closed orientable surfaces: chi = 2*components - 2*genus.
        r.genus = (2 * long(r.components) - r.eulerCharacteristic) / 2;
    }

    if (r.watertight() && r.consistentlyOriented() && signedVolume(mesh) < 0) r.insideOut = true;
    return r;
}

}  // namespace stl
