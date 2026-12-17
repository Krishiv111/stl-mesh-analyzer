// stlgen: write a set of sample STL files, good and deliberately broken,
// so stlcheck has something to chew on without downloading anything.
#include <filesystem>
#include <iostream>

#include "stl/shapes.hpp"
#include "stl/stl_io.hpp"

using namespace stl;

int main(int argc, char** argv) {
    std::filesystem::path dir = argc > 1 ? argv[1] : "samples";
    std::filesystem::create_directories(dir);
    auto save = [&](const Mesh& m, const char* file, StlFormat f = StlFormat::Binary) {
        writeStl(m, (dir / file).string(), f);
        std::cout << "wrote " << (dir / file).string() << "  (" << m.triangleCount() << " triangles)\n";
    };

    Mesh cube = makeBox({0, 0, 0}, {20, 20, 20});
    save(cube, "cube_20mm.stl");
    save(cube, "cube_20mm_ascii.stl", StlFormat::Ascii);
    save(makeIcosphere(10, 4), "sphere_r10.stl");
    save(makeTorus(20, 6, 64, 32), "torus.stl");

    // Broken ones.
    {
        // Rebuild the cube without its last face (2 triangles) -> a hole.
        Mesh open;
        open.name = "open_box";
        for (std::size_t i = 0; i + 2 < cube.triangleCount(); ++i) {
            auto [a, b, c] = cube.corners(i);
            open.addTriangle(a, b, c);
        }
        save(open, "broken_open_box.stl");
    }
    {
        Mesh m = makeBox({0, 0, 0}, {20, 20, 20});
        m.flipTriangle(0);
        m.flipTriangle(5);
        save(m, "broken_flipped_faces.stl");
    }
    {
        Mesh m = makeIcosphere(10, 2);
        for (std::size_t i = 0; i < m.triangleCount(); ++i) m.flipTriangle(i);
        save(m, "broken_inside_out_sphere.stl");
    }
    {
        Mesh m = makeBox({0, 0, 0}, {20, 20, 20});
        auto [a, b, c] = m.corners(3);
        m.addTriangle(a, b, c);
        save(m, "broken_duplicate_face.stl");
    }
    {
        // Correct geometry, but the file's stored normals all point inward.
        Mesh src = makeBox({0, 0, 0}, {20, 20, 20}), m;
        m.name = "lying_normals";
        for (std::size_t i = 0; i < src.triangleCount(); ++i) {
            auto [a, b, c] = src.corners(i);
            m.addTriangle(a, b, c, src.computedNormal(i) * -1.0);
        }
        save(m, "broken_lying_normals.stl", StlFormat::Ascii);
    }
    return 0;
}
