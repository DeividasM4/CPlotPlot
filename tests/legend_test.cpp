/// @file
/// Legends that must stay on the page, the automatic place inside a panel,
/// and what else depends on the final place of a panel. Oracles: sizes from
/// the font size (a legend line is 1.5 high, with 0.5 around all of them)
/// and points along the drawn lines, checked against the legend's rectangle.

#include <cplotplot/cplotplot.hpp>

#include "sheet_tools.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;
using namespace sheet_tools;

std::vector<LegendEntry> entries(int n, const std::string& text = "Entry ") {
    std::vector<LegendEntry> out;
    for (int i = 0; i < n; ++i) {
        out.push_back({.label = text + std::to_string(i + 1)});
    }
    return out;
}

/// Number of columns of the only legend.
std::size_t columns(const Sheet& s) {
    std::set<long> x;
    for (const TextItem& t : texts(s, "legend-label")) {
        x.insert(std::lround(1000 * t.at.x));
    }
    return x.size();
}

/// Everything on the page, or an error that names the legend.
bool drawn_whole(const Figure& f) {
    const auto s = f.to_sheet();
    if (!s) {
        INFO(s.error().message);
        CHECK(s.error().code == code::kFigureInvalid);
        CHECK((s.error().message.find("legend") != std::string::npos ||
               s.error().message.find("too small") != std::string::npos));
        return false;
    }
    check_tidy(*s);
    return true;
}

/// The background of the legend inside the panel.
Rect inside(const Sheet& s) {
    const auto p = paths(s, "legend");
    REQUIRE(p.size() == 1);
    const Point a = p[0].start, b = p[0].segments.at(1).to;
    return {a.x, a.y, b.x - a.x, b.y - a.y};
}

/// Whether a line comes into a rectangle, from points close to each other.
bool covers(const Rect& r, const PathItem& line) {
    Point last = line.start;
    for (const Segment& s : line.segments) {
        for (int i = 0; i <= 200; ++i) {
            const double t = i / 200.0;
            const double x = last.x + t * (s.to.x - last.x);
            const double y = last.y + t * (s.to.y - last.y);
            if (x > r.x && x < r.x + r.width && y > r.y &&
                y < r.y + r.height) {
                return true;
            }
        }
        last = s.to;
    }
    return false;
}

double bell(double v, double at, double width) {
    const double q = (v - at) / width;
    return std::exp(-0.5 * q * q);
}

struct Curve {
    Values x, y;
};
Curve curve(const std::function<double(double)>& f, int n = 401) {
    Curve c;
    for (int i = 0; i < n; ++i) {
        c.x.push_back(2.0 * i / (n - 1) - 1.0);
        c.y.push_back(f(c.x.back()));
    }
    return c;
}

}  // namespace

TEST_CASE("legend: beside a panel, more columns instead of a cut") {
    // One column of 16 is (16 x 1.5 + 0.5) x 8 pt = 69.1 mm high.
    auto make = [](double height, int columns) {
        Figure f({.width_mm = 150, .height_mm = height});
        f.subplot(1, 1, 0).legend({.loc = Loc::OutsideRight,
                                   .columns = columns,
                                   .entries = entries(16)});
        return f;
    };
    const Sheet high = sheet(make(80, 0));
    CHECK(columns(high) == 1);
    check_tidy(high);
    const Sheet low = sheet(make(66, 0));
    CHECK(columns(low) == 2);
    CHECK(texts(low, "legend-label").size() == 16);
    check_tidy(low);
    // Two columns of 8 lines are 35.3 mm, three of 6 lines 26.8 mm.
    CHECK(columns(sheet(make(34, 0))) == 3);
    // What the user asked for is not changed, but it is not cut either.
    const std::string p = problem(make(66, 1));
    CHECK(p.find("panel 1: the legend beside it is too high") == 0);
    CHECK(sheet(make(66, 2)).items.size() == low.items.size());
}

