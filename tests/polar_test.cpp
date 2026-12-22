/// @file
/// Round panels. Oracles: places worked out by hand, and distances measured
/// between drawn things.

#include "sheet_tools.hpp"

#include "curve.hpp"
#include "ticks.hpp"

namespace {

using namespace cplotplot;
using namespace sheet_tools;

constexpr double kPi = std::numbers::pi;

struct Disc {
    Point centre;
    double radius;
};

/// The outer circle of a panel; its path starts at the right.
Disc disc(const Sheet& s, std::size_t panel = 0) {
    const auto c = paths(s, "circle");
    REQUIRE(c.size() > panel);
    // The centre is at the same height, as far from another of its points.
    const Point right = c[panel].start, other = c[panel].segments.at(0).to;
    const double dx = other.x - right.x, dy = other.y - right.y;
    const double radius = -0.5 * (dx * dx + dy * dy) / dx;
    return {{right.x - radius, right.y}, radius};
}

/// Every label is outside the circle and all are tidy.
void check_round(const Sheet& s) {
    check_tidy(s);
    for (std::size_t p = 0; p < paths(s, "circle").size(); ++p) {
        const Disc d = disc(s, p);
        for (const TextItem& t : texts(s, "label-theta")) {
            INFO(t.text);
            const Rect b = bounds(t);
            const double x =
                std::clamp(d.centre.x, b.x, b.x + b.width) - d.centre.x;
            const double y =
                std::clamp(d.centre.y, b.y, b.y + b.height) - d.centre.y;
            CHECK(std::hypot(x, y) > d.radius);
        }
    }
}

Values turn(int n) {
    Values t;
    for (int i = 0; i <= n; ++i) t.push_back(2.0 * kPi * i / n);
    return t;
}

}  // namespace

TEST_CASE("polar: points land at their angle and radius") {
    Figure f({.width_mm = 80, .height_mm = 80});
    PolarAxes& ax = f.polar(1, 1, 0);
    ax.scatter(Values{0, kPi / 2, kPi, 1, 1, kNan},
               Values{4, 2, 1, 5, -1, 1});
    ax.set_rlim(0, 4);
    auto at = [&](std::size_t i) {
        const Sheet s = sheet(f);
        const Disc d = disc(s);
        const auto m = markers(s, "points");
        REQUIRE(m.size() == 1);
        REQUIRE(m[0].at.size() == 3);  // two outside, one not finite
        return Point{(m[0].at[i].x - d.centre.x) / d.radius,
                     (m[0].at[i].y - d.centre.y) / d.radius};
    };
    CHECK(at(0).x == doctest::Approx(1.0));
    CHECK(std::abs(at(0).y) < 1e-9);
    CHECK(at(1).y == doctest::Approx(0.5));
    CHECK(at(2).x == doctest::Approx(-0.25));
    // On a compass: 0 at the top, 90 degrees at the right.
    ax.set_theta_zero(ThetaZero::North);
    ax.set_theta_direction(ThetaDirection::Clockwise);
    CHECK(at(0).y == doctest::Approx(1.0));
    CHECK(at(1).x == doctest::Approx(0.5));
    CHECK(at(2).y == doctest::Approx(-0.25));
    for (const TextItem& t : texts(sheet(f), "label-theta")) {
        if (t.text == "90°") CHECK(t.at.x > disc(sheet(f)).centre.x);
    }
}

TEST_CASE("polar: the circle and the rings are round values") {
    struct Case {
        double low, high;
        std::string outer;
        std::size_t rings;  // inside the outer circle
    };
    for (const Case& c : {Case{0.0, 1.0, "1.00", 3}, Case{0.2, 0.9, "1.00", 3},
                          Case{0.0, 7.3, "8", 3}, Case{-33.0, 0.0, "0", 3},
                          Case{0.0, 0.0, "1.00", 3},
                          Case{-5.0, 12.0, "15", 3}}) {
        INFO(c.low, " to ", c.high);
        Figure f({.width_mm = 100, .height_mm = 100});
        f.polar(1, 1, 0).plot(Values{0, 1}, Values{c.low, c.high});
        const Sheet s = sheet(f);
        CHECK(texts(s, "number-r").at(0).text == c.outer);
        CHECK(paths(s, "ring").size() == c.rings);
        check_round(s);
    }
}

