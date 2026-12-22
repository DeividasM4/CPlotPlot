/// @file
/// Layout of figures. Oracles: positions worked out from the theme's sizes
/// and the font's widths, and distances measured between drawn things.

#include <cplotplot/cplotplot.hpp>

#include "curve.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;

constexpr double kPt = 25.4 / 72.0;
using Values = std::vector<double>;

Sheet sheet(const Figure& f) {
    auto r = f.to_sheet();
    if (!r) FAIL(r.error().message);
    return *r;
}

std::vector<PathItem> paths(const Sheet& s, const std::string& tag) {
    std::vector<PathItem> out;
    for (const Item& i : s.items) {
        const auto* p = std::get_if<PathItem>(&i);
        if (p && p->tag == tag) out.push_back(*p);
    }
    return out;
}

std::vector<TextItem> texts(const Sheet& s, const std::string& tag = "") {
    std::vector<TextItem> out;
    for (const Item& i : s.items) {
        const auto* t = std::get_if<TextItem>(&i);
        if (t && (tag.empty() || t->tag == tag)) out.push_back(*t);
    }
    return out;
}

std::vector<MarkerItem> markers(const Sheet& s, const std::string& tag) {
    std::vector<MarkerItem> out;
    for (const Item& i : s.items) {
        const auto* m = std::get_if<MarkerItem>(&i);
        if (m && m->tag == tag) out.push_back(*m);
    }
    return out;
}

/// The frame of a panel as a rectangle.
Rect frame(const Sheet& s, std::size_t panel = 0) {
    const auto f = paths(s, "frame");
    REQUIRE(f.size() > panel);
    const Point a = f[panel].start, b = f[panel].segments.at(1).to;
    return {a.x, a.y, b.x - a.x, b.y - a.y};
}

/// Box around a text: advance width, capital height and 0.236 em below.
Rect bounds(const TextItem& t) {
    const double w = *text_width_mm(t.text, t.size_mm, t.weight);
    const double cap = t.size_mm * 1493.0 / 2048.0;
    double x = 0.0, y = 0.0;
    if (t.h_align == HAlign::Center) x = -0.5 * w;
    if (t.h_align == HAlign::Right) x = -w;
    if (t.v_align == VAlign::Middle) y = -0.5 * cap;
    if (t.v_align == VAlign::Top) y = -cap;
    const double d = 0.236 * t.size_mm;
    if (t.angle_deg == 90.0) {
        return {t.at.x - y - cap, t.at.y + x, cap + d, w};
    }
    return {t.at.x + x, t.at.y + y - d, w, cap + d};
}

bool overlap(const Rect& a, const Rect& b) {
    const double e = 1e-6;
    return a.x + e < b.x + b.width && b.x + e < a.x + a.width &&
           a.y + e < b.y + b.height && b.y + e < a.y + a.height;
}

/// No text leaves the page, touches another text or enters a frame.
void check_tidy(const Sheet& s) {
    const auto all = texts(s);
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Rect r = bounds(all[i]);
        INFO(all[i].tag, " '", all[i].text, "'");
        CHECK(r.x >= 0.0);
        CHECK(r.y >= 0.0);
        CHECK(r.x + r.width <= s.width_mm);
        CHECK(r.y + r.height <= s.height_mm);
        for (std::size_t k = 0; k < i; ++k) {
            INFO("and ", all[k].tag, " '", all[k].text, "'");
            CHECK_FALSE(overlap(r, bounds(all[k])));
        }
        if (all[i].tag == "legend-label") continue;
        for (std::size_t k = 0; k < paths(s, "frame").size(); ++k) {
            CHECK_FALSE(overlap(r, frame(s, k)));
        }
    }
}

std::string problem(const Figure& f) {
    const auto r = f.to_sheet();
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().code == code::kFigureInvalid);
    return r.error().message;
}

/// A new empty folder, so that two test runs at once do not meet.
std::filesystem::path scratch_folder() {
    std::random_device random;
    const auto dir = std::filesystem::temp_directory_path() /
                     ("cplotplot_test_" + std::to_string(random()));
    std::filesystem::create_directories(dir);
    return dir;
}

