#include "stl/stl_io.hpp"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace stl {
namespace {

constexpr std::size_t kHeaderSize = 80;
constexpr std::size_t kFacetSize = 50;  // 12 floats + 2-byte attribute count

// ---- little-endian helpers (STL binary is always little-endian) ----

std::uint32_t readU32(const unsigned char* p) {
    return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 |
           std::uint32_t(p[3]) << 24;
}

float readF32(const unsigned char* p) {
    std::uint32_t bits = readU32(p);
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return f;
}

void writeU32(std::string& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(char((v >> (8 * i)) & 0xFF));
}

void writeF32(std::string& out, double d) {
    float f = static_cast<float>(d);
    std::uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);
    writeU32(out, bits);
}

// ---- format detection ----

// A binary file's size is fully determined by its triangle count, so check that
// first. Checking for a leading "solid" alone is a classic bug: plenty of binary
// exporters put "solid" in their 80-byte header.
bool looksBinary(const std::string& bytes) {
    if (bytes.size() < kHeaderSize + 4) return false;
    auto n = readU32(reinterpret_cast<const unsigned char*>(bytes.data()) + kHeaderSize);
    return bytes.size() == kHeaderSize + 4 + std::uint64_t(n) * kFacetSize;
}

bool startsWithSolid(const std::string& bytes) {
    std::size_t i = 0;
    while (i < bytes.size() && std::isspace(static_cast<unsigned char>(bytes[i]))) ++i;
    return bytes.compare(i, 5, "solid") == 0;
}

// ---- binary ----

Mesh parseBinary(const std::string& bytes) {
    Mesh mesh;
    // Header is free-form; keep printable text up to the first NUL as the name.
    std::string header = bytes.substr(0, kHeaderSize);
    header = header.substr(0, header.find('\0'));
    if (header.rfind("solid", 0) == 0) header = header.substr(5);
    while (!header.empty() && std::isspace(static_cast<unsigned char>(header.front()))) header.erase(0, 1);
    while (!header.empty() && std::isspace(static_cast<unsigned char>(header.back()))) header.pop_back();
    mesh.name = header;

    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data()) + kHeaderSize;
    std::uint32_t n = readU32(p);
    p += 4;
    for (std::uint32_t i = 0; i < n; ++i, p += kFacetSize) {
        Vec3 normal{readF32(p), readF32(p + 4), readF32(p + 8)};
        Vec3 v[3];
        for (int k = 0; k < 3; ++k) {
            const unsigned char* q = p + 12 + 12 * k;
            v[k] = {readF32(q), readF32(q + 4), readF32(q + 8)};
        }
        mesh.addTriangle(v[0], v[1], v[2], normal);
    }
    return mesh;
}

// ---- ASCII ----

class AsciiParser {
public:
    explicit AsciiParser(const std::string& text) : in_(text) {}

    Mesh parse() {
        Mesh mesh;
        expect("solid");
        std::string name;
        std::getline(in_, name);
        mesh.name = trim(name);

        std::string tok;
        while (in_ >> tok) {
            if (tok == "endsolid") {
                std::string rest;
                std::getline(in_, rest);
                continue;  // tolerate multiple solids in one file
            }
            if (tok == "solid") {
                std::string rest;
                std::getline(in_, rest);
                continue;
            }
            if (tok != "facet") fail("expected 'facet' or 'endsolid', got '" + tok + "'");

            expect("normal");
            Vec3 normal = readVec();
            expect("outer");
            expect("loop");
            Vec3 v[3];
            for (auto& vert : v) {
                expect("vertex");
                vert = readVec();
            }
            expect("endloop");
            expect("endfacet");
            mesh.addTriangle(v[0], v[1], v[2], normal);
            ++facet_;
        }
        return mesh;
    }

private:
    std::istringstream in_;
    std::size_t facet_ = 0;

    [[noreturn]] void fail(const std::string& msg) {
        throw StlError("ASCII STL, facet " + std::to_string(facet_) + ": " + msg);
    }

    void expect(const char* word) {
        std::string tok;
        if (!(in_ >> tok)) fail(std::string("unexpected end of file, expected '") + word + "'");
        if (tok != word) fail(std::string("expected '") + word + "', got '" + tok + "'");
    }

    double readNumber() {
        std::string tok;
        if (!(in_ >> tok)) fail("unexpected end of file, expected a number");
        char* end = nullptr;
        // Parse as float to match binary precision, so ASCII and binary copies of
        // the same model weld identically.
        float f = std::strtof(tok.c_str(), &end);
        if (end == tok.c_str() || *end != '\0') fail("bad number '" + tok + "'");
        return f;
    }

    Vec3 readVec() {
        double x = readNumber();
        double y = readNumber();
        double z = readNumber();
        return {x, y, z};
    }

    static std::string trim(std::string s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(0, 1);
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
        return s;
    }
};

// Write the stored normal if the mesh has one, otherwise the computed one.
Vec3 normalToWrite(const Mesh& mesh, std::size_t i) {
    const Vec3& s = mesh.storedNormals()[i];
    return s == Vec3{} ? mesh.computedNormal(i) : s;
}

}  // namespace

Mesh parseStl(const std::string& bytes, StlFormat* detected) {
    if (looksBinary(bytes)) {
        if (detected) *detected = StlFormat::Binary;
        return parseBinary(bytes);
    }
    if (startsWithSolid(bytes)) {
        if (detected) *detected = StlFormat::Ascii;
        return AsciiParser(bytes).parse();
    }
    if (bytes.size() < kHeaderSize + 4) throw StlError("file too small to be an STL");
    throw StlError("not a valid STL: binary size doesn't match triangle count, and no 'solid' keyword");
}

Mesh readStl(const std::string& path, StlFormat* detected) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw StlError("cannot open '" + path + "'");
    std::ostringstream ss;
    ss << f.rdbuf();
    return parseStl(ss.str(), detected);
}

std::string serializeStl(const Mesh& mesh, StlFormat format) {
    std::string out;
    if (format == StlFormat::Binary) {
        std::string header = "solid " + mesh.name;  // nb: deliberately starts with "solid"
        header.resize(kHeaderSize, '\0');
        out += header;
        writeU32(out, static_cast<std::uint32_t>(mesh.triangleCount()));
        for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
            Vec3 n = normalToWrite(mesh, i);
            writeF32(out, n.x); writeF32(out, n.y); writeF32(out, n.z);
            for (const Vec3& v : mesh.corners(i)) {
                writeF32(out, v.x); writeF32(out, v.y); writeF32(out, v.z);
            }
            out.push_back('\0');
            out.push_back('\0');
        }
        return out;
    }

    std::ostringstream os;
    char buf[128];
    os << "solid " << mesh.name << '\n';
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
        Vec3 n = normalToWrite(mesh, i);
        std::snprintf(buf, sizeof buf, "  facet normal %.9g %.9g %.9g\n", n.x, n.y, n.z);
        os << buf << "    outer loop\n";
        for (const Vec3& v : mesh.corners(i)) {
            std::snprintf(buf, sizeof buf, "      vertex %.9g %.9g %.9g\n", v.x, v.y, v.z);
            os << buf;
        }
        os << "    endloop\n  endfacet\n";
    }
    os << "endsolid " << mesh.name << '\n';
    return os.str();
}

void writeStl(const Mesh& mesh, const std::string& path, StlFormat format) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw StlError("cannot write '" + path + "'");
    std::string bytes = serializeStl(mesh, format);
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!f) throw StlError("write failed for '" + path + "'");
}

}  // namespace stl
