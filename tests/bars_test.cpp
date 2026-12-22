/// @file
/// Bars and histograms. Oracles: sizes worked out by hand, counts made by
/// comparing every value with every edge, and numbers of bins from numpy.

#include "sheet_tools.hpp"

#include "bars.hpp"

#include <cstdint>
#include <random>
#include <utility>

namespace {

using namespace cplotplot;
using namespace sheet_tools;

const std::vector<std::string> kNames{"A", "B", "C"};

/// A drawn bar as a rectangle.
Rect box(const PathItem& p) {
    const Point a = p.start, b = p.segments.at(1).to;
    return {a.x, a.y, b.x - a.x, b.y - a.y};
}

}  // namespace

TEST_CASE("bars: groups share 0.8 of the space, a thin gap between them") {
    Figure f({.width_mm = 160, .height_mm = 90});
    Axes& ax = f.subplot(1, 1, 0);
    ax.bar(kNames, Values{4, 2, 1});
    ax.bar(kNames, Values{3, kNan, 2});
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const auto bars = paths(s, "bar");
    REQUIRE(bars.size() == 5);  // one value is missing
    // The axis runs from -0.6 to 2.6: 0.2 free outside the outer groups.
    const double unit = b.width / 3.2;
    const double gap = 0.7 * kPt;
    const Rect first = box(bars[0]), beside = box(bars[3]);
    CHECK(first.x == doctest::Approx(b.x + 0.2 * unit));
    CHECK(first.width == doctest::Approx(0.4 * unit - 0.5 * gap));
    CHECK(beside.x == doctest::Approx(b.x + 0.6 * unit + 0.5 * gap));
    CHECK(beside.x + beside.width == doctest::Approx(b.x + unit));
    // From exactly zero at the frame, with 5 % above the largest value.
    CHECK(first.y == doctest::Approx(b.y));
    CHECK(first.height == doctest::Approx(b.height / 1.05));
    CHECK(beside.height == doctest::Approx(0.75 * b.height / 1.05));
    CHECK(bars[0].fill == themes::light().cycle[0]);
    CHECK(bars[3].fill == themes::light().cycle[1]);
    // Names below, no grid at them, no line at zero needed.
    REQUIRE(texts(s, "number-x").size() == 3);
    CHECK(texts(s, "number-x")[1].text == "B");
    CHECK(texts(s, "number-x")[1].at.x ==
          doctest::Approx(b.x + 1.6 * unit));
    CHECK(paths(s, "grid-x").empty());
    CHECK_FALSE(paths(s, "grid-y").empty());
    CHECK(paths(s, "zero").empty());
    check_tidy(s);
    ax.grid(true);
    CHECK(paths(sheet(f), "grid-x").size() == 3);
}

TEST_CASE("bars: stacks grow away from zero on both sides") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.bar({"A", "B"}, Values{3, -1});  // two names: not a pair of iterators
    ax.bar({"A", "B"}, Values{-2, -4}, {.stacked = true});
    ax.bar({"A", "B"}, Values{1, 5}, {.stacked = true});
    ax.bar({"A", "B"}, Values{1, 1}, {});
    ax.set_ylim(-10, 10);
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const auto bars = paths(s, "bar");
    REQUIRE(bars.size() == 8);
    const std::vector<std::pair<double, double>> ends{
        {0, 3}, {-1, 0}, {-2, 0}, {-5, -1}, {3, 4}, {0, 5}, {0, 1}, {0, 1}};
    for (std::size_t i = 0; i < 8; ++i) {
        INFO(i);
        const Rect r = box(bars[i]);
        const auto [low, high] = ends[i];
        CHECK(r.y == doctest::Approx(b.y + b.height * (low + 10) / 20));
        CHECK(r.height == doctest::Approx(b.height * (high - low) / 20));
        CHECK(r.x == doctest::Approx(box(bars[i < 6 ? i % 2 : i]).x));
    }
    REQUIRE(paths(s, "zero").size() == 1);
    CHECK(paths(s, "zero")[0].start.y ==
          doctest::Approx(b.y + 0.5 * b.height));
}

TEST_CASE("bars: barh starts at the top, numbers run up") {
    Figure f;
    f.subplot(1, 2, 0).barh(kNames, Values{1, 2, 4});
    f.subplot(1, 2, 1).barh(Values{0, 1, 2}, Values{1, 2, 4});
    const Sheet s = sheet(f);
    const auto bars = paths(s, "bar");
    REQUIRE(bars.size() == 6);
    CHECK(box(bars[0]).y > box(bars[1]).y);
    CHECK(box(bars[3]).y < box(bars[4]).y);
    for (const std::size_t p : {0u, 1u}) {
        const Rect b = frame(s, p), r = box(bars[3 * p + 2]);
        CHECK(r.x == doctest::Approx(b.x));
        CHECK(r.width == doctest::Approx(b.width / 1.05));
        CHECK(r.height == doctest::Approx(0.8 * b.height / 3.2));
    }
    CHECK(paths(s, "grid-y").size() > 0);
    check_tidy(s);
}

