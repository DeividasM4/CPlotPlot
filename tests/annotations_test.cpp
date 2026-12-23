/// @file
/// Title and note of a figure, bands, hollow markers and turned ticks.
/// Oracles: positions from the theme's sizes and the font's widths, areas of
/// simple shapes worked out by hand, and figures without the new parts.

#include <cplotplot/cplotplot.hpp>

#include "sheet_tools.hpp"
#include "wrap.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;
using namespace sheet_tools;

const double kInf = std::numeric_limits<double>::infinity();
constexpr double kCap = 1493.0 / 2048.0;

double text_width(const std::string& s, double pt,
                  FontWeight weight = FontWeight::Regular) {
    return *text_width_mm(s, pt * kPt, weight);
}

/// Place of the first item with a tag in the drawing order.
std::size_t order(const Sheet& s, const std::string& tag) {
    for (std::size_t i = 0; i < s.items.size(); ++i) {
        const std::string t =
            std::visit([](const auto& item) { return item.tag; }, s.items[i]);
        if (t == tag) return i;
    }
    FAIL("nothing is drawn as ", tag);
    return 0;
}

/// The rectangle of a filled area.
Rect box(const PathItem& p) {
    return {p.start.x, p.start.y, p.segments.at(1).to.x - p.start.x,
            p.segments.at(1).to.y - p.start.y};
}

/// The one band of a figure as shares of its panel: from, to.
std::pair<double, double> share(const Figure& f, bool horizontal = false) {
    const Sheet s = sheet(f);
    const auto b = paths(s, "band");
    REQUIRE(b.size() == 1);
    const Rect r = box(b[0]), a = frame(s);
    if (horizontal) {
        CHECK(r.x == doctest::Approx(a.x));
        CHECK(r.width == doctest::Approx(a.width));
        return {(r.y - a.y) / a.height, (r.y + r.height - a.y) / a.height};
    }
    CHECK(r.y == doctest::Approx(a.y));
    CHECK(r.height == doctest::Approx(a.height));
    return {(r.x - a.x) / a.width, (r.x + r.width - a.x) / a.width};
}

/// Area of one marker in pt^2, and its extent.
struct Shape {
    double area, width, height;
};
Shape measure(Marker marker, bool hollow, double size_pt) {
    Figure f;
    f.subplot(1, 1, 0).scatter(Values{0}, Values{0},
                               {.marker = marker, .marker_size_pt = size_pt,
                                .hollow = hollow});
    MarkerItem m = markers(sheet(f), "points").at(0);
    m.at = {{30, 30}};
    m.clip.reset();
    // 20 pixels per pt.
    const Image im = *render_image({60, 60, {m}}, 1440);
    double sum = 0.0;
    int x0 = im.width, x1 = -1, y0 = im.height, y1 = -1;
    for (int y = 0; y < im.height; ++y) {
        for (int x = 0; x < im.width; ++x) {
            const int a = im.at(x, y).a;
            sum += a;
            if (a < 128) continue;
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
            y0 = std::min(y0, y);
            y1 = std::max(y1, y);
        }
    }
    return {sum / 255.0 / 400.0, (x1 - x0 + 1) / 20.0, (y1 - y0 + 1) / 20.0};
}

}  // namespace

TEST_CASE("wrap: lines, words and characters") {
    using detail::split_lines;
    using detail::wrap_lines;
    using Lines = std::vector<std::string>;
    CHECK(split_lines("").empty());
    CHECK(split_lines(" \n \r\n ").empty());
    CHECK(split_lines("a\n\n b \r\nc\n\n") == Lines{"a", "", " b ", "c"});

    auto wrap = [](const std::string& s, double width) {
        return wrap_lines(split_lines(s), 8 * kPt, FontWeight::Regular,
                          width);
    };
    const double two = text_width("one two", 8);
    CHECK(wrap("one two three", two) == Lines{"one two", "three"});
    CHECK(wrap("one two three", 0.999 * two) == Lines{"one", "two", "three"});
    CHECK(wrap("one\ntwo", 100.0) == Lines{"one", "two"});
    // A word without room is cut between characters, never inside one.
    const double four = text_width("µµµµ", 8);
    CHECK(wrap("a µµµµµµµµµ b", four) == Lines{"a", "µµµµ", "µµµµ", "µ b"});
    // A line of one character at least.
    CHECK(wrap("ab", 0.01) == Lines{"a", "b"});
    // Blanks inside a line stay.
    CHECK(wrap("  a  b", 100.0) == Lines{"  a  b"});
}

