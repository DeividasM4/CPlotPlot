#include <cplotplot/sheet.hpp>

#include <cmath>
#include <numbers>
#include <utility>

namespace cplotplot {

PageSize landscape_size(PageFormat format) noexcept {
    switch (format) {
    case PageFormat::A3: return {420.0, 297.0};
    case PageFormat::Letter: return {279.4, 215.9};
    case PageFormat::A4: break;
    }
    return {297.0, 210.0};
}

std::vector<double> dash_pattern(const Stroke& stroke) {
    const double d = stroke.width_mm;
    switch (stroke.type) {
    case LineType::Dashed: return {12.0 * d, 3.0 * d};
    case LineType::Chain: return {24.0 * d, 3.0 * d, 0.5 * d, 3.0 * d};
    case LineType::Continuous: break;
    }
    return {};
}

void PathItem::line_to(Point to) {
    segments.push_back(Segment{SegmentKind::Line, {}, {}, to});
}

void PathItem::curve_to(Point c1, Point c2, Point to) {
    segments.push_back(Segment{SegmentKind::Cubic, c1, c2, to});
}

Point PathItem::current() const noexcept {
    return segments.empty() ? start : segments.back().to;
}

PathItem polyline(std::span<const Point> points, bool closed, Stroke stroke,
                  std::string tag) {
    PathItem p;
    p.closed = closed;
    p.stroke = stroke;
    p.tag = std::move(tag);
    if (points.empty()) return p;
    p.start = points.front();
    for (std::size_t i = 1; i < points.size(); ++i) p.line_to(points[i]);
    return p;
}

double arc_bezier_error(double radius, double sweep) noexcept {
    const double s = std::sin(std::abs(sweep) / 4.0);
    const double c = std::cos(sweep / 4.0);
    const double s2 = s * s;
    return radius * (2.0 / 27.0) * s2 * s2 * s2 / (c * c);
}

bool append_arc(PathItem& path, Point centre, double radius, double a0,
                double sweep, double max_error_mm) {
    constexpr double kPi = std::numbers::pi;
    if (!std::isfinite(radius) || !(radius > 0.0) || !std::isfinite(a0) ||
        !std::isfinite(sweep) || sweep == 0.0 ||
        std::abs(sweep) > 2.0 * kPi || !std::isfinite(max_error_mm) ||
        !(max_error_mm > 0.0) || !std::isfinite(centre.x) ||
        !std::isfinite(centre.y)) {
        return false;
    }
    // Fewest equal pieces of at most 90 degrees within the error bound.
    // The bound grows like sweep^6, so 64 pieces of a full circle give
    // 1.3e-14 r: the loop ends long before the cap for any sane bound.
    int n = static_cast<int>(std::ceil(std::abs(sweep) / (kPi / 2.0) -
                                       1e-12));
    if (n < 1) n = 1;
    while (n < 4096 &&
           arc_bezier_error(radius, sweep / static_cast<double>(n)) >
               max_error_mm) {
        ++n;
    }
    const double step = sweep / static_cast<double>(n);
    const double k = 4.0 / 3.0 * std::tan(step / 4.0);
    auto at = [&](double a) {
        return Point{centre.x + radius * std::cos(a),
                     centre.y + radius * std::sin(a)};
    };
    const Point first = at(a0);
    if (path.current() != first) path.line_to(first);
    for (int i = 0; i < n; ++i) {
        const double t0 = a0 + step * static_cast<double>(i);
        const double t1 = (i + 1 == n) ? a0 + sweep : t0 + step;
        const Point p0 = at(t0);
        const Point p3 = at(t1);
        // Tangent directions (-sin, cos) scaled by k r; k carries the
        // sweep's sign, so the control points follow the direction.
        const Point c1{p0.x - k * radius * std::sin(t0),
                       p0.y + k * radius * std::cos(t0)};
        const Point c2{p3.x + k * radius * std::sin(t1),
                       p3.y - k * radius * std::cos(t1)};
        path.curve_to(c1, c2, p3);
    }
    return true;
}

PathItem circle(Point centre, double radius, Stroke stroke, Paint paint,
                std::string tag) {
    PathItem p;
    p.stroke = stroke;
    p.paint = paint;
    p.tag = std::move(tag);
    p.start = centre;
    if (!(std::isfinite(radius) && radius > 0.0)) return p;
    p.start = Point{centre.x + radius, centre.y};
    (void)append_arc(p, centre, radius, 0.0, 2.0 * std::numbers::pi);
    p.closed = true;
    return p;
}

Sheet make_sheet(PageFormat format) {
    const PageSize s = landscape_size(format);
    return Sheet{s.width_mm, s.height_mm, {}};
}

}  // namespace cplotplot