TEST_CASE("bars: numbers as positions, any distance and order") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.bar(Values{30, 10, 15}, Values{1, 1, 1});
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    // Steps of 5: bars 4 wide, the axis from 10 - 2 - 1 to 30 + 2 + 1.
    const Rect r = box(paths(s, "bar").at(1));
    CHECK(r.x == doctest::Approx(b.x + b.width * 1.0 / 26.0));
    CHECK(r.width == doctest::Approx(b.width * 4.0 / 26.0));
}

TEST_CASE("bars: on a log scale they stand on the frame") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.bar(kNames, Values{1000, 1, 0});
    ax.set_yscale(Scale::Log);
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const auto bars = paths(s, "bar");
    REQUIRE(bars.size() == 2);  // 0 has no place
    CHECK(box(bars[0]).y == doctest::Approx(b.y));
    // Limits: 0.5 to 1000 and 5 % of these 3.301 decades at both ends.
    const double decades = std::log10(2000.0);
    CHECK(box(bars[1]).height ==
          doctest::Approx(b.height * (std::log10(2.0) + 0.05 * decades) /
                          (1.1 * decades)));
}

TEST_CASE("bars: names turn when they are too long, then thin out") {
    int turned = 0, upright = 0, fewer = 0;
    for (const std::size_t n : {4u, 12u, 40u, 60u, 200u}) {
        std::vector<std::string> names;
        for (std::size_t i = 0; i < n; ++i) {
            names.push_back("Component " + std::to_string(i + 1));
        }
        for (const bool horizontal : {false, true}) {
            INFO(n, " names, horizontal: ", horizontal);
            Figure f({.width_mm = 160, .height_mm = 90});
            Axes& ax = f.subplot(1, 1, 0);
            const Values v(n, 1.0);
            horizontal ? ax.barh(names, v) : ax.bar(names, v);
            ax.set_xlabel("x");
            ax.set_ylabel("y");
            const Sheet s = sheet(f);
            check_tidy(s);
            const auto t = texts(s, horizontal ? "number-y" : "number-x");
            REQUIRE_FALSE(t.empty());
            CHECK(t[0].text == names[0]);
            if (horizontal) continue;
            turned += t[0].angle_deg == 45.0;
            upright += t[0].angle_deg == 90.0;
            fewer += t.size() < n;
        }
    }
    CHECK(turned == 1);
    CHECK(upright == 3);
    CHECK(fewer == 2);
}

TEST_CASE("bars: a legend shows patches, also below the panel") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.bar(kNames, Values{1, 2, 3}, {.label = "First", .opacity = 0.5});
    ax.bar(kNames, Values{1, 2, 3}, {.label = "Second"});
    ax.plot(Values{0, 1, 2}, Values{1, 1, 1}, {.label = "Line"});
    ax.set_xlabel("Kind");
    ax.legend({.loc = Loc::OutsideBelow});
    const Sheet s = sheet(f);
    CHECK(paths(s, "legend-patch").size() == 2);
    CHECK(paths(s, "legend-patch")[0].fill->a == 128);
    CHECK(paths(s, "legend-line").size() == 1);
    for (const TextItem& t : texts(s, "legend-label")) {
        CHECK(bounds(t).y + bounds(t).height <
              bounds(texts(s, "label-x").at(0)).y);
        CHECK(t.at.y == texts(s, "legend-label")[0].at.y);  // one row
    }
    check_tidy(s);
}