TEST_CASE("title: takes its room from the panels, above their titles") {
    Figure f({.width_mm = 100, .height_mm = 60});
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_title("Panel");
    f.suptitle("Figure");
    const Sheet s = sheet(f);
    CHECK(s.height_mm == 60.0);
    const Rect b = frame(s);
    // Page edge 3, capital of 12 pt, gap 9; then as without: 10 pt and 7.
    CHECK(60 - b.y - b.height ==
          doctest::Approx(kPt * (3 + 12 * kCap + 9 + 10 * kCap + 7)));
    const auto t = texts(s, "suptitle");
    REQUIRE(t.size() == 1);
    CHECK(t[0].at.x == doctest::Approx(b.x));
    CHECK(t[0].at.x == doctest::Approx(texts(s, "title").at(0).at.x));
    CHECK(t[0].at.y == doctest::Approx(60 - kPt * (3 + 12 * kCap)));
    CHECK(t[0].size_mm == doctest::Approx(12 * kPt));
    CHECK(t[0].weight == FontWeight::Bold);
    check_tidy(s);
}

TEST_CASE("title: moves left and is broken when it is wide") {
    Figure f({.width_mm = 100, .height_mm = 60});
    f.subplot(1, 1, 0).set_ylabel("y");
    // Wider than the panel, not than the page.
    std::string text = "W";
    while (text_width(text + "W", 12, FontWeight::Bold) < 100 - 6 * kPt) {
        text += "W";
    }
    f.suptitle(text);
    Sheet s = sheet(f);
    CHECK(texts(s, "suptitle").size() == 1);
    check_tidy(s);
    f.suptitle(text + " and\nmore");
    s = sheet(f);
    const auto lines = texts(s, "suptitle");
    REQUIRE(lines.size() == 3);
    CHECK(lines[1].text == "and");
    CHECK(lines[0].at.y - lines[2].at.y == doctest::Approx(2.7 * 12 * kPt));
    check_tidy(s);
}

TEST_CASE("note: the page grows and nothing else changes") {
    auto make = [](const std::string& note) {
        Figure f({.width_mm = 100, .height_mm = 60});
        AxesGrid g = f.subplots(1, 2);
        g[0].plot(Values{0, 1}, Values{0, 1}, {.label = "a"});
        g[1].set_xlabel("x");
        f.legend();
        f.suptitle("Title");
        f.note(note);
        return f;
    };
    const Sheet plain = sheet(make(""));
    const std::string words =
        "Some words that do not all fit into one line of a page that is one "
        "hundred millimetres wide.\nA new line.";
    const Sheet noted = sheet(make(words));
    const auto lines = texts(noted, "note");
    REQUIRE(lines.size() == 3);
    CHECK(lines[2].text == "A new line.");
    // Gap 7, capital, two steps of 1.35 lines, what hangs below.
    const double more = kPt * (7 + 8 * (kCap + 2 * 1.35 + 0.236));
    CHECK(noted.height_mm == doctest::Approx(60 + more));
    CHECK(bounds(lines[2]).y == doctest::Approx(3 * kPt));
    for (const TextItem& t : lines) {
        CHECK(t.at.x == doctest::Approx(3 * kPt));
        CHECK(text_width(t.text, 8) <= 100 - 6 * kPt);
        CHECK(t.color == themes::light().muted);
    }
    const auto before = texts(plain), after = texts(noted);
    REQUIRE(after.size() == before.size() + 3);
    for (std::size_t i = 0; i < before.size(); ++i) {
        CHECK(after[i].text == before[i].text);
        CHECK(after[i].at.x == doctest::Approx(before[i].at.x));
        CHECK(after[i].at.y == doctest::Approx(before[i].at.y + more));
    }
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(frame(noted, i).width == doctest::Approx(frame(plain, i).width));
        CHECK(frame(noted, i).height ==
              doctest::Approx(frame(plain, i).height));
    }
    // The background covers the whole page.
    CHECK(box(paths(noted, "background").at(0)).height == noted.height_mm);
    check_tidy(noted);

    // A blank note is none, to the byte.
    CHECK(*make(" \n ").to_svg() == *make("").to_svg());
}

