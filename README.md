# STL Mesh Analyzer

A C++17 toolkit that loads 3D CAD models (`.stl`) and checks whether they're sound:
geometry (area, volume, center of mass, bounding box), mesh-quality checks (holes,
flipped faces, duplicates, inside-out parts, topology), an OpenGL viewer that shows the
problems, and a small neural network, run through ONNX Runtime, that guesses the part type.

| Tool | What it does |
|---|---|
| `stlcheck` | geometry + quality report, JSON output, CI-friendly exit codes |
| `stlview` | 3D viewer with holes and flipped faces highlighted |
| `stlclassify` | part-type classifier (block, plate, rod, sphere, cone, ring, tube, bracket) |
| `stlgen`, `stldataset` | sample meshes, and training data for the classifier |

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

GoogleTest and GLFW are used if installed, otherwise CMake downloads them. The classifier
needs ONNX Runtime (`brew install onnxruntime`) and is skipped without it. On a Mac with an old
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

## Part classifier

```
$ ./build/stlclassify samples/torus.stl samples/cube_20mm.stl
samples/torus.stl
  -> ring (100.0%)
samples/cube_20mm.stl
  -> block (99.5%)
```

How it works:

```
random part generator ──► shapeFeatures() ──► CSV ──► scikit-learn MLP ──► part_classifier.onnx
        (C++)                  (C++)                      (Python)                │
                                                                                  ▼
any .stl file ─────────────► shapeFeatures() ───────────────────────────► ONNX Runtime (C++)
```

- **Features, not raw triangles.** Every mesh becomes 42 numbers that don't change when the part
  is moved, rotated or scaled: principal-axis (PCA) spread and extent ratios, compactness
  (`36πV²/A³`, 1 for a sphere), fill ratio, genus, the share of area facing each principal axis,
  and a 32-bin **D2 shape distribution** (a histogram of distances between random surface points,
  Osada et al. 2002).
- **One feature implementation.** Features are computed in C++ for both training and inference,
  so the two can't drift apart. The ONNX file stores the class names and feature version, and the
  C++ side refuses a model trained on a different version.
- **Training.** `stldataset` generates 600 random parts per class, with random proportions,
  tessellation and pose. `ml/train.py` trains StandardScaler + MLP(64, 32), checks the exported ONNX
  against scikit-learn, and writes [ml/metrics.txt](ml/metrics.txt).
- **Results.** 99.9% on 1,200 held-out parts from an unseen random seed, with one bracket mistaken
  for a cone. **Caveat:** those test parts come from the same generator as the training parts, so
  this measures whether the features work, not real-world accuracy. Real CAD parts have fillets,
  holes and features outside these 8 families, and the model always picks the closest family. Low
  confidence (<60%) is flagged as "may be none of these."

Retrain:

```bash
python3 -m venv ml/.venv && ml/.venv/bin/pip install -r ml/requirements.txt
./build/stldataset ml/data/train.csv --per-class 600 --seed 1
./build/stldataset ml/data/test.csv  --per-class 150 --seed 999
ml/.venv/bin/python ml/train.py
```

## Layout

| Path | What |
|---|---|
| `include/stl/mesh.hpp`, `src/mesh.cpp` | `Mesh`: indexed triangle mesh that welds duplicate vertices |
| `src/stl_io.cpp` | ASCII + binary STL reader/writer, format auto-detect |
| `src/analysis.cpp` | bounding box, surface area, signed volume, center of mass |
| `src/quality.cpp` | edge table, watertightness, orientation, topology |
| `src/shapes.cpp` | box, icosphere, torus, extrusion (ear-clipped caps), revolution (lathe) |
| `src/features.cpp` | rotation-invariant shape features (PCA via Jacobi, D2 histogram) |
| `src/parts.cpp` | random part generator for training data (random rotation via unit quaternion) |
| `src/classifier.cpp` | `PartClassifier`: ONNX Runtime inference |
| `ml/`, `models/` | training script, metrics, trained model (22 KiB) |
| `apps/` | `stlcheck`, `stlview`, `stlclassify`, `stlgen`, `stldataset` |
| `tests/` | GoogleTest suite |
| `.github/workflows/ci.yml` | builds + tests on Linux, macOS and Windows, then smoke-tests the CLI (classifier on macOS) |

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
- Train the classifier on real CAD data (e.g. the ABC or Thingi10K datasets) instead of synthetic parts
