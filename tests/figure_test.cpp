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

std::vector<ImageItem> images(const Sheet& s, const std::string& tag) {
    std::vector<ImageItem> out;
    for (const Item& i : s.items) {
        const auto* m = std::get_if<ImageItem>(&i);
        if (m && m->tag == tag) out.push_back(*m);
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

namespace {

/// The rectangle of a closed path of four corners.
Rect rect_of(const PathItem& p) {
    REQUIRE(p.segments.size() >= 2);
    const Point a = p.start, b = p.segments[1].to;
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x),
            std::abs(b.y - a.y)};
}

void check_rect(const Rect& a, const Rect& b, double tolerance = 1e-9) {
    CHECK(std::abs(a.x - b.x) <= tolerance);
    CHECK(std::abs(a.y - b.y) <= tolerance);
    CHECK(std::abs(a.width - b.width) <= tolerance);
    CHECK(std::abs(a.height - b.height) <= tolerance);
}

/// Data 0 to 5 in two rows of three; colours as sample() gives them.
const Values kSix{0, 1, 2, 3, 4, 5};
Color six(int v) { return sample(Colormap::Viridis, v / 5.0); }

}  // namespace

TEST_CASE("imshow: first row on top, square pixels, no grid, no margin") {
    Figure f({.width_mm = 80, .height_mm = 80});
    f.subplot(1, 1, 0).imshow(kSix, 2, 3);
    const Sheet s = sheet(f);
    const auto im = images(s, "image");
    REQUIRE(im.size() == 1);
    CHECK(im[0].pixels.width == 3);
    CHECK(im[0].pixels.height == 2);
    CHECK(im[0].pixels.at(0, 0) == six(0));
    CHECK(im[0].pixels.at(2, 0) == six(2));
    CHECK(im[0].pixels.at(0, 1) == six(3));
    const Rect frame = rect_of(paths(s, "frame").at(0));
    check_rect(im[0].box, frame);
    CHECK(frame.width / 3 == doctest::Approx(frame.height / 2));
    CHECK(paths(s, "grid-x").empty());
    // Pixel centres are whole numbers, y counts down from the top.
    const auto y = texts(s, "number-y");
    REQUIRE(y.size() == 2);  // no tick between two rows
    for (const TextItem& t : y) {
        const double row = std::strtod(t.text.c_str(), nullptr);
        CHECK(t.at.y == doctest::Approx(frame.y + frame.height *
                                                      (1.5 - row) / 2));
    }
}

TEST_CASE("imshow: origin, extent and turned axes") {
    auto pixels = [](const ImageOptions& o, auto&& change) {
        Figure f({.width_mm = 80, .height_mm = 80});
        Axes& ax = f.subplot(1, 1, 0);
        ax.imshow(kSix, 2, 3, o);
        change(ax);
        return images(sheet(f), "image").at(0).pixels;
    };
    auto nothing = [](Axes&) {};
    // First row at the bottom, with and without an extent.
    for (const auto& e : {std::optional<Extent>{},
                          std::optional<Extent>{Extent{0, 30, -4, 4}}}) {
        const Image im = pixels({.extent = e, .origin = Origin::Lower},
                                nothing);
        CHECK(im.at(0, 1) == six(0));
        CHECK(im.at(0, 0) == six(3));
    }
    // With an extent the first row is at `top`, and y runs up.
    CHECK(pixels({.extent = Extent{0, 3, 0, 2}}, nothing).at(0, 0) == six(0));
    // Turned limits turn the image.
    const Image x = pixels({}, [](Axes& a) { a.set_xlim(2.5, -0.5); });
    CHECK(x.at(0, 0) == six(2));
    CHECK(x.at(2, 1) == six(3));
    const Image y = pixels({}, [](Axes& a) { a.set_ylim(-0.5, 1.5); });
    CHECK(y.at(0, 0) == six(3));
    // An extent that runs from right to left turns the axis.
    Figure f({.width_mm = 80, .height_mm = 80});
    f.subplot(1, 1, 0).imshow(kSix, 2, 3, {.extent = Extent{3, 0, 0, 2}});
    const Sheet s = sheet(f);
    CHECK(images(s, "image").at(0).pixels.at(0, 0) == six(0));
    const auto n = texts(s, "number-x");
    REQUIRE(n.size() >= 2);
    CHECK(n.front().at.x > n.back().at.x);  // 0 is at the right
}