const double kNan = std::numeric_limits<double>::quiet_NaN();

}  // namespace

TEST_CASE("figure: spacing follows from the theme's sizes") {
    Figure f({.width_mm = 100, .height_mm = 60});
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_xlim(0, 10);
    ax.set_ylim(0, 1);
    ax.set_xlabel("x");
    ax.set_ylabel("y");
    ax.set_title("T");
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const double cap = 1493.0 / 2048.0;
    // Under the frame: tick 3, gap 3.5, number, gap 4, label, page edge 3.
    CHECK(b.y == doctest::Approx(kPt * (3 + 3.5 + 8 * (cap + 0.236) + 4 +
                                        9 * (cap + 0.236) + 3)));
    // Above: gap 7, bold capital of 10 pt, page edge 3.
    CHECK(60 - b.y - b.height == doctest::Approx(kPt * (7 + 10 * cap + 3)));
    // Left: page edge, label, gap, number "0.0", gap, tick.
    CHECK(b.x == doctest::Approx(3 * kPt + 9 * kPt * (cap + 0.236) + 4 * kPt +
                                 *text_width_mm("0.0", 8 * kPt) +
                                 6.5 * kPt));
    // Right: half of "10" stands out.
    CHECK(100 - b.x - b.width ==
          doctest::Approx(3 * kPt + 0.5 * *text_width_mm("10", 8 * kPt)));
    check_tidy(s);
}

TEST_CASE("figure: data land where the axes say, linear, log, reversed") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.scatter(Values{0, 5, 10}, Values{1, 10, 1000});
    ax.set_xlim(10, 0);
    ax.set_yscale(Scale::Log);
    ax.set_ylim(1, 1000);
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const auto m = markers(s, "points");
    REQUIRE(m.size() == 1);
    REQUIRE(m[0].at.size() == 3);
    CHECK(m[0].at[0].x == doctest::Approx(b.x + b.width));
    CHECK(m[0].at[0].y == doctest::Approx(b.y));
    CHECK(m[0].at[1].x == doctest::Approx(b.x + 0.5 * b.width));
    CHECK(m[0].at[1].y == doctest::Approx(b.y + b.height / 3.0));
    CHECK(m[0].at[2].x == doctest::Approx(b.x));
    CHECK(m[0].at[2].y == doctest::Approx(b.y + b.height));
    CHECK(m[0].clip == b);
    check_tidy(s);
}

TEST_CASE("figure: gaps, points left out, limits from usable data only") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    // 0..10 in x with 5 %: -0.5..10.5. The 1e9 belongs to no point.
    ax.plot(Values{0, 1, 2, 3, 1e9, 10}, Values{0, 1, kNan, 1, kNan, 0},
            {.marker = Marker::Square});
    const Sheet s = sheet(f);
    CHECK(paths(s, "line").size() == 3);  // 0-1, 3 alone, 10 alone
    CHECK(markers(s, "points").at(0).at.size() == 4);
    const Rect b = frame(s);
    CHECK(paths(s, "line")[0].start.x ==
          doctest::Approx(b.x + b.width * 0.5 / 11.0));

    Figure g;
    Axes& log = g.subplot(1, 1, 0);
    log.set_yscale(Scale::Log);
    log.scatter(Values{1, 2, 3, 4}, Values{-1, 0, 10, 100});
    CHECK(markers(sheet(g), "points").at(0).at.size() == 2);
}

