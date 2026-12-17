#pragma once
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "stl/mesh.hpp"

namespace stl {

// The part families the classifier knows about. Index = class id in the model.
const std::vector<std::string>& partClasses();

// A random, randomly oriented and placed example of one part family, with
// randomised proportions and tessellation. Used to generate training data.
Mesh randomPart(int classId, std::mt19937& rng);

}  // namespace stl