TEST_CASE("polar: labels do not collide at any size") {
    std::size_t most = 0, fewest = 100;
    for (const double size : {100., 80., 60., 45., 35., 25., 20.}) {
        for (const double scale : {1.0, 0.001, 3.7e8, -40.0}) {
            INFO(size, " mm, values times ", scale);
            Figure f({.width_mm = size, .height_mm = size});
            PolarAxes& ax = f.polar(1, 1, 0);
            Values r;
            for (const double t : turn(90)) {
                r.push_back(scale * std::abs(std::cos(t)));
            }
            ax.plot(turn(90), r);
            const Sheet s = sheet(f);
            check_round(s);
            const std::size_t n = texts(s, "number-r").size();
            most = std::max(most, n);
            fewest = std::min(fewest, n);
            CHECK(texts(s, "label-theta").size() >= 4);
        }
    }
    CHECK(most == 4);
    CHECK(fewest <= 1);
}

TEST_CASE("polar: labels stay apart with a title, legend, many ticks") {
    for (const double size : {80., 40., 35.}) {
        for (const Loc loc : {Loc::Best, Loc::OutsideRight}) {
            INFO(size, " mm");
            Figure f({.width_mm = 1.5 * size, .height_mm = size});
            PolarAxes& ax = f.polar(1, 1, 0);
            ax.plot(turn(90), Values(91, 1.0), {.label = "One"});
            ax.plot(turn(90), Values(91, 0.5), {.label = "Two"});
            Values every10;
            for (int i = 0; i <= 36; ++i) every10.push_back(10.0 * i);
            ax.set_thetaticks_deg(every10);
            ax.set_title("Title");
            ax.legend({.loc = loc});
            const Sheet s = sheet(f);
            check_round(s);
            CHECK(paths(s, "spoke").size() == 36);  // 360 is 0 again
            const auto labels = texts(s, "legend-label");
            REQUIRE(labels.size() == 2);
            const Disc d = disc(s);
            if (loc == Loc::Best) {
                CHECK(labels[0].at.y == labels[1].at.y);
                CHECK(labels[0].at.y < d.centre.y - d.radius);
            } else {
                CHECK(labels[0].at.x > d.centre.x + d.radius);
            }
        }
    }
}

TEST_CASE("polar: lines end at the circle, low values at the centre") {
    Figure f({.width_mm = 80, .height_mm = 80});
    PolarAxes& ax = f.polar(1, 1, 0);
    // Out through the circle along one angle, back along another.
    ax.plot(Values{0, 0, 2, 2}, Values{0, 3, 3, -9});
    ax.set_rlim(0, 1);
    const Sheet s = sheet(f);
    const Disc d = disc(s);
    const auto lines = paths(s, "line");
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].current().x == doctest::Approx(d.centre.x + d.radius));
    CHECK(lines[0].stroke->cap == LineCap::Butt);
    CHECK(lines[1].start.x ==
          doctest::Approx(d.centre.x + d.radius * std::cos(2.0)));
    CHECK(lines[1].current().x == doctest::Approx(d.centre.x));
    CHECK(lines[1].current().y == doctest::Approx(d.centre.y));
}