TEST_CASE("figure: hard cases stay tidy") {
    struct Case {
        const char* name;
        Values x, y;
        Scale scale;
    };
    const double inf = std::numeric_limits<double>::infinity();
    const std::vector<Case> cases{
        {"no data", {}, {}, Scale::Linear},
        {"one point", {3}, {7}, Scale::Linear},
        {"one point at zero", {0}, {0}, Scale::Linear},
        {"constant", {1, 2, 3}, {5, 5, 5}, Scale::Linear},
        {"tiny range", {0, 1}, {1.0, 1.0 + 1e-9}, Scale::Linear},
        {"huge offset", {1e9, 1e9 + 1}, {-1e9, -1e9 + 5}, Scale::Linear},
        {"below rounding", {0, 1}, {1.0, 1.0 + 2e-16}, Scale::Linear},
        {"largest numbers", {-1e308, 1e308}, {-1e308, 1e308}, Scale::Linear},
        {"smallest numbers", {0, 1e-300}, {0, 1e-300}, Scale::Linear},
        {"nothing usable", {kNan, inf}, {1, 2}, Scale::Linear},
        {"log, wide", {1, 2}, {1e-30, 1e30}, Scale::Log},
        {"log, narrow", {1, 2}, {3.0, 3.1}, Scale::Log},
        {"log, one value", {1}, {5}, Scale::Log},
        {"log, nothing above zero", {1, 2}, {-1, 0}, Scale::Log},
    };
    for (const Case& c : cases) {
        INFO(c.name);
        for (const double width : {60.0, 150.0}) {
            Figure f({.width_mm = width, .height_mm = 50});
            Axes& ax = f.subplot(1, 1, 0);
            ax.plot(c.x, c.y, {.label = "a", .marker = Marker::Circle});
            ax.set_yscale(c.scale);
            ax.set_xlabel("horizontal");
            ax.set_ylabel("vertical");
            ax.set_title("Case");
            ax.legend();
            const Sheet s = sheet(f);
            check_tidy(s);
            CHECK(texts(s, "number-y").size() >= 2);
            CHECK(f.render().has_value());
            CHECK(f.to_svg().has_value());
        }
    }
}

TEST_CASE("figure: panels are equal, shared axes have one set of numbers") {
    Figure f({.width_mm = 160, .height_mm = 120});
    AxesGrid g = f.subplots(2, 2, {.share_x = true, .share_y = true});
    REQUIRE(g.size() == 4);
    CHECK(&g(1, 0) == &g[2]);
    CHECK(&f.subplot(2, 2, 2) == &g[2]);
    g[0].plot(Values{0, 1}, Values{0, 1});
    g[3].plot(Values{0, 20}, Values{-5, 0});
    for (std::size_t i = 0; i < 4; ++i) g[i].set_title("Panel");
    g[2].set_xlabel("x");
    const Sheet s = sheet(f);
    for (std::size_t i = 1; i < 4; ++i) {
        CHECK(frame(s, i).width == doctest::Approx(frame(s, 0).width));
        CHECK(frame(s, i).height == doctest::Approx(frame(s, 0).height));
    }
    CHECK(frame(s, 0).y == doctest::Approx(frame(s, 1).y));
    CHECK(frame(s, 0).x == doctest::Approx(frame(s, 2).x));
    CHECK(frame(s, 0).y > frame(s, 2).y + frame(s, 2).height);
    // Limits: x -1..21 in steps of 5, 10 or so; numbers in half the panels.
    CHECK(texts(s, "number-x").size() * 2 == paths(s, "tick-x").size());
    CHECK(texts(s, "number-y").size() * 2 == paths(s, "tick-y").size());
    const auto lines = paths(s, "line");
    REQUIRE(lines.size() == 2);
    const Rect a = frame(s, 0);
    CHECK(lines[0].start.x == doctest::Approx(a.x + a.width / 22.0));
    check_tidy(s);
}

TEST_CASE("figure: equal aspect") {
    Figure f({.width_mm = 150, .height_mm = 90});
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_xlim(0, 10);
    ax.set_ylim(0, 4);
    ax.set_aspect(Aspect::Equal);
    ax.set_xlabel("x");
    ax.set_ylabel("y");
    const Sheet s = sheet(f);
    CHECK(frame(s).width / frame(s).height == doctest::Approx(2.5));
    check_tidy(s);
}