TEST_CASE("imshow: only the visible pixels are kept") {
    Values v;
    for (int i = 0; i < 100; ++i) v.push_back(i);
    Figure f({.width_mm = 80, .height_mm = 80});
    Axes& ax = f.subplot(1, 1, 0);
    ax.imshow(v, 10, 10, {.origin = Origin::Lower});
    ax.set_xlim(2.25, 4.75);  // part of 2, 3, 4 and part of 5
    ax.set_ylim(6.5, 8.5);    // exactly 7 and 8
    const Sheet s = sheet(f);
    const ImageItem im = images(s, "image").at(0);
    CHECK(im.pixels.width == 4);
    CHECK(im.pixels.height == 2);
    // The colours still come from all values.
    CHECK(im.pixels.at(0, 1) == sample(Colormap::Viridis, 72 / 99.0));
    CHECK(im.pixels.at(3, 0) == sample(Colormap::Viridis, 85 / 99.0));
    const Rect b = rect_of(paths(s, "frame").at(0));
    const double unit = b.width / 2.5;
    check_rect(im.box, {b.x - 0.75 * unit, b.y, 4 * unit, 2 * unit});
    REQUIRE(im.clip.has_value());
    check_rect(*im.clip, b);
    ax.set_xlim(20, 30);
    CHECK(images(sheet(f), "image").empty());
}

TEST_CASE("imshow: lines on top, limits, grid and aspect on request") {
    Figure f({.width_mm = 100, .height_mm = 60});
    Axes& ax = f.subplot(1, 1, 0);
    ax.imshow(kSix, 2, 3, {.extent = Extent{0, 30, 0, 20}, .opacity = 0.4});
    ax.plot(Values{0, 30}, Values{5, 15});
    ax.set_aspect(Aspect::Auto);
    ax.grid(true);
    Sheet s = sheet(f);
    CHECK(images(s, "image").at(0).pixels.at(1, 1).a == 102);
    check_rect(images(s, "image").at(0).box,
               rect_of(paths(s, "frame").at(0)));
    CHECK_FALSE(paths(s, "grid-x").empty());
    // The image, then the grid, then the line.
    std::string order;
    for (const Item& i : s.items) {
        if (std::holds_alternative<ImageItem>(i)) order += 'i';
        const auto* p = std::get_if<PathItem>(&i);
        if (p && p->tag == "grid-y" && order.back() != 'g') order += 'g';
        if (p && p->tag == "line") order += 'l';
    }
    CHECK(order == "igl");
    // A point beyond the image moves that edge only: 5 % of 0 .. 40.
    ax.scatter(Values{40}, Values{10});
    s = sheet(f);
    const Rect box = images(s, "image").at(0).box;
    const Rect frame = rect_of(paths(s, "frame").at(0));
    CHECK(box.x == doctest::Approx(frame.x));
    CHECK(box.width == doctest::Approx(frame.width * 30 / 42));
    CHECK(box.height == doctest::Approx(frame.height));
}

TEST_CASE("colorbar: place, ticks and labels") {
    const Theme th = themes::light();
    Figure f({.width_mm = 110, .height_mm = 90});
    Axes& ax = f.subplot(1, 1, 0);
    ax.imshow(Values{0, 5, 10, 2}, 2, 2);
    ax.colorbar({.label = "Height (nm)"});
    ax.set_aspect(Aspect::Auto);  // the panel fills the page
    const Sheet s = sheet(f);
    const Rect panel = rect_of(paths(s, "frame").at(0));
    const ImageItem bar = images(s, "colorbar").at(0);
    check_rect(bar.box, {panel.x + panel.width + th.colorbar_gap_pt * kPt,
                         panel.y, th.colorbar_width_pt * kPt, panel.height});
    check_rect(rect_of(paths(s, "bar-frame").at(0)), bar.box);
    // The highest value is on top.
    CHECK(bar.pixels.at(0, 0) == sample(Colormap::Viridis, 1.0));
    CHECK(bar.pixels.at(0, bar.pixels.height - 1) ==
          sample(Colormap::Viridis, 0.0));
    const auto n = texts(s, "bar-number");
    REQUIRE(n.size() >= 3);
    CHECK(n.front().text == "0");
    CHECK(n.back().text == "10");
    double widest = 0.0;
    for (const TextItem& t : n) {
        const double v = std::strtod(t.text.c_str(), nullptr);
        CHECK(t.at.y == doctest::Approx(bar.box.y + bar.box.height * v / 10));
        widest = std::max(widest, *text_width_mm(t.text, t.size_mm));
    }
    // The label stands right of the widest number and on the page.
    const TextItem label = texts(s, "bar-label").at(0);
    CHECK(label.angle_deg == 90.0);
    const double cap = label.size_mm * 1493 / 2048;
    CHECK(label.at.x - cap ==
          doctest::Approx(n[0].at.x + widest + th.label_pad_pt * kPt));
    CHECK(label.at.x + 0.236 * label.size_mm ==
          doctest::Approx(110 - th.edge_pad_pt * kPt -
                          0.5 * th.frame_width_pt * kPt));
}

