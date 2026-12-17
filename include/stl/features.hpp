#pragma once
#include <string>
#include <vector>

#include "stl/mesh.hpp"

namespace stl {

// A fixed-length, rotation-, translation- and scale-invariant description of a
// mesh's shape, used as input to the part classifier. Bump kFeatureVersion if
// anything here changes: a trained model is only valid for one version.
constexpr int kFeatureVersion = 1;
constexpr int kD2Bins = 32;

// Feature layout (see featureNames()):
//   pca_ratio_2, pca_ratio_3     spread along 2nd/3rd principal axis vs the 1st
//   extent_ratio_2, extent_ratio_3   same, using min-max extents
//   compactness                  36*pi*V^2 / A^3  (1 for a sphere)
//   fill_ratio                   volume / principal-axis box volume
//   genus                        through-holes (-1 if not closed)
//   axis_aligned_1..3            share of area facing each principal axis
//   d2_00..d2_31                 D2 shape distribution histogram
std::vector<float> shapeFeatures(const Mesh& mesh);
const std::vector<std::string>& featureNames();

}  // namespace stl