TEST_CASE("bars: mistakes are named") {
    auto with = [](auto&& fill) {
        Figure f;
        fill(f.subplot(1, 1, 0));
        return problem(f);
    };
    const Values one{1, 2, 3};
    CHECK(with([&](Axes& a) { a.bar(kNames, Values{1}); })
              .find("3 bar positions and 1 values") != std::string::npos);
    CHECK(with([&](Axes& a) {
              a.bar(kNames, one);
              a.bar({"A", "B", "D"}, one, {.label = "Other"});
          }).find("series 2 (\"Other\"): all bars of a panel need the same") !=
          std::string::npos);
    CHECK(with([&](Axes& a) {
              a.bar(kNames, one);
              a.barh(kNames, one);
          }).find("do not go together") != std::string::npos);
    CHECK(with([&](Axes& a) { a.bar(kNames, one, {.width = 1.5}); })
              .find("width") != std::string::npos);
    CHECK(with([&](Axes& a) {
              a.bar(kNames, one);
              a.bar(kNames, one, {.stacked = true});
              a.set_yscale(Scale::Log);
          }).find("stacked bars need a linear axis") != std::string::npos);
    CHECK(with([&](Axes& a) {
              a.bar(kNames, one);
              a.set_xscale(Scale::Log);
          }).find("along their positions") != std::string::npos);
    CHECK(with([&](Axes& a) { a.axvline(kNan); }).find("finite") !=
          std::string::npos);
    CHECK(with([&](Axes& a) { a.hist(one, {.bins = {.count = -1}}); })
              .find("number of bins") != std::string::npos);
    // Nothing to draw is no mistake.
    Figure f;
    f.subplot(1, 3, 0).bar(std::vector<std::string>{}, Values{});
    f.subplot(1, 3, 1).bar(kNames, Values{0, 0, 0});
    f.subplot(1, 3, 2).hist(Values{});
    CHECK(paths(sheet(f), "bar").empty());
}

TEST_CASE("histogram: a value on an edge belongs to the bin above it") {
    // The decimals are the doubles closest to the edges 0.1, 0.2, ...
    const Values edge{0.0, 0.1, 0.2, 0.3, 0.4, 0.5,
                      0.6, 0.7, 0.8, 0.9, 1.0};
    const Bins ten{.count = 10, .range = std::pair{0.0, 1.0}};
    const auto on = histogram(edge, ten);
    REQUIRE(on);
    CHECK(on->edges == edge);
    CHECK(on->counts ==
          std::vector<std::int64_t>{1, 1, 1, 1, 1, 1, 1, 1, 1, 2});
    Values under, over;
    for (const double v : edge) {
        under.push_back(std::nextafter(v, -1.0));
        over.push_back(std::nextafter(v, 2.0));
    }
    const auto a = histogram(under, ten), b = histogram(over, ten);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a->counts == std::vector<std::int64_t>(10, 1));
    CHECK(a->below == 1);
    CHECK(b->counts == std::vector<std::int64_t>(10, 1));
    CHECK(b->above == 1);
    const auto rest = histogram(
        Values{kNan, std::numeric_limits<double>::infinity(), 0.5}, ten);
    REQUIRE(rest);
    CHECK(rest->not_finite == 2);
}

TEST_CASE("histogram: counts match an independent count") {
    std::mt19937 random(11);
    for (int round = 0; round < 200; ++round) {
        // Values and edges are whole numbers of 1/1024: exact in a double.
        std::vector<std::int64_t> v, e{static_cast<int>(random() % 50)};
        for (int i = 0; i < 300; ++i) {
            v.push_back(static_cast<int>(random() % 1024));
        }
        while (e.size() < 12) {
            e.push_back(e.back() + 1 + static_cast<int>(random() % 80));
        }
        for (const std::int64_t x : e) v.push_back(x);
        std::vector<std::int64_t> expected(e.size() - 1, 0);
        std::int64_t below = 0, above = 0;
        for (const std::int64_t x : v) {
            below += x < e.front();
            above += x > e.back();
            for (std::size_t k = 0; k + 1 < e.size(); ++k) {
                const bool last = k + 2 == e.size();
                expected[k] += x >= e[k] && (x < e[k + 1] ||
                                             (last && x == e[k + 1]));
            }
        }
        auto real = [](const std::vector<std::int64_t>& in) {
            Values out;
            for (const auto x : in) {
                out.push_back(static_cast<double>(x) / 1024.0);
            }
            return out;
        };
        const auto h = histogram(real(v), {.edges = real(e)});
        REQUIRE(h);
        CHECK(h->counts == expected);
        CHECK(h->below == below);
        CHECK(h->above == above);
    }
}

TEST_CASE("histogram: the automatic number of bins is numpy's") {
    // len(numpy.histogram_bin_edges(v, "auto")) - 1, numpy 2.5.3
    Values v, w;
    for (int i = 0; i < 1000; ++i) v.push_back((i * i % 101) / 7.0);
    for (int i = 0; i < 1009; ++i) {
        const double x = i * 37 % 1009;
        w.push_back(x * x * x / 1e6);
    }
    const Values u{0.1, 0.2, 0.4, 0.8, 1.6};
    CHECK(histogram(v)->counts.size() == 11);
    CHECK(histogram(w)->counts.size() == 13);
    CHECK(histogram(u)->counts.size() == 4);
    CHECK(histogram(Values{2.5, 2.5, 2.5})->counts ==
          std::vector<std::int64_t>{3});
    // An outlier does not make millions of bins.
    v.push_back(1e9);
    CHECK(histogram(v)->counts.size() == 200);
}