TEST_CASE("colorbar: ticks follow the scaling") {
    auto numbers = [](const Values& v, const ImageOptions& o,
                      const ColorbarOptions& c = {}) {
        Figure f({.width_mm = 110, .height_mm = 90});
        Axes& ax = f.subplot(1, 1, 0);
        ax.imshow(v, 1, static_cast<int>(v.size()), o);
        ax.set_aspect(Aspect::Auto);
        ax.colorbar(c);
        const Sheet s = sheet(f);
        const Rect b = images(s, "colorbar").at(0).box;
        std::vector<std::pair<std::string, double>> out;
        for (const TextItem& t : texts(s, "bar-number")) {
            out.emplace_back(t.text, (t.at.y - b.y) / b.height);
        }
        return out;
    };
    auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
    for (const auto& [text, at] :
         numbers({1, 1000}, {.scale = {.scaling = Scaling::Log}})) {
        if (text == "10⁰") CHECK(near(at, 0.0));
        if (text == "10²") CHECK(near(at, 2.0 / 3.0));
        CHECK(text.starts_with("10"));
    }
    // Square root: 0.25 of the way up is a sixteenth of the value.
    const auto root = numbers({0, 16}, {.scale = {.scaling = Scaling::Power}},
                              {.ticks = Values{0, 1, 4, 16, 99}});
    REQUIRE(root.size() == 4);  // 99 is outside
    CHECK(near(root[1].second, 0.25));
    CHECK(near(root[2].second, 0.5));
    CHECK(near(root[3].second, 1.0));
    // Signed data: zero in the middle.
    bool zero = false;
    for (const auto& [text, at] :
         numbers({-3, 1}, {.cmap = Colormap::Balance})) {
        if (text != "0") continue;
        zero = true;
        CHECK(near(at, 0.5));
    }
    CHECK(zero);
    // Phase: a full turn, both ends labelled.
    const auto phase = numbers({0, 1}, {.cmap = Colormap::RomaO});
    REQUIRE(phase.size() == 5);
    CHECK(phase.front() == std::pair<std::string, double>{"−π", 0.0});
    CHECK(phase.back().first == "π");
    CHECK(near(phase.back().second, 1.0));
    // Own texts.
    const auto own = numbers({0, 1}, {}, {.ticks = Values{0, 1},
                                          .tick_labels = {"low", "high"}});
    REQUIRE(own.size() == 2);
    CHECK(own[1].first == "high");
    // A lowest value just above zero does not cost the zero.
    CHECK(numbers({1e-6, 1}, {}).front().first == "0.0");
    // Equal values and none at all still give a bar.
    const auto equal = numbers({4, 4}, {}, {.ticks = Values{4}});
    REQUIRE(equal.size() == 1);
    CHECK(near(equal[0].second, 0.5));
    const double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(numbers({nan, nan}, {}).size() >= 2);
    CHECK(numbers({nan, -1}, {.scale = {.scaling = Scaling::Log}}).size() >=
          1);
    CHECK(numbers({1, 2}, {.scale = {.vmin = 5}}).size() >= 2);
}