TEST_CASE("title and note: every kind of panel, both themes, small and "
          "large") {
    const std::string long_text =
        "Each panel keeps its own title, the legend stays above this note, "
        "and the note is broken at the width of the page.\nEnd.";
    for (const Theme& theme : {themes::light(), themes::dark()}) {
        for (const double width : {90.0, 170.0}) {
            INFO("width ", width);
            Figure flat({.width_mm = width, .height_mm = 90, .theme = theme});
            AxesGrid g = flat.subplots(2, 2, {.share_x = true,
                                              .share_y = true});
            for (std::size_t i = 0; i < 4; ++i) {
                g[i].plot(Values{0, 2}, Values{0, 1}, {.label = "Line"});
                g[i].set_title("Panel");
                g[i].set_aspect(Aspect::Equal);
            }
            g[2].set_xlabel("x");
            flat.legend();
            flat.suptitle("A title for the whole figure above all panels");
            flat.note(long_text);
            const Sheet s = sheet(flat);
            check_tidy(s);
            // Order down the page: titles, frames, legend, note.
            CHECK(texts(s, "suptitle").back().at.y >
                  texts(s, "title")[0].at.y + 10 * kPt * kCap);
            CHECK(texts(s, "legend-label")[0].at.y >
                  texts(s, "note")[0].at.y + 8 * kPt);
            CHECK(flat.to_pdf().has_value());

            Figure round({.width_mm = width, .height_mm = 90,
                          .theme = theme});
            PolarAxes& p = round.polar(1, 2, 0);
            p.plot(Values{0, 1, 2}, Values{1, 2, 3}, {.label = "Line"});
            p.set_title("Round");
            Axes3D& q = round.axes3d(1, 2, 1);
            q.plot_surface(Values{0, 1}, Values{0, 1}, Values{0, 1, 2, 3});
            q.set_title("Space");
            round.legend();
            round.suptitle("A title for the whole figure");
            round.note(long_text);
            check_tidy(sheet(round));
        }
    }
    // Without any panel they still have a place.
    Figure empty;
    empty.suptitle("Title");
    empty.note("Note");
    const Sheet s = sheet(empty);
    CHECK(texts(s, "suptitle").at(0).at.x == doctest::Approx(3 * kPt));
    check_tidy(s);
}

TEST_CASE("title and note: what cannot be written is reported") {
    Figure f;
    f.note("tab\there");
    REQUIRE_FALSE(f.to_sheet().has_value());
    CHECK(f.to_sheet().error().code == code::kTextInvalid);
    CHECK(f.to_sheet().error().message.starts_with("note"));
    f.note("fine");
    f.suptitle("\xFF");
    REQUIRE_FALSE(f.to_sheet().has_value());
    CHECK(f.to_sheet().error().message.starts_with("figure title"));
    // A title that leaves no room.
    Figure low({.width_mm = 100, .height_mm = 25});
    low.subplot(1, 1, 0);
    CHECK(low.to_sheet().has_value());
    low.suptitle("a\nb\nc\nd");
    CHECK(problem(low).find("too small") != std::string::npos);
}

TEST_CASE("bands: place, look, order") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_xlim(0, 10);
    ax.set_ylim(0, 4);
    ax.axvspan(6, 2);  // any order
    CHECK(share(f).first == doctest::Approx(0.2));
    CHECK(share(f).second == doctest::Approx(0.6));
    Color grey = themes::light().muted;
    grey.a = 51;  // 20 %
    CHECK(paths(sheet(f), "band")[0].fill == grey);

    Figure g;
    Axes& all = g.subplot(1, 1, 0);
    all.imshow(Values{1, 2, 3, 4}, 2, 2);
    all.grid(true);
    all.bar(Values{0, 1}, Values{1, 1});
    all.plot(Values{0, 1}, Values{0, 1});
    all.axhspan(0, 1, {.label = "Band", .color = Color{1, 2, 3},
                       .opacity = 1.0});
    all.legend();
    const Sheet s = sheet(g);
    CHECK(order(s, "image") < order(s, "band"));
    CHECK(order(s, "band") < order(s, "grid-x"));
    CHECK(order(s, "band") < order(s, "bar"));
    CHECK(order(s, "band") < order(s, "line"));
    CHECK(paths(s, "legend-patch").at(0).fill == Color{1, 2, 3});
    CHECK(texts(s, "legend-label").at(0).text == "Band");
    // A band takes no colour of the cycle: the bars have the first one.
    CHECK(paths(s, "bar").at(0).fill == themes::light().cycle[0]);
    check_tidy(s);
}