TEST_CASE("legend: whole or an error, for many sizes and panels") {
    int whole = 0, refused = 0;
    auto count = [&](const Figure& f) { ++(drawn_whole(f) ? whole : refused); };
    for (const Loc loc : {Loc::OutsideRight, Loc::OutsideBelow, Loc::Best,
                          Loc::LowerLeft}) {
        for (const int n : {1, 7, 18, 40}) {
            for (const double height : {40.0, 55.0, 90.0}) {
                for (const double width : {60.0, 120.0}) {
                    INFO("place ", static_cast<int>(loc), ", ", n,
                         " entries, ", width, " x ", height);
                    const LegendOptions legend{.loc = loc,
                                               .entries = entries(n)};
                    Figure one({.width_mm = width, .height_mm = height});
                    Axes& ax = one.subplot(1, 1, 0);
                    ax.set_title("Title");
                    ax.set_xlabel("x");
                    ax.legend(legend);
                    count(one);

                    // Two rows in 40 mm are too low for their numbers.
                    Figure rows({.width_mm = width,
                                 .height_mm = std::max(height, 60.0)});
                    AxesGrid g = rows.subplots(2, 1);
                    g[0].legend(legend);
                    g[0].set_xlabel("x");
                    g[1].set_title("Lower");
                    count(rows);

                    Figure equal({.width_mm = width, .height_mm = height});
                    Axes& square = equal.subplot(1, 2, 0);
                    square.set_aspect(Aspect::Equal);
                    square.legend(legend);
                    equal.subplot(1, 2, 1).set_ylabel("y");
                    count(equal);

                    Figure round({.width_mm = width, .height_mm = height});
                    PolarAxes& p = round.polar(1, 1, 0);
                    p.plot(Values{0, 1}, Values{1, 2});
                    p.legend(legend);
                    if (loc == Loc::LowerLeft) {
                        // Covers ring numbers, which check_tidy() forbids.
                        const auto s = round.to_sheet();
                        if (s) CHECK(images(*s, "none").empty());
                    } else {
                        count(round);
                    }
                }
            }
        }
    }
    CHECK(whole > 100);
    CHECK(refused > 20);
}

TEST_CASE("legend: inside, more columns or an error") {
    // Ten lines are 43.7 mm, two columns of five 22.6 mm.
    Figure f({.width_mm = 120, .height_mm = 45});
    f.subplot(1, 1, 0).legend({.entries = entries(10)});
    const Sheet s = sheet(f);
    CHECK(columns(s) == 2);
    const Rect r = inside(s), b = frame(s);
    CHECK(r.y >= b.y);
    CHECK(r.y + r.height <= b.y + b.height);

    Figure g({.width_mm = 50, .height_mm = 45});
    g.subplot(1, 1, 0).legend({.entries = entries(1, std::string(40, 'm'))});
    CHECK(problem(g).find("larger than the panel") != std::string::npos);
}

TEST_CASE("legend: below, wider than the page is an error") {
    const std::vector<LegendEntry> wide = entries(1, std::string(60, 'm'));
    Figure f({.width_mm = 100, .height_mm = 60});
    f.subplot(1, 1, 0).legend({.loc = Loc::OutsideBelow, .entries = wide});
    CHECK_FALSE(drawn_whole(f));
    Figure g({.width_mm = 100, .height_mm = 60});
    g.subplot(1, 1, 0);
    g.legend({.entries = wide});
    CHECK(problem(g).find("wider than the page") != std::string::npos);
    g.legend({.columns = 12, .entries = entries(12)});
    CHECK(problem(g).find("wider than the page") != std::string::npos);
    g.legend({.entries = entries(12)});
    CHECK(drawn_whole(g));
}

TEST_CASE("legend: finds a free place away from the usual nine") {
    // Three hills; under the middle one is room, but not in its middle.
    const Curve hills = curve([](double v) { return bell(v, 0.2, 0.3); });
    const Curve sides = curve([](double v) {
        return bell(v, -0.95, 0.1) + bell(v, 0.95, 0.1);
    });
    Figure f({.width_mm = 85, .height_mm = 58});
    Axes& ax = f.subplot(1, 1, 0);
    ax.plot(hills.x, hills.y, {.label = "Middle"});
    ax.plot(sides.x, sides.y, {.label = "Sides"});
    ax.legend();
    const Sheet s = sheet(f);
    for (const PathItem& line : paths(s, "line")) {
        CHECK_FALSE(covers(inside(s), line));
    }
    // A long line between two points far outside the legend counts, too.
    Figure g;
    Axes& bx = g.subplot(1, 1, 0);
    bx.plot(Values{0, 1, 2, 3}, Values{0, 0.93, 0.93, 0}, {.label = "Line"});
    bx.legend();
    const Sheet t = sheet(g);
    CHECK_FALSE(covers(inside(t), paths(t, "line").at(0)));
}