TEST_CASE("imshow: problems are named") {
    auto message = [](auto&& change) {
        Figure f;
        change(f.subplot(1, 1, 0));
        const auto r = f.to_sheet();
        REQUIRE_FALSE(r.has_value());
        return r.error().message;
    };
    auto has = [](const std::string& s, const char* part) {
        return s.find(part) != std::string::npos;
    };
    CHECK(has(message([](Axes& a) { a.imshow(kSix, 2, 2); }),
              "panel 1, image 1: 2 rows of 2 need 4 values, there are 6"));
    CHECK(has(message([](Axes& a) { a.imshow(kSix, -2, -3); }), "rows"));
    CHECK(has(message([](Axes& a) { a.imshow(Values{}, 0, 0); }), "rows"));
    CHECK(has(message([](Axes& a) {
                  a.imshow(kSix, 2, 3, {.extent = Extent{1, 1, 0, 1}});
              }), "extent"));
    CHECK(has(message([](Axes& a) {
                  a.imshow(kSix, 2, 3, {.scale = {.vmin = 3, .vmax = 2}});
              }), "vmin"));
    CHECK(has(message([](Axes& a) {
                  a.imshow(kSix, 2, 3);
                  a.set_xscale(Scale::Log);
              }), "linear axes"));
    CHECK(has(message([](Axes& a) { a.colorbar(); }), "no image"));
    CHECK(has(message([](Axes& a) {
                  a.imshow(kSix, 2, 3);
                  a.colorbar({.ticks = Values{1}, .tick_labels = {"a", "b"}});
              }), "tick labels"));
}

TEST_CASE("gridspec: size ratios and spans") {
    Figure f({.width_mm = 160, .height_mm = 120});
    f.gridspec(2, 3, {.width_ratios = {2, 1, 1}, .height_ratios = {1, 3}});
    Axes& wide = f.subplot({.row = 0, .column = 0, .column_span = 3});
    Axes& a = f.subplot({.row = 1, .column = 0});
    Axes& b = f.subplot({.row = 1, .column = 1, .column_span = 2});
    CHECK(&f.subplot({.row = 1, .column = 0}) == &a);
    CHECK(&f.subplot(2, 3, 3) == &a);
    for (Axes* x : {&wide, &a, &b}) {
        x->plot(Values{0, 1000}, Values{0, 1});
        x->set_ylabel("y");
        x->set_title("T");
    }
    const Sheet s = sheet(f);
    const Rect top = frame(s, 0), left = frame(s, 1), right = frame(s, 2);
    CHECK(left.height == doctest::Approx(3 * top.height));
    CHECK(top.x == doctest::Approx(left.x));
    CHECK(top.x + top.width == doctest::Approx(right.x + right.width));
    // The span has two columns of half the width and what lies between
    // them, which is only the gap: no panel starts in the last column.
    CHECK(right.width == doctest::Approx(left.width + 8 * kPt));
    check_tidy(s);
    // subplots() takes the ratios too.
    Figure g;
    (void)g.subplots(1, 2, {.width_ratios = {3, 1}});
    const Sheet t = sheet(g);
    CHECK(frame(t, 0).width == doctest::Approx(3 * frame(t, 1).width));
}

TEST_CASE("gridspec: panels take the exact size of an image beside them") {
    for (const auto& [w, h] : {std::pair{150.0, 80.0}, std::pair{80.0, 150.0},
                               std::pair{120.0, 120.0}}) {
        INFO(w, " x ", h);
        Figure f({.width_mm = w, .height_mm = h});
        f.gridspec(2, 2, {.width_ratios = {3, 1}, .height_ratios = {1, 3}});
        Axes& im = f.subplot({.row = 1, .column = 0});
        im.imshow(kSix, 2, 3, {.extent = Extent{0, 30, 0, 20}});
        im.set_xticks({0, 15, 30}, {"left", "mid", "right"});
        im.set_xlabel("x");
        im.set_ylabel("y");
        Axes& top = f.subplot({.row = 0, .column = 0}, {.share_x = &im});
        top.plot(Values{5, 25}, Values{0, 7000});
        Axes& side = f.subplot({.row = 1, .column = 1}, {.share_y = &im});
        side.plot(Values{0, 1}, Values{0, 20});
        f.readout({.row = 0, .column = 1}, {{"Peak", "7 kW"}});
        const Sheet s = sheet(f);
        const Rect a = frame(s, 0), b = frame(s, 1), c = frame(s, 2);
        CHECK(a.width / a.height == doctest::Approx(1.5));
        CHECK(b.x == doctest::Approx(a.x).epsilon(1e-12));
        CHECK(b.width == doctest::Approx(a.width).epsilon(1e-12));
        CHECK(c.y == doctest::Approx(a.y).epsilon(1e-12));
        CHECK(c.height == doctest::Approx(a.height).epsilon(1e-12));
        // The limits are the image's: the line starts at 5 of 30.
        CHECK(paths(s, "line").at(0).start.x ==
              doctest::Approx(b.x + b.width / 6));
        // Both have the ticks set on the image, numbers only below it.
        int named = 0;
        for (const TextItem& t : texts(s, "number-x")) {
            named += t.text == "mid" ? 1 : 0;
        }
        CHECK(named == 1);
        int ticks = 0;
        for (const PathItem& t : paths(s, "tick-x")) {
            ticks += std::abs(t.start.x - a.x - 0.5 * a.width) < 1e-9 ? 1 : 0;
        }
        CHECK(ticks == 2);
        // y numbers: the image's and those of the panel above it.
        for (const TextItem& t : texts(s, "number-y")) CHECK(t.at.x < a.x);
        // The block stands in the middle: as much room left as right.
        double left = w, right = 0.0;
        for (const TextItem& t : texts(s)) {
            left = std::min(left, bounds(t).x);
            right = std::max(right, bounds(t).x + bounds(t).width);
        }
        right = std::max(right, c.x + c.width + 0.4 * kPt);
        CHECK(left == doctest::Approx(w - right).epsilon(1e-3));
        check_tidy(s);
    }
}

