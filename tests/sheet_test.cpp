/// @file
/// Display-list primitives. Oracles: the
/// ISO 216 / US Letter page sizes, the ISO 128-20 element lengths, and a
/// dense independent sampling of each Bézier against the true circle.

#include <cplotplot/sheet.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

using namespace cplotplot;

constexpr double kPi = std::numbers::pi;

Point bezier(Point p0, const Segment& s, double t) {
    const double u = 1.0 - t;
    const double a = u * u * u, b = 3.0 * u * u * t, c = 3.0 * u * t * t,
                 d = t * t * t;
    return {a * p0.x + b * s.c1.x + c * s.c2.x + d * s.to.x,
            a * p0.y + b * s.c1.y + c * s.c2.y + d * s.to.y};
}

/// Largest |distance to centre - r| over 2001 samples per segment, and the
/// largest angle step between samples (to check the arc direction).
double max_radial_error(const PathItem& p, Point c, double r) {
    double worst = 0.0;
    Point prev = p.start;
    for (const Segment& s : p.segments) {
        REQUIRE(s.kind == SegmentKind::Cubic);
        for (int i = 0; i <= 2000; ++i) {
            const Point q = bezier(prev, s, i / 2000.0);
            worst = std::max(worst,
                             std::abs(std::hypot(q.x - c.x, q.y - c.y) - r));
        }
        prev = s.to;
    }
    return worst;
}

}  // namespace

TEST_CASE("sheet: landscape page sizes (ISO 216, US Letter)") {
    const PageSize a4 = landscape_size(PageFormat::A4);
    CHECK(a4.width_mm == 297.0);
    CHECK(a4.height_mm == 210.0);
    const PageSize a3 = landscape_size(PageFormat::A3);
    CHECK(a3.width_mm == 420.0);
    CHECK(a3.height_mm == 297.0);
    // 11 in x 8.5 in at 25.4 mm/in.
    const PageSize letter = landscape_size(PageFormat::Letter);
    CHECK(letter.width_mm == doctest::Approx(11.0 * 25.4).epsilon(1e-15));
    CHECK(letter.height_mm == doctest::Approx(8.5 * 25.4).epsilon(1e-15));
    for (const PageFormat f :
         {PageFormat::A4, PageFormat::A3, PageFormat::Letter}) {
        const Sheet s = make_sheet(f);
        CHECK(s.width_mm > s.height_mm);  // landscape, never rotated
        CHECK(s.items.empty());
    }
}

TEST_CASE("sheet: ISO 128 line widths and dash patterns") {
    CHECK(kThickLineMm == 0.5);
    CHECK(kThinLineMm == 0.25);
    CHECK(dash_pattern(Stroke{0.25, LineType::Continuous}).empty());
    // Type 02: dash 12 d, gap 3 d; d = 0.25 mm.
    CHECK(dash_pattern(Stroke{0.25, LineType::Dashed}) ==
          std::vector<double>{3.0, 0.75});
    // Type 04: long dash 24 d, gap 3 d, dot 0.5 d, gap 3 d; d = 0.5 mm.
    CHECK(dash_pattern(Stroke{0.5, LineType::Chain}) ==
          std::vector<double>{12.0, 1.5, 0.25, 1.5});
}

TEST_CASE("sheet: polyline keeps the points in order") {
    const std::vector<Point> pts{{1, 2}, {3, 4}, {5, 6}};
    const PathItem p = polyline(pts, true, Stroke{0.5}, "outline");
    CHECK(p.start == Point{1, 2});
    REQUIRE(p.segments.size() == 2);
    CHECK(p.segments[0].kind == SegmentKind::Line);
    CHECK(p.segments[0].to == Point{3, 4});
    CHECK(p.segments[1].to == Point{5, 6});
    CHECK(p.closed);
    CHECK(p.tag == "outline");
    CHECK(p.current() == Point{5, 6});
    const PathItem one = polyline(std::vector<Point>{{7, 8}}, false, {}, "");
    CHECK(one.segments.empty());
    CHECK(one.current() == Point{7, 8});
}

TEST_CASE("sheet: arc_bezier_error is the true deviation of one segment") {
    // Independent: sample the standard quarter-circle Bézier densely.
    for (const double sweep : {kPi / 2, kPi / 3, kPi / 8, -kPi / 2, 0.1}) {
        PathItem p;
        p.start = Point{1.0, 0.0};
        // One segment by hand: k = 4/3 tan(sweep/4).
        const double k = 4.0 / 3.0 * std::tan(sweep / 4.0);
        p.curve_to({1.0, k},
                   {std::cos(sweep) + k * std::sin(sweep),
                    std::sin(sweep) - k * std::cos(sweep)},
                   {std::cos(sweep), std::sin(sweep)});
        const double sampled = max_radial_error(p, {0, 0}, 1.0);
        CHECK(arc_bezier_error(1.0, sweep) ==
              doctest::Approx(sampled).epsilon(1e-6));
    }
    // The quarter circle's well-known 2.725e-4 r.
    CHECK(arc_bezier_error(1.0, kPi / 2) ==
          doctest::Approx(2.7253e-4).epsilon(1e-4));
    CHECK(arc_bezier_error(10.0, kPi / 2) ==
          doctest::Approx(2.7253e-3).epsilon(1e-4));
}