TEST_CASE("bands: automatic limits") {
    // Data 0..10 alone: -0.5..10.5.
    auto with = [](double first, double last) {
        Figure f;
        Axes& ax = f.subplot(1, 1, 0);
        ax.plot(Values{0, 10}, Values{0, 1});
        ax.axvspan(first, last);
        return f;
    };
    // Two ends count like data: 0..20 with 5 % is -1..21.
    CHECK(share(with(15, 20)).first == doctest::Approx(16.0 / 22.0));
    CHECK(share(with(15, 20)).second == doctest::Approx(21.0 / 22.0));
    // With an open end the limits stay, and the band runs to the edge.
    CHECK(share(with(5, kInf)).first == doctest::Approx(5.5 / 11.0));
    CHECK(share(with(5, kInf)).second == doctest::Approx(1.0));
    CHECK(share(with(-kInf, 5)).first == doctest::Approx(0.0));
    CHECK(share(with(-kInf, kInf)).second == doctest::Approx(1.0));
    // Not in view, and without a width: nothing to draw.
    CHECK(paths(sheet(with(1e6, kInf)), "band").empty());
    CHECK(paths(sheet(with(3, 3)), "band").empty());
    CHECK(texts(sheet(with(1e6, kInf)), "number-x").back().text == "10");

    // A reversed axis has its small values at the other side.
    Figure r;
    Axes& ax = r.subplot(1, 1, 0);
    ax.set_ylim(10, 0);
    ax.axhspan(8, kInf);
    CHECK(share(r, true).first == doctest::Approx(0.0));
    CHECK(share(r, true).second == doctest::Approx(0.2));
}

TEST_CASE("bands: log axes and shared axes") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_xscale(Scale::Log);
    ax.set_xlim(1, 1000);
    ax.axvspan(10, 100);
    CHECK(share(f).first == doctest::Approx(1.0 / 3.0));
    CHECK(share(f).second == doctest::Approx(2.0 / 3.0));

    // Zero cannot be shown: an open end, which leaves the limits alone.
    Figure g;
    Axes& low = g.subplot(1, 1, 0);
    low.set_yscale(Scale::Log);
    low.scatter(Values{0, 1}, Values{10, 1000});
    low.axhspan(0, 100);
    CHECK(share(g, true).first == doctest::Approx(0.0));
    CHECK(share(g, true).second == doctest::Approx(0.5));

    // The panel with the shared axis gets the limits, not the band.
    Figure h;
    AxesGrid grid = h.subplots(2, 1, {.share_x = true});
    grid[0].axvspan(0, 10);
    grid[1].scatter(Values{0}, Values{0});
    const Sheet s = sheet(h);
    CHECK(paths(s, "band").size() == 1);
    const Rect b = frame(s, 1);
    CHECK(markers(s, "points").at(0).at[0].x ==
          doctest::Approx(b.x + b.width * 0.5 / 11.0));
}

TEST_CASE("bands: errors") {
    for (const auto& [a, b] : {std::pair{kNan, 1.0}, {1.0, kNan},
                               {kInf, kInf}, {-kInf, -kInf}}) {
        Figure f;
        f.subplot(1, 1, 0).axvspan(a, b);
        CHECK(problem(f).find("ends of a band") != std::string::npos);
    }
    Figure f;
    f.subplot(1, 1, 0).axhspan(0, 1, {.opacity = 1.5});
    CHECK(problem(f).find("opacity") != std::string::npos);
}

TEST_CASE("markers: a star has the area and size of a pentagram") {
    // Tips at 1.4 times half the size: R = 28 pt for 40 pt.
    const double r = 28.0, pi = std::numbers::pi;
    const Shape s = measure(Marker::Star, false, 40);
    CHECK(s.width == doctest::Approx(2 * r * std::sin(0.4 * pi)).epsilon(0.01));
    CHECK(s.height ==
          doctest::Approx(r * (1 + std::cos(0.2 * pi))).epsilon(0.01));
    // Ten triangles with the sides R and R sin 18 / sin 54, 36 degrees apart.
    const double inner = r * std::sin(0.1 * pi) / std::sin(0.3 * pi);
    CHECK(s.area == doctest::Approx(5 * r * inner * std::sin(0.2 * pi))
                        .epsilon(0.002));
}