TEST_CASE("legend: without a free place it leaves the peak in view") {
    // Noise at both sides; the peak leaves the least line to cover, most
    // of all at its top.
    const Curve peak = curve([](double v) { return bell(v, 0.0, 0.05); });
    const Curve noise = curve([](double v) {
        return std::abs(v) < 0.3 ? kNan : 0.5 + 0.5 * std::sin(160.0 * v);
    });
    Figure f({.width_mm = 85, .height_mm = 58});
    Axes& ax = f.subplot(1, 1, 0);
    ax.plot(peak.x, peak.y, {.label = "Peak"});
    ax.plot(noise.x, noise.y, {.label = "Noise"});
    ax.legend();
    const Sheet s = sheet(f);
    const Rect r = inside(s), b = frame(s);
    // Limits -0.05 .. 1.05 in y, the peak in the middle of the panel.
    const Point top{b.x + 0.5 * b.width, b.y + b.height * 1.05 / 1.1};
    CHECK_FALSE((top.x >= r.x && top.x <= r.x + r.width && top.y >= r.y &&
                 top.y <= r.y + r.height));
    // Still inside, and not in the noise with its many lines.
    CHECK(r.x > b.x + 0.3 * b.width);
    CHECK(r.x + r.width < b.x + 0.7 * b.width);
}

TEST_CASE("title: in line with an equally scaled panel in a wide cell") {
    for (const bool panel_title : {true, false}) {
        Figure f({.width_mm = 160, .height_mm = 60});
        AxesGrid g = f.subplots(1, 2);
        for (std::size_t k = 0; k < 2; ++k) {
            g[k].set_xlim(0, 1);
            g[k].set_ylim(0, 1);
            g[k].set_aspect(Aspect::Equal);
            if (panel_title) g[k].set_title("Panel");
        }
        f.suptitle("Figure");
        const Sheet s = sheet(f);
        CHECK(frame(s).x > 15.0);  // well inside its cell
        CHECK(texts(s, "suptitle").at(0).at.x ==
              doctest::Approx(frame(s).x));
        check_tidy(s);
    }
}

TEST_CASE("grid: equal panels with an empty cell and a legend below") {
    for (const double width : {90.0, 160.0, 250.0}) {
        for (const double height : {80.0, 110.0, 200.0}) {
            for (int empty = 0; empty < 4; ++empty) {
                INFO(width, " x ", height, " without ", empty);
                Figure f({.width_mm = width, .height_mm = height});
                for (int k = 0; k < 4; ++k) {
                    if (k == empty) continue;
                    Axes& ax = f.subplot(2, 2, k);
                    ax.plot(Values{-1, 1}, Values{-1, 1}, {.label = "Up"});
                    ax.set_aspect(Aspect::Equal);
                    ax.set_title("Panel");
                    ax.set_xlabel("x");
                    ax.set_ylabel("y");
                }
                f.legend();
                f.suptitle("Title");
                f.note("Note");
                const Sheet s = sheet(f);
                check_tidy(s);
                // Equal sizes, and at least the gap of 8 pt between the
                // label of one row and the title of the next.
                CHECK(frame(s, 1).width == doctest::Approx(frame(s, 0).width));
                CHECK(frame(s, 2).width == doctest::Approx(frame(s, 0).width));
                const auto titles = texts(s, "title");
                const auto labels = texts(s, "label-x");
                CHECK(bounds(labels.at(0)).y -
                          bounds(titles.at(2)).y - bounds(titles.at(2)).height
                      >= 8 * kPt - 1e-6);
            }
        }
    }
}

TEST_CASE("ticks: a short axis has two or three, never a lone 0.000") {
    Theme large = themes::light();
    large.tick_size_pt = 14;
    Figure f({.width_mm = 70, .height_mm = 60, .theme = large});
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_xlim(-0.047, 0.047);
    ax.set_ylim(-0.047, 0.047);
    Sheet s = sheet(f);
    std::vector<std::string> shown;
    for (const TextItem& t : texts(s, "number-x")) shown.push_back(t.text);
    CHECK(shown == std::vector<std::string>{"−0.04", "0.00", "0.04"});
    check_tidy(s);
    // Without room for two, a lone zero is just that.
    Figure g({.width_mm = 42, .height_mm = 60, .theme = large});
    Axes& bx = g.subplot(1, 1, 0);
    bx.set_xlim(-0.047, 0.047);
    s = sheet(g);
    REQUIRE(texts(s, "number-x").size() == 1);
    CHECK(texts(s, "number-x")[0].text == "0");
    check_tidy(s);
}