TEST_CASE("curve: cut_circle keeps the length before each piece") {
    // A line at height 3 through a circle of radius 5: from -4 to 4.
    const auto p = detail::cut_circle({{-10, 3}, {10, 3}, {10, 0}, {0, 0}},
                                      {0, 0}, 5.0);
    REQUIRE(p.size() == 2);
    CHECK(p[0].points.front().x == doctest::Approx(-4));
    CHECK(p[0].points.back().x == doctest::Approx(4));
    CHECK(p[0].before == doctest::Approx(6));
    CHECK(p[1].points.front().x == doctest::Approx(5));
    CHECK(p[1].points.back() == Point{0, 0});
    CHECK(p[1].before == doctest::Approx(28));
    CHECK(detail::cut_circle({{-10, 6}, {10, 6}}, {0, 0}, 5.0).empty());
}

TEST_CASE("ticks: outward goes to the next multiples of a step") {
    const auto a = detail::outward(0.0, 7.3, 4);
    CHECK(a.high == 8.0);
    CHECK(a.steps == 4);
    const auto b = detail::outward(-0.31, 0.3, 4);
    CHECK(b.low == -0.4);
    CHECK(b.high == 0.4);
    CHECK(b.steps == 4);
    CHECK(detail::outward(0.0, 0.3, 3).high == 0.3);  // stays
}

TEST_CASE("polar: ring numbers over the data or behind them") {
    Figure f;
    PolarAxes& ax = f.polar(1, 1, 0);
    ax.plot(turn(90), Values(91, 0.6));
    auto order = [&f](const std::string& tag) {
        const Sheet s = sheet(f);
        std::size_t last = 0;
        for (std::size_t i = 0; i < s.items.size(); ++i) {
            std::visit([&](const auto& item) {
                if (item.tag == tag) last = i;
            }, s.items[i]);
        }
        return last;
    };
    const Sheet before = sheet(f);
    CHECK(order("number-r") > order("line"));
    ax.set_rlabels_above(false);
    CHECK(order("number-r") < order("line"));
    CHECK(order("number-r") > order("ring"));
    // The same numbers in the same places.
    const auto a = texts(before, "number-r"), b = texts(sheet(f), "number-r");
    REQUIRE(a.size() == b.size());
    REQUIRE_FALSE(a.empty());
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK(a[i].text == b[i].text);
        CHECK(a[i].at == b[i].at);
    }
}

TEST_CASE("polar: shares the grid with other panels") {
    Figure f({.width_mm = 160, .height_mm = 70});
    f.subplot(1, 2, 0).plot(Values{0, 1}, Values{0, 1}, {.label = "A"});
    PolarAxes& ax = f.polar(1, 2, 1);
    ax.plot(turn(8), Values(9, 1.0), {.label = "B"});
    f.legend();
    CHECK(&f.polar(1, 2, 1) == &ax);
    const Sheet s = sheet(f);
    CHECK(texts(s, "legend-label").size() == 2);
    CHECK(disc(s).centre.x - disc(s).radius > frame(s).x + frame(s).width);
    check_tidy(s);
    f.subplot(1, 2, 1);
    CHECK(problem(f).find("used twice") != std::string::npos);
}

TEST_CASE("polar: mistakes are named") {
    auto with = [](auto&& fill) {
        Figure f;
        fill(f.polar(1, 1, 0));
        return problem(f);
    };
    CHECK(with([](PolarAxes& a) { a.plot(Values{1, 2}, Values{1}); })
              .find("panel 1, series 1: x has 2") != std::string::npos);
    CHECK(with([](PolarAxes& a) { a.set_rlim(1, 1); }).find("limits") !=
          std::string::npos);
    CHECK(with([](PolarAxes& a) { a.set_rticks({1, 2}, {"a"}); })
              .find("as many labels") != std::string::npos);
    CHECK(with([](PolarAxes& a) { a.set_thetaticks_deg({kNan}); })
              .find("finite") != std::string::npos);
    Figure tiny({.width_mm = 12, .height_mm = 12});
    tiny.polar(1, 1, 0);
    CHECK(problem(tiny).find("too small") != std::string::npos);
    Figure empty;  // no data is no mistake
    empty.polar(1, 1, 0).plot(Values{}, Values{});
    check_round(sheet(empty));
}