TEST_CASE("readout: names above values, with room for both") {
    Figure f({.width_mm = 100, .height_mm = 60});
    f.gridspec(1, 2, {.width_ratios = {20, 1}});
    f.subplot({.row = 0, .column = 0}).plot(Values{0, 1}, Values{0, 1});
    f.readout({.row = 0, .column = 1},
              {{"A long name of a value", "1.25 mm"}, {"Second", "−3"}});
    const Sheet s = sheet(f);
    const auto n = texts(s, "readout-name"), v = texts(s, "readout-value");
    REQUIRE(n.size() == 2);
    REQUIRE(v.size() == 2);
    CHECK(n[0].at.x == v[0].at.x);
    CHECK(v[0].size_mm == doctest::Approx(13 * kPt));
    CHECK(v[0].weight == FontWeight::Bold);
    CHECK(n[0].at.y > v[0].at.y);
    CHECK(v[0].at.y > n[1].at.y);
    CHECK(n[0].at.x > frame(s).x + frame(s).width);
    check_tidy(s);  // on the page although its column is narrow
}

TEST_CASE("legend: a title, and a place beside the panel") {
    Figure f({.width_mm = 120, .height_mm = 60});
    Axes& ax = f.subplot(1, 1, 0);
    ax.imshow(kSix, 2, 3);
    ax.colorbar({.label = "z"});
    ax.plot(Values{0, 2}, Values{0, 1}, {.label = "first"});
    ax.plot(Values{0, 2}, Values{1, 0}, {.label = "second"});
    ax.legend({.loc = Loc::OutsideRight, .title = "Section"});
    const Sheet s = sheet(f);
    const TextItem title = texts(s, "legend-title").at(0);
    const auto labels = texts(s, "legend-label");
    REQUIRE(labels.size() == 2);
    CHECK(title.weight == FontWeight::Bold);
    CHECK(title.at.y > labels[0].at.y);
    CHECK(labels[0].at.y > labels[1].at.y);
    // Right of the colour bar and its label, below the top of the frame.
    const Rect bar_label = bounds(texts(s, "bar-label").at(0));
    CHECK(title.at.x > bar_label.x + bar_label.width);
    CHECK(bounds(title).y + bounds(title).height <=
          frame(s).y + frame(s).height);
    CHECK(paths(s, "legend").empty());  // no background needed
    check_tidy(s);

    // Inside, the title is part of the box; below the panels too.
    ax.legend({.loc = Loc::UpperLeft, .title = "A rather long title"});
    f.legend({.title = "All"});
    const Sheet t = sheet(f);
    const Rect box = rect_of(paths(t, "legend").at(0));
    const Rect inside = bounds(texts(t, "legend-title").at(0));
    CHECK(inside.x > box.x);
    CHECK(inside.x + inside.width < box.x + box.width);
    CHECK(inside.y + inside.height < box.y + box.height);
    CHECK(texts(t, "legend-title").at(1).at.y < frame(t).y);
}

