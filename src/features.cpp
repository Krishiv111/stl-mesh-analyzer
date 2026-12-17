#include "stl/features.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>

#include "stl/analysis.hpp"
#include "stl/quality.hpp"

namespace stl {
namespace {

constexpr int kSamples = 4096;
constexpr int kPairs = 16384;
constexpr std::uint32_t kSeed = 20261216;

// std::uniform_real_distribution may differ between standard libraries; this
// doesn't, so features (and predictions) are identical on every platform.
double uniform01(std::mt19937& rng) { return (rng() >> 8) * (1.0 / 16777216.0); }

using Mat3 = std::array<std::array<double, 3>, 3>;

// Eigen-decomposition of a symmetric 3x3 matrix by cyclic Jacobi rotations.
// Returns eigenvalues sorted largest first; columns of `vecs` match.
std::array<double, 3> symmetricEigen(Mat3 a, Mat3& vecs) {
    vecs = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    for (int sweep = 0; sweep < 50; ++sweep) {
        double off = a[0][1] * a[0][1] + a[0][2] * a[0][2] + a[1][2] * a[1][2];
        if (off < 1e-30) break;
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(a[p][q]) < 1e-300) continue;
                double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                double t = (theta >= 0 ? 1 : -1) / (std::abs(theta) + std::sqrt(theta * theta + 1));
                double c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < 3; ++k) {  // A = J^T A J
                    double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < 3; ++k) {
                    double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < 3; ++k) {
                    double vkp = vecs[k][p], vkq = vecs[k][q];
                    vecs[k][p] = c * vkp - s * vkq;
                    vecs[k][q] = s * vkp + c * vkq;
                }
            }
    }
    std::array<int, 3> order{0, 1, 2};
    std::sort(order.begin(), order.end(), [&](int i, int j) { return a[i][i] > a[j][j]; });
    Mat3 sorted;
    std::array<double, 3> vals;
    for (int c = 0; c < 3; ++c) {
        vals[c] = std::max(0.0, a[order[c]][order[c]]);
        for (int r = 0; r < 3; ++r) sorted[r][c] = vecs[r][order[c]];
    }
    vecs = sorted;
    return vals;
}

}  // namespace

const std::vector<std::string>& featureNames() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> n = {"pca_ratio_2",  "pca_ratio_3", "extent_ratio_2", "extent_ratio_3",
                                      "compactness",  "fill_ratio",  "genus",          "axis_aligned_1",
                                      "axis_aligned_2", "axis_aligned_3"};
        for (int i = 0; i < kD2Bins; ++i) n.push_back((i < 10 ? "d2_0" : "d2_") + std::to_string(i));
        return n;
    }();
    return names;
}

std::vector<float> shapeFeatures(const Mesh& mesh) {
    std::vector<float> f;
    f.reserve(featureNames().size());
    if (mesh.empty()) return std::vector<float>(featureNames().size(), 0.0f);

    // --- area-weighted random points on the surface ---
    std::vector<double> cumArea(mesh.triangleCount());
    double area = 0;
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) cumArea[i] = (area += triangleArea(mesh, i));
    std::mt19937 rng(kSeed);
    std::vector<Vec3> pts(kSamples);
    for (Vec3& p : pts) {
        double r = uniform01(rng) * area;
        std::size_t t = std::min<std::size_t>(
            std::size_t(std::upper_bound(cumArea.begin(), cumArea.end(), r) - cumArea.begin()),
            mesh.triangleCount() - 1);
        auto [a, b, c] = mesh.corners(t);
        double s = std::sqrt(uniform01(rng)), u = uniform01(rng);  // uniform in the triangle
        p = a * (1 - s) + b * (s * (1 - u)) + c * (s * u);
    }

    // --- PCA of the surface points ---
    Vec3 mean;
    for (const Vec3& p : pts) mean += p;
    mean = mean / kSamples;
    Mat3 cov{};
    for (const Vec3& p : pts) {
        Vec3 d = p - mean;
        double v[3] = {d.x, d.y, d.z};
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) cov[r][c] += v[r] * v[c] / kSamples;
    }
    Mat3 axes;
    auto eig = symmetricEigen(cov, axes);
    std::array<Vec3, 3> axis;
    for (int c = 0; c < 3; ++c) axis[c] = {axes[0][c], axes[1][c], axes[2][c]};

    std::array<double, 3> lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
    for (const Vec3& v : mesh.vertices())
        for (int c = 0; c < 3; ++c) {
            double x = dot(v - mean, axis[c]);
            lo[c] = std::min(lo[c], x);
            hi[c] = std::max(hi[c], x);
        }
    std::array<double, 3> ext{hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]};
    std::array<double, 3> extSorted = ext;
    std::sort(extSorted.rbegin(), extSorted.rend());

    double l1 = std::max(eig[0], 1e-300);
    f.push_back(float(std::sqrt(eig[1] / l1)));
    f.push_back(float(std::sqrt(eig[2] / l1)));
    f.push_back(float(extSorted[1] / std::max(extSorted[0], 1e-300)));
    f.push_back(float(extSorted[2] / std::max(extSorted[0], 1e-300)));

    // --- solid-level measures ---
    double vol = std::abs(signedVolume(mesh));
    const double pi = std::acos(-1.0);
    f.push_back(float(std::min(1.0, 36 * pi * vol * vol / (area * area * area))));
    f.push_back(float(std::min(1.0, vol / std::max(ext[0] * ext[1] * ext[2], 1e-300))));
    QualityReport q = checkQuality(mesh);
    f.push_back(float(std::min<long>(q.genus, 4)));

    // --- how much of the surface faces each principal axis ---
    std::array<double, 3> aligned{};
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
        Vec3 n = mesh.computedNormal(i);
        double w = triangleArea(mesh, i) / area;
        for (int c = 0; c < 3; ++c)
            if (std::abs(dot(n, axis[c])) > 0.98) aligned[c] += w;
    }
    for (double a : aligned) f.push_back(float(a));

    // --- D2 shape distribution (Osada et al. 2002): histogram of distances
    // between random pairs of surface points, scaled by the largest extent ---
    std::array<double, kD2Bins> hist{};
    double scale = std::max(std::sqrt(ext[0] * ext[0] + ext[1] * ext[1] + ext[2] * ext[2]), 1e-300);
    for (int i = 0; i < kPairs; ++i) {
        const Vec3& a = pts[rng() % kSamples];
        const Vec3& b = pts[rng() % kSamples];
        int bin = std::min(kD2Bins - 1, int((a - b).length() / scale * kD2Bins));
        hist[bin] += 1.0 / kPairs;
    }
    for (double h : hist) f.push_back(float(h));
    return f;
}

}  // namespace stl