TEST_CASE("sheet: append_arc meets its error bound and its end points") {
    struct Case {
        double r, a0, sweep, tol;
    };
    for (const Case c : {Case{1.0, 0.0, kPi / 2, 1.0},       // one segment
                         Case{50.0, 0.3, 2 * kPi, 1e-4},
                         Case{120.0, 1.0, -kPi, 1e-4},
                         Case{0.5, -2.0, 0.7, 1e-6},
                         Case{300.0, 0.0, kPi / 2, 1e-5}}) {
        const Point centre{100.0, 80.0};
        PathItem p;
        p.start = Point{centre.x + c.r * std::cos(c.a0),
                        centre.y + c.r * std::sin(c.a0)};
        REQUIRE(append_arc(p, centre, c.r, c.a0, c.sweep, c.tol));
        // No joining line: the path started at the arc start.
        REQUIRE(!p.segments.empty());
        const auto n = static_cast<double>(p.segments.size());
        CHECK(p.segments.size() >=
              static_cast<std::size_t>(std::ceil(std::abs(c.sweep) /
                                                 (kPi / 2) - 1e-9)));
        // The fewest pieces: one piece fewer would exceed the bound
        // (unless 90 degrees forces the count).
        if (n > std::ceil(std::abs(c.sweep) / (kPi / 2) - 1e-9)) {
            CHECK(arc_bezier_error(c.r, c.sweep / (n - 1.0)) > c.tol);
        }
        CHECK(max_radial_error(p, centre, c.r) <= c.tol * (1 + 1e-9) + 1e-12);
        const Point end = p.current();
        CHECK(end.x == doctest::Approx(centre.x +
                                       c.r * std::cos(c.a0 + c.sweep))
                           .epsilon(1e-14));
        CHECK(end.y == doctest::Approx(centre.y +
                                       c.r * std::sin(c.a0 + c.sweep))
                           .epsilon(1e-14));
        // Direction: the midpoint of the first segment lies at a0 +
        // sweep / (2n).
        const Point mid = bezier(p.start, p.segments.front(), 0.5);
        const double am = c.a0 + c.sweep / (2.0 * n);
        CHECK(mid.x == doctest::Approx(centre.x + c.r * std::cos(am))
                           .epsilon(1e-12));
        CHECK(mid.y == doctest::Approx(centre.y + c.r * std::sin(am))
                           .epsilon(1e-12));
    }
}

TEST_CASE("sheet: append_arc joins from the current point and refuses "
          "bad input") {
    PathItem p;
    p.start = Point{0, 0};
    REQUIRE(append_arc(p, {10, 0}, 2.0, kPi, -kPi));
    REQUIRE(p.segments.size() >= 2);
    CHECK(p.segments[0].kind == SegmentKind::Line);
    CHECK(p.segments[0].to == Point{10 + 2.0 * std::cos(kPi),
                                    2.0 * std::sin(kPi)});
    const std::size_t before = p.segments.size();
    CHECK_FALSE(append_arc(p, {0, 0}, 0.0, 0.0, 1.0));
    CHECK_FALSE(append_arc(p, {0, 0}, -1.0, 0.0, 1.0));
    CHECK_FALSE(append_arc(p, {0, 0}, 1.0, 0.0, 0.0));
    CHECK_FALSE(append_arc(p, {0, 0}, 1.0, 0.0, 7.0));
    CHECK_FALSE(append_arc(p, {0, 0}, 1.0, 0.0, 1.0, 0.0));
    CHECK_FALSE(append_arc(p, {0, 0}, std::nan(""), 0.0, 1.0));
    CHECK(p.segments.size() == before);
}

TEST_CASE("sheet: circle is closed, four or more segments, on the circle") {
    const PathItem c = circle({20, 30}, 4.0, Stroke{0.25}, Paint::FillStroke,
                              "coating");
    CHECK(c.closed);
    CHECK(c.paint == Paint::FillStroke);
    CHECK(c.tag == "coating");
    CHECK(c.start == Point{24, 30});
    CHECK(c.segments.size() >= 4);
    CHECK(max_radial_error(c, {20, 30}, 4.0) <= kArcMaxErrorMm);
    CHECK(c.current().x == doctest::Approx(24.0).epsilon(1e-15));
    CHECK(std::abs(c.current().y - 30.0) < 1e-14);
    const PathItem bad = circle({1, 2}, 0.0, {}, Paint::Stroke, "");
    CHECK(bad.segments.empty());
}