TEST_CASE("histogram: whole numbers get bins of whole width") {
    // Sturges asks for 5 bins, 9 / 5 rounded up is 2.
    const auto h = histogram(Values{0, 1, 2, 3, 4, 5, 6, 7, 8, 9});
    REQUIRE(h);
    CHECK(h->edges == Values{-0.5, 1.5, 3.5, 5.5, 7.5, 9.5});
    CHECK(h->counts == std::vector<std::int64_t>{2, 2, 2, 2, 2});
    CHECK(histogram(Values{0, 0, 1, 1, 1})->edges == Values{-0.5, 0.5, 1.5});
}

TEST_CASE("histogram: bins that cannot be used") {
    const Values v{1, 2};
    for (const Bins& bad :
         {Bins{.count = -1}, Bins{.count = 2'000'000}, Bins{.edges = {1.0}},
          Bins{.edges = {1.0, 1.0}}, Bins{.edges = {0.0, kNan}},
          Bins{.edges = {0.0, kNan, 1.0}},
          Bins{.count = 3, .edges = {0.0, 1.0}},
          Bins{.range = std::pair{1.0, 0.0}},
          Bins{.range = std::pair{0.0, kNan}}}) {
        const auto h = histogram(v, bad);
        REQUIRE_FALSE(h);
        CHECK(h.error().code == code::kBinsInvalid);
    }
    CHECK_FALSE(histogram(Values{1.0, std::nextafter(1.0, 2.0)},
                          {.count = 10}));
    CHECK_FALSE(histogram(Values{-1.7e308, 1.7e308}, {.count = 10}));
}

TEST_CASE("hist: common bins, area 1, opacity, outline") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.hist(Values{0, 1}, {.bins = {.count = 4}, .density = true});
    ax.hist(Values{2, 4}, {.bins = {.count = 4}});
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const auto bars = paths(s, "bar");
    REQUIRE(bars.size() == 4);
    // Both use 0 1 2 3 4: 0 | 1 have a density of 1/2, 2 | 4 count 1.
    const double unit = b.width / 4.4, gap = 0.7 * kPt;
    const std::vector<double> left{0, 1, 2, 3}, high{0.5, 0.5, 1, 1};
    for (std::size_t i = 0; i < 4; ++i) {
        const Rect r = box(bars[i]);
        CHECK(r.x == doctest::Approx(b.x + (left[i] + 0.2) * unit +
                                     0.5 * gap));
        CHECK(r.width == doctest::Approx(unit - gap));
        CHECK(r.height == doctest::Approx(high[i] * b.height / 1.05));
        CHECK(bars[i].fill->a == 153);
    }
    Figure g;
    g.subplot(1, 1, 0).hist(Values{0, 1, 4},
                            {.bins = {.count = 4}, .style = HistStyle::Step});
    const auto lines = paths(sheet(g), "line");
    REQUIRE(lines.size() == 2);  // the bin from 2 to 3 is empty
    CHECK(lines[0].start.y == doctest::Approx(lines[0].current().y));
    CHECK(paths(sheet(g), "bar").empty());
}

TEST_CASE("axvline, axhline: place, limits, texts apart") {
    Figure f({.width_mm = 120, .height_mm = 80});
    Axes& ax = f.subplot(1, 1, 0);
    ax.plot(Values{0, 1}, Values{0, 1});
    ax.axvline(2, {.text = "at the right"});
    ax.axvline(1.99, {.text = "close to it"});
    ax.axvline(1.0, {.label = "One", .dash = Dash::dashed()});
    ax.axhline(3, {.text = "top"});
    ax.legend();
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const auto lines = paths(s, "line");
    REQUIRE(lines.size() == 5);
    // The limits reach from -0.1 to 2.1 and from -0.15 to 3.15.
    CHECK(lines[1].start.x == doctest::Approx(b.x + b.width * 2.1 / 2.2));
    CHECK(lines[1].start.y == doctest::Approx(b.y + b.height));
    CHECK(lines[1].current().y == doctest::Approx(b.y));
    CHECK(lines[4].start.y == doctest::Approx(b.y + b.height * 3.15 / 3.3));
    CHECK(lines[1].stroke->color == themes::light().muted);
    REQUIRE(texts(s, "rule-text").size() == 3);
    for (const TextItem& t : texts(s, "rule-text")) {
        const Rect r = bounds(t);
        CHECK(r.x >= b.x);
        CHECK(r.x + r.width <= b.x + b.width);
        CHECK(r.y + r.height <= b.y + b.height);
    }
    check_tidy(s);
}
