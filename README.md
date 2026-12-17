# STL Mesh Analyzer

A C++17 command-line tool that loads 3D CAD models (`.stl`) and checks whether they're
sound: geometry (area, volume, center of mass, bounding box) plus mesh-quality
checks (holes, flipped faces, duplicates, inside-out parts, topology).

```
$ stlcheck samples/torus.stl
Mesh
  triangles 4096   vertices 2048   edges 6144   parts 1
Geometry (file units, usually mm)
  bounding box    52 x 52 x 12
  surface area    4725.06
  volume          14098.4
  center of mass  [0, 0, 0]
Quality
  ✓ open (boundary) edges  0
  ✓ flipped triangles      0
  ...
  · topology               Euler χ = 0, genus 1 (one through-hole, like a torus)
RESULT: clean, printable mesh
```

## Build

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

GoogleTest is used if installed, otherwise CMake downloads it. On a Mac with an old
Anaconda GoogleTest on the path, point at Homebrew's: `-DGTest_DIR=/opt/homebrew/lib/cmake/GTest`.

## Use

```bash
./build/stlgen samples                 # writes good + deliberately broken test meshes
./build/stlcheck samples/cube_20mm.stl
./build/stlcheck part.stl --json       # for scripts
```

Exit code: `0` clean, `2` quality problems, `1` unreadable file. That makes it usable as a
CI gate ("fail the build if a part isn't watertight").

## Viewer

```bash
./build/stlview samples/broken_open_box.stl
```

| Open box: hole outlined in red | Two flipped triangles | Clean torus |
|---|---|---|
| ![](docs/open_box.png) | ![](docs/flipped_faces.png) | ![](docs/torus.png) |

Drag to orbit, scroll to zoom. **W** toggles wireframe, **E** toggles highlights, **R** resets the view,
**S** saves `stlview.bmp`, and **Q** quits. `--snapshot out.bmp [--yaw 30 --pitch 20 --zoom 1.5 --wire]`
renders one frame to a file without opening a window, which is how the images above were made.

Colors: blue-grey is the front of a face. **Orange is the back of a face**, so flipped triangles, inside-out
parts and the inside of a mesh seen through a hole show up immediately. **Red** lines are open edges
(holes) and **magenta** lines are non-manifold edges.

It uses OpenGL 2.1 fixed-function (no shaders) plus GLFW, which CMake downloads if it isn't installed.
Turn it off with `-DSTL_BUILD_VIEWER=OFF`.

## Layout

| Path | What |
|---|---|
| `include/stl/mesh.hpp`, `src/mesh.cpp` | `Mesh`: indexed triangle mesh that welds duplicate vertices |
| `src/stl_io.cpp` | ASCII + binary STL reader/writer, format auto-detect |
| `src/analysis.cpp` | bounding box, surface area, signed volume, center of mass |
| `src/quality.cpp` | edge table, watertightness, orientation, topology |
| `src/shapes.cpp` | box / icosphere / torus generators (for tests + samples) |
| `apps/` | `stlcheck` and `stlgen` command-line tools, `stlview` viewer |
| `tests/` | GoogleTest suite |
| `.github/workflows/ci.yml` | builds + tests on Linux, macOS and Windows, then smoke-tests the CLI |

## Talking points

- **Triangle soup → indexed mesh.** STL repeats each corner in every facet. The loader
  welds identical coordinates (hash map on the bits, with `-0.0` normalized to `+0.0`),
  which is what makes edge-based checks possible at all.
- **Binary vs ASCII detection.** Many binary files start their header with `"solid"`, so
  checking that keyword is a classic bug. Binary size is exactly `84 + 50·n`, so check that first.
  ASCII values are parsed as `float` so both formats weld identically (there's a test for it).
- **Signed-tetrahedron volume.** Each triangle plus the origin forms a tetrahedron with signed volume
  `a·(b×c)/6`. Summed over a closed surface, the parts outside cancel (divergence theorem).
  The same tets give the center of mass. Computing relative to the bounding-box
  center avoids cancellation error on parts far from the origin (tested at 10⁶).
- **Edge table.** Each undirected edge maps to the triangles that use it:
  1 user = hole (boundary edge), 3+ = non-manifold, 2 users walking it the *same* direction = inconsistent winding.
- **Flipped faces as graph 2-coloring.** BFS across shared edges propagates a "flipped
  relative to the seed" bit. Per connected part, the smaller side is the fewest faces to flip.
- **Seeing the back of a face.** The viewer uses two-sided lighting with a different
  material for back faces, so you can see winding errors with no extra work. Back faces are drawn
  in a separate pass, pushed slightly deeper, so they never bleed through at silhouette edges.
- **Topology for free.** Euler characteristic `χ = V − E + F`. For a closed surface,
  `genus = (2·parts − χ)/2`: cube 0, torus 1.

## Next ideas

- `--fix`: re-orient flipped faces, drop duplicates/degenerates, write a repaired STL
- Classify part type with a small ONNX model (ONNX Runtime C++ API)