TEST_CASE("markers: hollow ones are as large, with an outline of 1 pt") {
    const double pi = std::numbers::pi, r5 = std::sqrt(5.0);
    struct Case {
        Marker marker;
        double area, reach;  ///< Of the filled shape; middle to its sides.
    };
    // Width 40 pt. A strip of width w along the inside of a shape whose
    // sides are all `reach` from its middle leaves (1 - w / reach)^2.
    for (const Case& c :
         {Case{Marker::Circle, 400 * pi, 20},
          Case{Marker::Square, 1600, 20},
          Case{Marker::Triangle, 800, 40 / (1 + r5)},
          Case{Marker::Diamond, 1250, 25 / std::sqrt(2.0)},
          Case{Marker::Star, measure(Marker::Star, false, 40).area,
               28 * std::sin(0.1 * pi)}}) {
        INFO("marker ", static_cast<int>(c.marker));
        const Shape full = measure(c.marker, false, 40);
        const Shape ring = measure(c.marker, true, 40);
        CHECK(full.area == doctest::Approx(c.area).epsilon(0.002));
        const double rest = (1 - 1 / c.reach) * (1 - 1 / c.reach);
        CHECK(ring.area == doctest::Approx(c.area * (1 - rest)).epsilon(0.01));
        CHECK(std::abs(ring.width - full.width) <= 0.11);
        CHECK(std::abs(ring.height - full.height) <= 0.11);
    }
    // Small ones keep a hole; plus and cross have none.
    for (const Marker m : {Marker::Circle, Marker::Triangle, Marker::Star}) {
        CHECK(measure(m, true, 4.5).area < 0.9 * measure(m, false, 4.5).area);
    }
    for (const Marker m : {Marker::Plus, Marker::Cross}) {
        CHECK(measure(m, true, 9).area == measure(m, false, 9).area);
    }
}

TEST_CASE("markers: hollow in plots, polar plots and legends") {
    const Color c{10, 20, 30};
    Figure f;
    Axes& ax = f.subplot(1, 2, 0);
    ax.plot(Values{0, 1}, Values{0, 1},
            {.label = "a", .color = c, .marker = Marker::Square,
             .hollow = true});
    ax.legend();
    PolarAxes& p = f.polar(1, 2, 1);
    p.scatter(Values{0, 1}, Values{1, 2}, {.color = c, .hollow = true});
    f.legend({.entries = {{.label = "b", .color = c, .marker = Marker::Star,
                           .line = false, .hollow = true}}});
    const Sheet s = sheet(f);
    CHECK(markers(s, "points").size() == 2);
    CHECK(markers(s, "legend-marker").size() == 2);
    for (const char* tag : {"points", "legend-marker"}) {
        for (const MarkerItem& m : markers(s, tag)) {
            CHECK_FALSE(m.shape.fill.has_value());
            REQUIRE(m.shape.stroke.has_value());
            CHECK(m.shape.stroke->color == c);
        }
    }
    CHECK(f.to_pdf().has_value());
    CHECK(f.to_svg().has_value());
}

TEST_CASE("ticks: own texts that would touch are turned") {
    auto draw = [](int n, const std::string& text) {
        Figure f({.width_mm = 150, .height_mm = 80});
        Axes& ax = f.subplot(1, 1, 0);
        Values x;
        std::vector<std::string> names;
        for (int i = 0; i < n; ++i) {
            x.push_back(i);
            names.push_back(text + std::to_string(i));
        }
        ax.bar(x, x);
        ax.set_xticks(x, names);
        ax.set_xlabel("name");
        const Sheet s = sheet(f);
        check_tidy(s);
        return texts(s, "number-x");
    };
    auto shown = [](const std::vector<TextItem>& all) {
        return std::ranges::count_if(
            all, [](const TextItem& t) { return !t.text.empty(); });
    };
    CHECK(draw(5, "n").at(0).angle_deg == 0.0);
    // About 4.6 mm from one to the next, a line needs 3.2.
    const auto thirty = draw(30, "Element ");
    CHECK(thirty.at(0).angle_deg == 45.0);
    CHECK(shown(thirty) == 30);
    // 2.4 mm: upright, every second one.
    const auto sixty = draw(60, "Element ");
    CHECK(sixty.at(0).angle_deg == 90.0);
    CHECK(shown(sixty) == 30);
}