TEST_CASE("figure: the legend goes where it covers least data") {
    // The curve falls from the upper left to the lower right corner and
    // the upper right is free; a rising one leaves the upper left free.
    for (const bool falling : {true, false}) {
        Figure f;
        Axes& ax = f.subplot(1, 1, 0);
        ax.plot(Values{0, 1}, falling ? Values{1, 0} : Values{0, 1},
                {.label = "curve"});
        ax.legend();
        const Sheet s = sheet(f);
        const auto box = paths(s, "legend");
        REQUIRE(box.size() == 1);
        const Rect b = frame(s);
        const double middle = b.x + 0.5 * b.width;
        CHECK((box[0].start.x > middle) == falling);
        CHECK(box[0].start.y > b.y + 0.5 * b.height);
    }
    // Series without a label are not listed; nothing listed, no box.
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.plot(Values{0, 1}, Values{0, 1});
    ax.legend();
    CHECK(paths(sheet(f), "legend").empty());
}

TEST_CASE("figure: the legend below lists a repeated look once") {
    Figure f({.width_mm = 165, .height_mm = 74});
    AxesGrid g = f.subplots(1, 2);
    for (std::size_t i = 0; i < 2; ++i) {
        g[i].scatter(Values{0, 1}, Values{0, 1}, {.label = "a"});
        g[i].plot(Values{0, 1}, Values{0, 1}, {.label = "b"});
        g[i].set_xlabel("x");
    }
    f.legend();
    const Sheet s = sheet(f);
    CHECK(texts(s, "legend-label").size() == 2);
    for (const TextItem& t : texts(s, "legend-label")) {
        CHECK(bounds(t).y + bounds(t).height < bounds(texts(s, "label-x")
                                                          [0]).y);
    }
    check_tidy(s);
}

TEST_CASE("figure: colours follow the theme's cycle unless given") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    const Values v{0, 1};
    ax.plot(v, v);
    ax.plot(v, v, {.color = rgb(0x010203), .opacity = 0.2});
    ax.plot(v, v);
    const auto lines = paths(sheet(f), "line");
    REQUIRE(lines.size() == 3);
    CHECK(lines[0].stroke->color == themes::light().cycle[0]);
    CHECK(lines[1].stroke->color == Color{1, 2, 3, 51});
    CHECK(lines[2].stroke->color == themes::light().cycle[1]);
}

TEST_CASE("figure: a line far outside the limits is cut, dashes stay") {
    Figure f;
    Axes& ax = f.subplot(1, 1, 0);
    ax.plot(Values{-1e12, 1e12}, Values{0.5, 0.5}, {.dash = {{5, 5}}});
    ax.set_xlim(0, 1);
    ax.set_ylim(0, 1);
    const Sheet s = sheet(f);
    const Rect b = frame(s);
    const PathItem p = paths(s, "line").at(0);
    CHECK(p.start.x > b.x - 10);
    CHECK(p.start.x < b.x);
    CHECK(p.current().x > b.x + b.width);

    // The same dashed line drawn whole and zoomed: a dash that starts at
    // data value 0 must still do so.
    Figure g;
    Axes& half = g.subplot(1, 1, 0);
    half.plot(Values{-1, 1}, Values{0.5, 0.5}, {.dash = {{5, 5}}});
    half.set_xlim(0, 1);
    half.set_ylim(0, 1);
    const Sheet t = sheet(g);
    const PathItem q = paths(t, "line").at(0);
    const double period = 10 * 1.5 * kPt;
    const double from_start = q.start.x - (frame(t).x - frame(t).width);
    CHECK(std::fmod(from_start, period) ==
          doctest::Approx(q.stroke->dash_offset_mm));
}

