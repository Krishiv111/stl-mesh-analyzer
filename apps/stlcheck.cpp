// stlcheck: analyze an STL file and report geometry + mesh quality.
//
//   stlcheck part.stl            human-readable report
//   stlcheck part.stl --json     machine-readable (for scripts / CI)
//
// Exit code: 0 = mesh is clean, 2 = quality problems found, 1 = couldn't read file.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>

#include "stl/analysis.hpp"
#include "stl/quality.hpp"
#include "stl/stl_io.hpp"

using namespace stl;

namespace {

std::string jsonEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\', out += c;
        else if (static_cast<unsigned char>(c) < 0x20) out += ' ';
        else out += c;
    }
    return out;
}

std::string vecJson(const Vec3& v) {
    char buf[128];
    std::snprintf(buf, sizeof buf, "[%.9g, %.9g, %.9g]", v.x, v.y, v.z);
    return buf;
}

void printJson(const std::string& path, const Mesh& m, StlFormat fmt, const BoundingBox& box,
               double area, double volume, const Vec3& com, const QualityReport& q) {
    std::printf("{\n");
    std::printf("  \"file\": \"%s\",\n", jsonEscape(path).c_str());
    std::printf("  \"format\": \"%s\",\n", fmt == StlFormat::Binary ? "binary" : "ascii");
    std::printf("  \"name\": \"%s\",\n", jsonEscape(m.name).c_str());
    std::printf("  \"triangles\": %zu,\n  \"vertices\": %zu,\n  \"edges\": %zu,\n", q.triangles,
                q.vertices, q.edges);
    std::printf("  \"bounding_box\": {\"min\": %s, \"max\": %s, \"size\": %s},\n", vecJson(box.min).c_str(),
                vecJson(box.max).c_str(), vecJson(box.size()).c_str());
    std::printf("  \"surface_area\": %.9g,\n  \"volume\": %.9g,\n  \"center_of_mass\": %s,\n", area, volume,
                vecJson(com).c_str());
    std::printf("  \"quality\": {\n");
    std::printf("    \"ok\": %s,\n    \"watertight\": %s,\n    \"consistently_oriented\": %s,\n",
                q.ok() ? "true" : "false", q.watertight() ? "true" : "false",
                q.consistentlyOriented() ? "true" : "false");
    std::printf("    \"components\": %zu,\n    \"boundary_edges\": %zu,\n    \"non_manifold_edges\": %zu,\n",
                q.components, q.boundaryEdges, q.nonManifoldEdges);
    std::printf("    \"inconsistent_edges\": %zu,\n    \"flipped_triangles\": %zu,\n", q.inconsistentEdges,
                q.flippedTriangles);
    std::printf("    \"normal_mismatches\": %zu,\n    \"duplicate_triangles\": %zu,\n", q.normalMismatches,
                q.duplicateTriangles);
    std::printf("    \"degenerate_triangles\": %zu,\n    \"inside_out\": %s,\n", q.degenerateTriangles,
                q.insideOut ? "true" : "false");
    std::printf("    \"euler_characteristic\": %ld,\n    \"genus\": %ld\n", q.eulerCharacteristic, q.genus);
    std::printf("  }\n}\n");
}

void line(const char* label, std::size_t n, const char* what) {
    std::printf("  %s %-22s %zu%s%s\n", n ? "✗" : "✓", label, n, n ? "  ← " : "", n ? what : "");
}

void printHuman(const std::string& path, const Mesh& m, StlFormat fmt, const BoundingBox& box, double area,
                double volume, const Vec3& com, const QualityReport& q, double ms) {
    std::printf("%s  (%s STL%s%s, parsed in %.1f ms)\n\n", path.c_str(),
                fmt == StlFormat::Binary ? "binary" : "ASCII", m.name.empty() ? "" : ", \"",
                m.name.empty() ? "" : (m.name + "\"").c_str(), ms);
    std::printf("Mesh\n");
    std::printf("  triangles %zu   vertices %zu   edges %zu   parts %zu\n\n", q.triangles, q.vertices, q.edges,
                q.components);

    Vec3 s = box.size();
    std::printf("Geometry (file units, usually mm)\n");
    std::printf("  bounding box    %.4g x %.4g x %.4g\n", s.x, s.y, s.z);
    std::printf("    min %-28s max %s\n", vecJson(box.min).c_str(), vecJson(box.max).c_str());
    std::printf("  surface area    %.6g\n", area);
    if (q.watertight())
        std::printf("  volume          %.6g\n", volume);
    else
        std::printf("  volume          %.6g  (unreliable: mesh is not closed)\n", volume);
    std::printf("  center of mass  %s\n\n", vecJson(com).c_str());

    std::printf("Quality\n");
    line("open (boundary) edges", q.boundaryEdges, "holes: mesh is not watertight");
    line("non-manifold edges", q.nonManifoldEdges, "edges shared by 3+ triangles");
    line("flipped triangles", q.flippedTriangles, "winding disagrees with neighbours");
    line("normal mismatches", q.normalMismatches, "stored normal points the wrong way");
    line("duplicate triangles", q.duplicateTriangles, "same triangle appears twice");
    line("degenerate triangles", q.degenerateTriangles, "zero-area slivers");
    std::printf("  %s %-22s %s\n", q.insideOut ? "✗" : "✓", "inside-out", q.insideOut ? "yes  ← all normals point inward" : "no");
    if (q.genus >= 0)
        std::printf("  · topology               Euler χ = %ld, genus %ld (%s)\n", q.eulerCharacteristic, q.genus,
                    q.genus == 0 ? "sphere-like" : q.genus == 1 ? "one through-hole, like a torus" : "multiple through-holes");
    std::printf("\n%s\n", q.ok() ? "RESULT: clean, printable mesh" : "RESULT: problems found");
}

}  // namespace

int main(int argc, char** argv) {
    std::string path;
    bool json = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--json") json = true;
        else if (a == "-h" || a == "--help") path.clear(), i = argc;
        else path = a;
    }
    if (path.empty()) {
        std::cerr << "usage: stlcheck <file.stl> [--json]\n";
        return 1;
    }

    try {
        auto t0 = std::chrono::steady_clock::now();
        StlFormat fmt;
        Mesh mesh = readStl(path, &fmt);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

        BoundingBox box = boundingBox(mesh);
        double area = surfaceArea(mesh);
        double volume = signedVolume(mesh);
        Vec3 com = centerOfMass(mesh);
        // Round float noise (1e-16 instead of 0) for display.
        auto snap = [eps = 1e-12 * box.diagonal()](double& d) { if (std::abs(d) < eps) d = 0; };
        snap(com.x); snap(com.y); snap(com.z);
        QualityReport q = checkQuality(mesh);

        if (json) printJson(path, mesh, fmt, box, area, volume, com, q);
        else printHuman(path, mesh, fmt, box, area, volume, com, q, ms);
        return q.ok() ? 0 : 2;
    } catch (const std::exception& e) {
        std::cerr << "stlcheck: " << e.what() << '\n';
        return 1;
    }
}
