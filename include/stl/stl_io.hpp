#pragma once
#include <stdexcept>
#include <string>

#include "stl/mesh.hpp"

namespace stl {

enum class StlFormat { Ascii, Binary };

class StlError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Reads an STL file, detecting ASCII vs binary automatically.
// Throws StlError on I/O or format problems.
Mesh readStl(const std::string& path, StlFormat* detected = nullptr);

// Same, but from bytes already in memory (handy for tests).
Mesh parseStl(const std::string& bytes, StlFormat* detected = nullptr);

void writeStl(const Mesh& mesh, const std::string& path, StlFormat format);
std::string serializeStl(const Mesh& mesh, StlFormat format);

}  // namespace stl