TEST_CASE("curve: simplify keeps within the tolerance and the extremes") {
    std::vector<Point> p;
    for (int i = 0; i <= 20000; ++i) {
        const double x = 0.005 * i;
        p.push_back({x, 20 * std::sin(x)});
    }
    const auto q = detail::simplify(p, 0.01);
    CHECK(q.size() < 2500);
    CHECK(q.front() == p.front());
    CHECK(q.back() == p.back());
    double worst = 0.0;
    std::size_t k = 0;
    for (const Point& a : p) {
        while (k + 2 < q.size() && q[k + 1].x < a.x) ++k;
        const double t = (a.x - q[k].x) / (q[k + 1].x - q[k].x);
        // Vertical distance times the cosine of the slope.
        const double slope = (q[k + 1].y - q[k].y) / (q[k + 1].x - q[k].x);
        worst = std::max(worst, std::abs(q[k].y + t * (q[k + 1].y - q[k].y) -
                                         a.y) / std::hypot(1.0, slope));
    }
    CHECK(worst <= 0.01);
    // A spike one point wide survives.
    std::vector<Point> flat;
    for (int i = 0; i < 1000; ++i) flat.push_back({0.001 * i, 0.0});
    flat[500].y = 5.0;
    const auto r = detail::simplify(flat, 0.01);
    CHECK(std::any_of(r.begin(), r.end(),
                      [](Point a) { return a.y == 5.0; }));
    CHECK(r.size() < 300);
    // Going forth and back on one line keeps the turning point.
    const std::vector<Point> back{{0, 0}, {5, 0}, {10, 0}, {3, 0}};
    CHECK(detail::simplify(back, 0.01) ==
          std::vector<Point>{{0, 0}, {10, 0}, {3, 0}});
}

TEST_CASE("figure: problems name the panel and the series") {
    const Values two{0, 1}, three{0, 1, 2};
    {
        Figure f;
        f.subplot(1, 2, 1).plot(two, three, {.label = "S"});
        CHECK(problem(f) ==
              "panel 2, series 1 (\"S\"): x has 2 values, y has 3");
    }
    {
        Figure f;
        f.subplot(1, 1, 0).set_xlim(1, 1);
        CHECK(problem(f).find("panel 1, x axis") == 0);
    }
    {
        Figure f;
        Axes& ax = f.subplot(1, 1, 0);
        ax.set_yscale(Scale::Log);
        ax.set_ylim(0, 10);
        CHECK(problem(f).find("log axis") != std::string::npos);
    }
    {
        Figure f;
        f.subplot(1, 2, 0);
        f.subplot(2, 1, 0);
        problem(f);
    }
    {
        Figure f;
        f.subplot(1, 2, 2);
        problem(f);
    }
    {
        Figure f({.width_mm = 10, .height_mm = 10});
        f.subplot(1, 1, 0).set_xlabel("x");
        CHECK(problem(f).find("too small") != std::string::npos);
    }
    {
        Figure f;
        f.subplot(1, 1, 0).plot(two, two, {.dash = {{1, 2, 3}}});
        problem(f);
    }
    {
        Figure f;
        f.subplot(1, 1, 0).plot(two, two, {.opacity = 1.5});
        problem(f);
    }
    Figure f;
    f.subplot(1, 1, 0).set_title("\xFF");
    const auto r = f.to_sheet();
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().code == code::kTextInvalid);
}

TEST_CASE("figure: panels stay valid when the figure moves") {
    Figure a;
    Axes& ax = a.subplot(1, 1, 0);
    Figure b = std::move(a);
    ax.set_title("moved");
    CHECK(texts(sheet(b), "title").at(0).text == "moved");
}

