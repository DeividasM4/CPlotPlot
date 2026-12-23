#include "surface.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace cplotplot::detail {

namespace {

/// Distance of the viewer from the middle, in diagonals of the box; about
/// matplotlib's.
constexpr double kViewDistance = 5.25;

double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/// Cosine and sine, exact at multiples of 90 degrees.
std::pair<double, double> cos_sin(double degrees) {
    double a = std::fmod(degrees, 360.0);
    if (a < 0.0) a += 360.0;
    if (a == 0.0 || a == 360.0) return {1.0, 0.0};
    if (a == 90.0) return {0.0, 1.0};
    if (a == 180.0) return {-1.0, 0.0};
    if (a == 270.0) return {0.0, -1.0};
    a *= std::numbers::pi / 180.0;
    return {std::cos(a), std::sin(a)};
}

bool finite(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

/// Cut a cell at one side of the box.
void cut(Patch& p, std::size_t axis, double sign, double limit) {
    auto over = [&](Vec3 v) { return sign * v[axis] - limit; };
    std::array<Vec3, 10> out{};
    std::size_t n = 0;
    for (std::size_t i = 0; i < p.count; ++i) {
        const Vec3 a = p.corners[i], b = p.corners[(i + 1) % p.count];
        const double da = over(a), db = over(b);
        // A flat cell gains one corner at each cut; one that is bent could
        // gain more, which then do not matter.
        if (da <= 0.0 && n < out.size()) out[n++] = a;
        if ((da < 0.0 && db > 0.0) || (da > 0.0 && db < 0.0)) {
            const double t = da / (da - db);
            Vec3 c{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y),
                   a.z + t * (b.z - a.z)};
            c[axis] = sign * limit;
            if (n < out.size()) out[n++] = c;
        }
    }
    p.corners = out;
    p.count = n;
}

/// Whether the cells lie beside each other on the floor, so that the
/// surface has one height over each point.
bool single_height(const Mesh& m) {
    double low = 0.0, high = 0.0, area = 0.0;
    double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
    for (std::size_t i = 0; i + 1 < m.rows; ++i) {
        for (std::size_t j = 0; j + 1 < m.columns; ++j) {
            const std::size_t k = i * m.columns + j;
            const Vec3 a = m.points[k], b = m.points[k + 1],
                       c = m.points[k + m.columns + 1],
                       d = m.points[k + m.columns];
            if (!finite(a) || !finite(b) || !finite(c) || !finite(d)) {
                continue;
            }
            const double s = 0.5 * ((c.x - a.x) * (d.y - b.y) -
                                    (c.y - a.y) * (d.x - b.x));
            low = std::min(low, s);
            high = std::max(high, s);
            area += std::abs(s);
            for (const Vec3 p : {a, b, c, d}) {
                x0 = std::min(x0, p.x);
                x1 = std::max(x1, p.x);
                y0 = std::min(y0, p.y);
                y1 = std::max(y1, p.y);
            }
        }
    }
    const double slack = 1e-9 * area;
    const bool one_way = low > -slack || high < slack;
    // More area than there is floor: it goes round more than once.
    return one_way && area > 0.0 &&
           area <= (x1 - x0) * (y1 - y0) * (1.0 + 1e-9);
}

/// How many columns or rows of cells lie between each one and the viewer.
/// @param at Positions of the points, rising or falling.
std::vector<double> steps_away(const std::vector<double>& at, double eye) {
    const bool rising = at.front() < at.back();
    double own = -1.0;  // the cell the viewer is above
    for (const double v : at) own += rising ? v <= eye : v >= eye;
    std::vector<double> out;
    for (std::size_t i = 0; i + 1 < at.size(); ++i) {
        out.push_back(std::abs(static_cast<double>(i) - own));
    }
    return out;
}

}  // namespace

Camera::Camera(const View& view, Vec3 sides)
    : far_(view.projection == Projection::Orthographic),
      half_{0.5 * sides.x, 0.5 * sides.y, 0.5 * sides.z} {
    const auto [ce, se] = cos_sin(view.elevation_deg);
    const auto [ca, sa] = cos_sin(view.azimuth_deg);
    to_eye_ = {ce * ca, ce * sa, se};
    right_ = {-sa, ca, 0.0};
    up_ = {-se * ca, -se * sa, ce};
    distance_ = kViewDistance * std::sqrt(dot(sides, sides));
}

