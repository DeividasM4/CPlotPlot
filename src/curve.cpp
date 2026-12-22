#include "curve.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace cplotplot::detail {

namespace {

double length(Point a, Point b) { return std::hypot(b.x - a.x, b.y - a.y); }

double cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }

Point at(Point a, Point b, double t) {
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    return {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
}

/// The part of a segment inside the area as parameters 0 .. 1
/// (Liang-Barsky).
std::optional<std::pair<double, double>> inside(Point a, Point b,
                                                const Rect& r) {
    double t0 = 0.0, t1 = 1.0;
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double p[4] = {-dx, dx, -dy, dy};
    const double q[4] = {a.x - r.x, r.x + r.width - a.x, a.y - r.y,
                         r.y + r.height - a.y};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0) {
            if (q[i] < 0.0) return std::nullopt;
        } else if (p[i] < 0.0) {
            t0 = std::max(t0, q[i] / p[i]);
        } else {
            t1 = std::min(t1, q[i] / p[i]);
        }
    }
    if (t0 > t1) return std::nullopt;
    return std::pair{t0, t1};
}

}  // namespace

std::vector<Point> thin_columns(const std::vector<Point>& p, double width) {
    std::vector<Point> out;
    for (std::size_t i = 0; i < p.size();) {
        std::size_t low = i, high = i, end = i + 1;
        while (end < p.size() && std::abs(p[end].x - p[i].x) < width) {
            if (p[end].y < p[low].y) low = end;
            if (p[end].y > p[high].y) high = end;
            ++end;
        }
        std::size_t keep[4] = {i, std::min(low, high), std::max(low, high),
                               end - 1};
        for (int k = 0; k < 4; ++k) {
            if (k == 0 || keep[k] != keep[k - 1]) out.push_back(p[keep[k]]);
        }
        i = end;
    }
    return out;
}

std::vector<Point> simplify(const std::vector<Point>& points,
                            double tolerance) {
    if (points.size() < 3) return points;
    const std::vector<Point> p = thin_columns(points, 0.5 * tolerance);
    const double tol = 0.5 * tolerance;
    std::vector<Point> out{p.front()};
    // From the last kept point, the directions that pass every point since
    // within the tolerance form a wedge (left, right).
    Point left{}, right{};
    double reach = 0.0;
    bool open = false;
    for (std::size_t i = 1; i < p.size(); ++i) {
        const Point v{p[i].x - out.back().x, p[i].y - out.back().y};
        const double d = std::hypot(v.x, v.y);
        const bool fits = !open || (d >= reach && cross(right, v) >= 0.0 &&
                                    cross(v, left) >= 0.0 &&
                                    left.x * v.x + left.y * v.y > 0.0);
        if (!fits) {
            out.push_back(p[i - 1]);
            open = false;
            reach = 0.0;
            --i;  // look at this point again from the new start
            continue;
        }
        reach = d;
        if (d <= tol) continue;  // any direction passes near this point
        const Point n{-v.y / d * tol, v.x / d * tol};
        const Point l{v.x + n.x, v.y + n.y}, r{v.x - n.x, v.y - n.y};
        if (!open || cross(l, left) > 0.0) left = l;
        if (!open || cross(right, r) > 0.0) right = r;
        open = true;
    }
    if (out.back() != p.back() || out.size() == 1) out.push_back(p.back());
    return out;
}

namespace {

/// @param inside For two points: the part of the segment inside, as
///               fractions of its length, or nothing.
template <class Inside>
std::vector<Piece> cut_to(const std::vector<Point>& points, Inside inside) {
    std::vector<Piece> out;
    double before = 0.0;
    bool open = false;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const Point a = points[i], b = points[i + 1];
        const double len = length(a, b);
        const auto t = inside(a, b);
        if (!t) {
            open = false;
        } else {
            if (!open || t->first > 0.0) {
                out.push_back({{at(a, b, t->first)},
                               before + t->first * len});
            }
            out.back().points.push_back(at(a, b, t->second));
            open = t->second >= 1.0;
        }
        before += len;
    }
    return out;
}

}  // namespace

std::vector<Piece> cut(const std::vector<Point>& points, const Rect& area) {
    return cut_to(points, [&area](Point a, Point b) {
        return inside(a, b, area);
    });
}

std::vector<Piece> cut_circle(const std::vector<Point>& points, Point centre,
                              double radius) {
    using Part = std::optional<std::pair<double, double>>;
    return cut_to(points, [=](Point a, Point b) -> Part {
        // |a + t (b - a) - centre| = radius
        const Point d{b.x - a.x, b.y - a.y};
        const Point o{a.x - centre.x, a.y - centre.y};
        const double dd = d.x * d.x + d.y * d.y;
        const double od = o.x * d.x + o.y * d.y;
        const double oo = o.x * o.x + o.y * o.y - radius * radius;
        if (!(dd > 0.0)) return oo <= 0.0 ? Part{{0.0, 1.0}} : Part{};
        const double root = od * od - dd * oo;
        if (!(root > 0.0)) return {};
        const double s = std::sqrt(root);
        // An end inside is kept as it is, without rounding.
        const bool ends = (b.x - centre.x) * (b.x - centre.x) +
                              (b.y - centre.y) * (b.y - centre.y) <=
                          radius * radius;
        const double t0 = oo <= 0.0 ? 0.0 : (-od - s) / dd;
        const double t1 = ends ? 1.0 : (-od + s) / dd;
        if (!(t0 < t1) || t0 >= 1.0 || t1 <= 0.0 || t0 < 0.0) return {};
        return Part{{t0, std::min(t1, 1.0)}};
    });
}

double length_inside(Point a, Point b, const Rect& area) {
    const auto t = inside(a, b, area);
    return t ? (t->second - t->first) * length(a, b) : 0.0;
}

}  // namespace cplotplot::detail