TEST_CASE("gridspec: problems are named") {
    auto has = [](const std::string& s, const char* part) {
        INFO(s);
        CHECK(s.find(part) != std::string::npos);
    };
    {
        Figure f;
        f.gridspec(2, 2);
        (void)f.subplot({.row = 0, .column = 0, .column_span = 2});
        (void)f.subplot({.row = 0, .column = 1});
        has(problem(f), "row 0, column 1 is used twice");
    }
    {
        Figure f;
        f.gridspec(2, 2);
        f.readout({.row = 1, .column = 1, .row_span = 2}, {});
        has(problem(f), "not inside the grid of 2 rows and 2 columns");
    }
    {
        Figure f;
        (void)f.subplot({.row = 0, .column = 0});
        has(problem(f), "gridspec()");
    }
    {
        Figure f;
        f.gridspec(1, 2, {.width_ratios = {1, 2, 3}});
        has(problem(f), "width_ratios: 2 values are needed, there are 3");
    }
    {
        Figure f;
        f.gridspec(2, 1, {.height_ratios = {1, 0}});
        has(problem(f), "height_ratios must be > 0");
    }
    {
        Figure f, other;
        f.gridspec(1, 1);
        (void)f.subplot({}, {.share_x = &other.subplot(1, 1, 0)});
        has(problem(f), "another figure");
    }
    {
        Figure f;
        f.gridspec(2, 1);
        Axes& im = f.subplot({.row = 1});
        im.imshow(kSix, 2, 3);
        f.subplot({.row = 0}, {.share_x = &im}).set_xscale(Scale::Log);
        has(problem(f), "same scale");
    }
    {
        // 500 columns to a row: about 0.2 mm high.
        Figure f;
        Axes& ax = f.subplot(1, 1, 0);
        ax.imshow(Values(500, 1.0), 1, 500);
        has(problem(f), "Use Aspect::Auto");
        ax.set_aspect(Aspect::Auto);
        CHECK(f.to_sheet().has_value());
    }
}

TEST_CASE("imshow: a single pixel is number 0") {
    Figure f;
    f.subplot(1, 1, 0).imshow(Values{7}, 1, 1);
    const Sheet s = sheet(f);
    for (const char* tag : {"number-x", "number-y"}) {
        REQUIRE(texts(s, tag).size() == 1);
        CHECK(texts(s, tag)[0].text == "0");
    }
}

TEST_CASE("imshow: hard cases stay tidy in every format") {
    const double inf = std::numeric_limits<double>::infinity();
    Values wide;
    for (int i = 0; i < 5000; ++i) wide.push_back(std::sin(0.01 * i));
    struct Case {
        const char* name;
        Values v;
        int rows, columns;
        ImageOptions options;
    };
    const std::vector<Case> cases{
        {"one pixel", {7}, 1, 1, {}},
        {"all equal", {3, 3, 3, 3}, 2, 2, {}},
        {"zero", {0, 0}, 1, 2, {.cmap = Colormap::Balance}},
        {"nothing usable", {kNan, inf, -inf, kNan}, 2, 2, {}},
        {"nothing for a log", {-1, 0}, 1, 2,
         {.scale = {.scaling = Scaling::Log}}},
        {"largest numbers", {-1.7e308, 1.7e308}, 1, 2, {}},
        {"tiny range", {1.0, 1.0 + 1e-12}, 1, 2, {}},
        {"power of signed data", {-9, 0, 1, 9}, 2, 2,
         {.cmap = Colormap::Balance, .scale = {.scaling = Scaling::Power}}},
        {"60 decades", {1e-30, 1e30}, 1, 2,
         {.scale = {.scaling = Scaling::Log}}},
        {"very long", wide, 50, 100, {.extent = Extent{0, 1e6, 0, 1e6}}},
    };
    for (const Case& c : cases) {
        INFO(c.name);
        Figure f({.width_mm = 80, .height_mm = 60});
        Axes& ax = f.subplot(1, 1, 0);
        ax.imshow(c.v, c.rows, c.columns, c.options);
        ax.colorbar({.label = "value"});
        ax.set_xlabel("x");
        ax.set_ylabel("y");
        ax.set_title("Case");
        const Sheet s = sheet(f);
        check_tidy(s);
        CHECK(images(s, "colorbar").size() == 1);
        CHECK(f.render().has_value());
        CHECK(f.to_svg().has_value());
        CHECK(f.to_pdf().has_value());
    }
}