TEST_CASE("figure: files, and the same bytes every time") {
    const auto dir = scratch_folder();
    Figure f({.width_mm = 80, .height_mm = 50});
    f.subplot(1, 1, 0).plot(Values{0, 1, 2}, Values{0, 1, 0});
    auto read = [](const std::filesystem::path& p) {
        std::ifstream in(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    REQUIRE(f.save(dir / "a.svg").has_value());
    REQUIRE(f.save(dir / "a.PNG", {.dpi = 100}).has_value());
    CHECK(read(dir / "a.svg") == *f.to_svg());
    CHECK(read(dir / "a.PNG").substr(1, 3) == "PNG");
    const Image im = *f.render({.dpi = 100});
    CHECK(im.width == 315);   // 80 / 25.4 * 100
    CHECK(im.height == 197);  // 50 / 25.4 * 100
    CHECK(im.at(0, 0) == Color{255, 255, 255});
    CHECK(f.render({.dpi = 100})->rgba == im.rgba);
    REQUIRE(f.save(dir / "a.pdf", {.pdf = {.title = "T"}}).has_value());
    CHECK(read(dir / "a.pdf") == *f.to_pdf({.pdf = {.title = "T"}}));
    CHECK(read(dir / "a.pdf").find("/Title (T)") != std::string::npos);
    // The page is 80 mm by 50 mm.
    CHECK(read(dir / "a.pdf").find("/MediaBox [0 0 226.7717 141.7323]") !=
          std::string::npos);
    CHECK(f.save(dir / "a").error().code == code::kFormatUnsupported);
    CHECK(f.save(dir / "no" / "such" / "a.svg").error().code ==
          code::kIoFailed);
    std::filesystem::remove_all(dir);
}

#if defined(__linux__)
TEST_CASE("figure: show() hands a PNG file to xdg-open") {
    // A stand-in for xdg-open that notes which file it was given. This
    // does not show that a real viewer opens.
    namespace fs = std::filesystem;
    const fs::path dir = scratch_folder();
    {
        std::ofstream script(dir / "xdg-open");
        script << "#!/bin/sh\necho \"$1\" > '" << (dir / "seen").string()
               << "'\n";
    }
    fs::permissions(dir / "xdg-open", fs::perms::owner_all);
    const std::string path = std::getenv("PATH");
    setenv("PATH", (dir.string() + ":" + path).c_str(), 1);
    setenv("TMPDIR", dir.c_str(), 1);
    Figure f({.width_mm = 60, .height_mm = 40});
    f.subplot(1, 1, 0);
    const auto shown = f.show();
    setenv("PATH", dir.c_str(), 1);
    fs::remove(dir / "xdg-open");
    const auto none = f.show();  // no xdg-open at all
    setenv("PATH", path.c_str(), 1);
    unsetenv("TMPDIR");
    CHECK(shown.has_value());
    std::string file;
    std::ifstream(dir / "seen") >> file;
    CHECK(fs::path(file).parent_path() == dir);
    CHECK(fs::path(file).extension() == ".png");
    CHECK(fs::file_size(file) > 1000);
    REQUIRE_FALSE(none.has_value());
    CHECK(none.error().code == code::kIoFailed);
    fs::remove_all(dir);
}
#endif

TEST_CASE("figure: SVG and PNG agree within 0.1 mm") {
    // Find the frame and a data line in the pixels and compare with the
    // numbers in the display list that the SVG is written from.
    Figure f({.width_mm = 100, .height_mm = 60});
    Axes& ax = f.subplot(1, 1, 0);
    ax.plot(Values{0.5, 0.5}, Values{-1, 2}, {.color = rgb(0xFF0000)});
    ax.set_xlim(0, 1);
    ax.set_ylim(0, 1);
    ax.grid(false);
    const Rect b = frame(sheet(f));
    for (const double dpi : {150.0, 200.0, 300.0}) {
        const Image im = *f.render({.dpi = dpi});
        const double px = 25.4 / dpi;
        const int row = im.height / 3;
        // Centre of mass of what is not white around an expected place.
        auto centre = [&](double mm, bool across) {
            double sum = 0.0, weight = 0.0;
            const int c = static_cast<int>(mm / px);
            for (int i = c - 5; i <= c + 5; ++i) {
                const Color k = across ? im.at(i, row)
                                       : im.at(im.width / 3, i);
                const double w = 255.0 - k.g;
                sum += w * (i + 0.5) * px;
                weight += w;
            }
            REQUIRE(weight > 0.0);
            return sum / weight;
        };
        CHECK(std::abs(centre(b.x, true) - b.x) < 0.1);
        CHECK(std::abs(centre(b.x + b.width, true) - b.x - b.width) < 0.1);
        CHECK(std::abs(centre(60 - b.y, false) - (60 - b.y)) < 0.1);
        CHECK(std::abs(centre(b.x + 0.5 * b.width, true) - b.x -
                       0.5 * b.width) < 0.02);
    }
}