Point Camera::on_page(Vec3 p) const {
    const double s =
        far_ ? 1.0 : distance_ / (distance_ - dot(p, to_eye_));
    return {s * dot(p, right_), s * dot(p, up_)};
}

double Camera::eye(std::size_t axis) const {
    if (!far_) return distance_ * to_eye_[axis];
    if (to_eye_[axis] == 0.0) return 0.0;
    return std::copysign(std::numeric_limits<double>::infinity(),
                         to_eye_[axis]);
}

bool Camera::behind(std::size_t axis, bool upper) const {
    return upper ? eye(axis) < half_[axis] : eye(axis) > -half_[axis];
}

double Camera::depth(Vec3 p) const {
    if (far_) return -dot(p, to_eye_);
    const Vec3 d{p.x - eye(0), p.y - eye(1), p.z - eye(2)};
    return std::sqrt(dot(d, d));
}

double Camera::floor_depth(Vec3 p) const {
    if (far_) return -(p.x * to_eye_.x + p.y * to_eye_.y);
    return std::hypot(p.x - eye(0), p.y - eye(1));
}

std::vector<Patch> patches(std::span<const Mesh> meshes,
                           const Camera& camera, Vec3 half) {
    std::vector<Patch> all;
    std::vector<double> keys;
    const bool grid = meshes.size() == 1 && meshes[0].grid;
    const bool floor = meshes.size() == 1 && !grid && single_height(meshes[0]);
    for (std::size_t s = 0; s < meshes.size(); ++s) {
        const Mesh& m = meshes[s];
        std::vector<double> across, along;
        if (grid) {
            std::vector<double> x, y;
            for (std::size_t j = 0; j < m.columns; ++j) {
                x.push_back(m.points[j].x);
            }
            for (std::size_t i = 0; i < m.rows; ++i) {
                y.push_back(m.points[i * m.columns].y);
            }
            across = steps_away(x, camera.eye(0));
            along = steps_away(y, camera.eye(1));
        }
        for (std::size_t i = 0; i + 1 < m.rows; ++i) {
            for (std::size_t j = 0; j + 1 < m.columns; ++j) {
                const std::size_t k = i * m.columns + j;
                Patch p;
                p.surface = s;
                Vec3 middle;
                double first = 0.0, sum = 0.0;
                for (const std::size_t c :
                     {k, k + 1, k + m.columns + 1, k + m.columns}) {
                    const Vec3 v = m.points[c];
                    double value = m.values[c];
                    if (!finite(v) || !std::isfinite(value)) continue;
                    // Phase: across the jump, not through the middle.
                    if (p.count == 0) first = value;
                    if (m.turn > 0.0) {
                        value = first + std::remainder(value - first, m.turn);
                    }
                    p.corners[p.count++] = v;
                    sum += 0.25 * value;
                    for (const std::size_t a : {0u, 1u, 2u}) {
                        middle[a] += v[a];
                    }
                }
                if (p.count < 3) continue;
                const auto n = static_cast<double>(p.count);
                p.value = sum * (4.0 / n);
                for (const std::size_t a : {0u, 1u, 2u}) middle[a] /= n;
                for (const std::size_t a : {0u, 1u, 2u}) {
                    cut(p, a, 1.0, half[a]);
                    cut(p, a, -1.0, half[a]);
                }
                if (p.count < 3) continue;
                double key = 0.0;
                if (grid) {
                    key = across[j] + along[i];
                } else {
                    // Rounded, so that equal distances stay in the order of
                    // the data with every compiler.
                    key = std::round(1e9 * (floor ? camera.floor_depth(middle)
                                                  : camera.depth(middle)));
                }
                keys.push_back(key);
                all.push_back(p);
            }
        }
    }
    std::vector<std::size_t> order(all.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        return keys[a] > keys[b];
    });
    std::vector<Patch> out;
    out.reserve(all.size());
    for (const std::size_t i : order) out.push_back(all[i]);
    return out;
}

std::vector<std::size_t> thinned(std::size_t count, std::size_t most) {
    const std::size_t step = std::max<std::size_t>(
        (count - 1 + most - 1) / most, 1);
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i + 1 < count; i += step) out.push_back(i);
    out.push_back(count - 1);
    return out;
}

}  // namespace cplotplot::detail
