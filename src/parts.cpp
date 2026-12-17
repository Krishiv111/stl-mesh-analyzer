#include "stl/parts.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "stl/shapes.hpp"

namespace stl {
namespace {

double uniform(std::mt19937& rng, double lo, double hi) {
    return lo + (hi - lo) * ((rng() >> 8) * (1.0 / 16777216.0));
}
int randint(std::mt19937& rng, int lo, int hi) { return lo + int(rng() % std::uint32_t(hi - lo + 1)); }

// Uniformly random rotation (Shoemake's method via a random unit quaternion),
// random uniform scale and a random offset.
Mesh randomPose(const Mesh& m, std::mt19937& rng) {
    const double pi = std::acos(-1.0);
    double u1 = uniform(rng, 0, 1), u2 = uniform(rng, 0, 2 * pi), u3 = uniform(rng, 0, 2 * pi);
    double a = std::sqrt(1 - u1), b = std::sqrt(u1);
    double w = a * std::sin(u2), x = a * std::cos(u2), y = b * std::sin(u3), z = b * std::cos(u3);
    double R[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
                      {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
                      {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
    double s = std::exp(uniform(rng, std::log(0.2), std::log(5.0)));
    Vec3 t{uniform(rng, -200, 200), uniform(rng, -200, 200), uniform(rng, -200, 200)};
    return transformed(m, [&](const Vec3& v) {
        return Vec3{R[0][0] * v.x + R[0][1] * v.y + R[0][2] * v.z, R[1][0] * v.x + R[1][1] * v.y + R[1][2] * v.z,
                    R[2][0] * v.x + R[2][1] * v.y + R[2][2] * v.z} * s + t;
    });
}

Mesh makeSphereLike(std::mt19937& rng, double r) {
    if (rng() % 2) return makeIcosphere(r, randint(rng, 2, 4));
    // UV sphere: revolve a half circle.
    const double pi = std::acos(-1.0);
    int n = randint(rng, 8, 32);
    std::vector<Point2> profile;
    for (int i = 0; i <= n; ++i) {
        double t = -pi / 2 + pi * i / n;
        profile.push_back({i == 0 || i == n ? 0.0 : r * std::cos(t), r * std::sin(t)});
    }
    return makeRevolution(profile, randint(rng, 16, 64));
}

}  // namespace

const std::vector<std::string>& partClasses() {
    static const std::vector<std::string> names = {"block", "plate", "rod",  "sphere",
                                                   "cone",  "ring",  "tube", "bracket"};
    return names;
}

Mesh randomPart(int classId, std::mt19937& rng) {
    Mesh m;
    const std::string& name = partClasses().at(std::size_t(classId));
    if (name == "block") {
        double a = uniform(rng, 10, 50);
        m = makeBox({0, 0, 0}, {a, a * uniform(rng, 0.4, 1), a * uniform(rng, 0.4, 1)});
    } else if (name == "plate") {
        double a = uniform(rng, 20, 100);
        m = makeBox({0, 0, 0}, {a, a * uniform(rng, 0.3, 1), a * uniform(rng, 0.02, 0.12)});
    } else if (name == "rod") {
        double r = uniform(rng, 2, 15);
        m = makeCylinder(r, 2 * r * uniform(rng, 2.5, 10), randint(rng, 12, 96));
    } else if (name == "sphere") {
        m = makeSphereLike(rng, uniform(rng, 5, 50));
    } else if (name == "cone") {
        double r = uniform(rng, 5, 30);
        m = makeCone(r, r * uniform(rng, 0.6, 4), randint(rng, 12, 96));
    } else if (name == "ring") {
        double R = uniform(rng, 10, 50);
        m = makeTorus(R, R * uniform(rng, 0.1, 0.45), randint(rng, 24, 96), randint(rng, 12, 32));
    } else if (name == "tube") {
        double ro = uniform(rng, 5, 30);
        m = makeTube(ro, ro * uniform(rng, 0.5, 0.92), 2 * ro * uniform(rng, 0.8, 6), randint(rng, 16, 96));
    } else if (name == "bracket") {
        double w = uniform(rng, 20, 80), h = w * uniform(rng, 0.4, 1.2);
        m = makeLBracket(w, h, std::min(w, h) * uniform(rng, 0.08, 0.3), w * uniform(rng, 0.3, 1.5));
    } else {
        throw std::invalid_argument("randomPart: unknown class");
    }
    Mesh posed = randomPose(m, rng);
    posed.name = name;
    return posed;
}

}  // namespace stl
