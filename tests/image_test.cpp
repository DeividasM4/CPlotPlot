/// @file
/// The pixel renderer and the PNG writer. Oracles: covered areas worked out
/// by hand, and the PNG reader of png_test_reader.hpp.

#include <cplotplot/error.hpp>
#include <cplotplot/image.hpp>

#include <doctest/doctest.h>

#include "png_test_reader.hpp"
#include "stored_image.hpp"

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;

/// One pixel per millimetre.
constexpr double kOnePerMm = 25.4;

PathItem box(double x, double y, double w, double h, Color c) {
    PathItem p = polyline(
        std::vector<Point>{{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}},
        true, Stroke{}, "");
    p.stroke.reset();
    p.fill = c;
    return p;
}

Image draw(const Sheet& s, double dpi = kOnePerMm) {
    auto r = render_image(s, dpi);
    REQUIRE(r.has_value());
    return *r;
}

/// Sum of the opacities in pixels: the area painted with an opaque colour.
double area(const Image& im) {
    double sum = 0.0;
    for (std::size_t i = 3; i < im.rgba.size(); i += 4) sum += im.rgba[i];
    return sum / 255.0;
}

using test::u32;
using test::decode_png;

}  // namespace

TEST_CASE("image: size, orientation and partly covered pixels") {
    Sheet s{8, 6, {}};
    s.items.emplace_back(box(1, 1, 2.5, 2.25, {200, 10, 20}));
    const Image im = draw(s);
    CHECK(im.width == 8);
    CHECK(im.height == 6);
    CHECK(im.rgba.size() == 8 * 6 * 4);
    // Rows from the top: y = 1..3.25 mm covers rows 4, 3 and a quarter of 2.
    CHECK(im.at(1, 4) == Color{200, 10, 20, 255});
    CHECK(im.at(2, 3) == Color{200, 10, 20, 255});
    CHECK(im.at(3, 4) == Color{200, 10, 20, 128});  // half a pixel
    CHECK(im.at(1, 2) == Color{200, 10, 20, 64});   // a quarter
    CHECK(im.at(3, 2) == Color{200, 10, 20, 32});   // an eighth
    CHECK(im.at(4, 4).a == 0);
    CHECK(im.at(1, 5).a == 0);
    CHECK(im.at(0, 4).a == 0);
}

TEST_CASE("image: the page fills the image to its last pixel") {
    // 100.4 by 50.6 pixels, rounded to 100 by 51.
    const Image im = draw({100.4, 50.6, {box(0, 0, 100.4, 50.6, {1, 2, 3})}});
    CHECK(im.width == 100);
    CHECK(im.height == 51);
    CHECK(im.at(99, 50) == Color{1, 2, 3});
}

TEST_CASE("image: opacity mixes in sRGB, also over a transparent page") {
    Sheet s{4, 4, {}};
    s.items.emplace_back(box(0, 0, 2, 4, {255, 255, 255}));
    s.items.emplace_back(box(0, 0, 4, 4, {0, 0, 0, 51}));  // 20 % black
    const Image im = draw(s);
    CHECK(im.at(0, 0) == Color{204, 204, 204, 255});
    CHECK(im.at(3, 0) == Color{0, 0, 0, 51});
}

TEST_CASE("image: non-zero winding and holes") {
    // A box drawn over itself in one path counts once; a glyph with a hole
    // keeps it.
    Sheet s{20, 20, {}};
    TextItem t;
    t.at = {2, 4};
    t.size_mm = 16;
    t.text = "O";
    s.items.emplace_back(t);
    const Image im = draw(s, 254);
    // 'O' of DejaVu Sans is 1612 units wide, 1493 high: its middle.
    const double k = 16.0 / 2048;
    const int cx = static_cast<int>((2 + 0.5 * 1612 * k) * 10);
    const int cy = static_cast<int>((20 - 4 - 0.5 * 1493 * k) * 10);
    CHECK(im.at(cx, cy).a == 0);
    const int edge = static_cast<int>((2 + 200 * k) * 10);  // the left stem
    CHECK(im.at(edge, cy).a == 255);
}

TEST_CASE("image: line areas for caps, joins and dashes") {
    auto line_area = [](Stroke stroke, std::vector<Point> p, bool closed) {
        Sheet s{40, 40, {}};
        s.items.emplace_back(polyline(p, closed, stroke, ""));
        return area(draw(s, 254)) / 100.0;  // mm^2
    };
    constexpr double kPi = std::numbers::pi;
    const std::vector<Point> flat{{10, 20}, {30, 20}};
    CHECK(line_area({.width_mm = 2}, flat, false) ==
          doctest::Approx(40.0).epsilon(1e-3));
    CHECK(line_area({.width_mm = 2, .cap = LineCap::Round}, flat, false) ==
          doctest::Approx(40.0 + kPi).epsilon(2e-3));
    // Dashes 3 on, 2 off over 20 mm: 4 dashes; from offset 1: 2 + 3 + 3 +
    // 3 + 1 (the last one starts at 19).
    CHECK(line_area({.width_mm = 2, .dash_mm = {3, 2}}, flat, false) ==
          doctest::Approx(24.0).epsilon(1e-3));
    CHECK(line_area({.width_mm = 2, .dash_mm = {3, 2}, .dash_offset_mm = 1},
                    flat, false) == doctest::Approx(24.0).epsilon(1e-3));
    // A square ring 20 mm wide, 2 mm thick: 22^2 - 18^2 with sharp
    // corners; round ones lose 4 (1 - pi / 4).
    const std::vector<Point> square{{10, 10}, {30, 10}, {30, 30}, {10, 30}};
    CHECK(line_area({.width_mm = 2, .join = LineJoin::Miter}, square, true) ==
          doctest::Approx(160.0).epsilon(1e-3));
    CHECK(line_area({.width_mm = 2}, square, true) ==
          doctest::Approx(160.0 - 4 + kPi).epsilon(1e-3));
    // The same the other way round.
    const std::vector<Point> other{{10, 30}, {30, 30}, {30, 10}, {10, 10}};
    CHECK(line_area({.width_mm = 2, .join = LineJoin::Miter}, other, true) ==
          doctest::Approx(160.0).epsilon(1e-3));
    // A circle of radius 10 drawn 1 mm wide: pi (10.5^2 - 9.5^2).
    Sheet s{40, 40, {}};
    s.items.emplace_back(circle({20, 20}, 10, Stroke{.width_mm = 1},
                                std::nullopt, ""));
    CHECK(area(draw(s, 254)) / 100.0 ==
          doctest::Approx(kPi * 20.0).epsilon(2e-3));
}

TEST_CASE("image: many overlapping sides give the same pixels as few") {
    // 400 slanted strokes in one path (the dense method) over the same
    // area as a few drawn one by one cannot be compared directly, so use a
    // zigzag that covers a solid block: every pixel well inside is full,
    // everything outside is empty.
    PathItem p;
    p.stroke = Stroke{.width_mm = 1.0};
    p.start = {10, 10};
    for (int i = 1; i <= 800; ++i) {
        p.line_to({10 + 0.025 * i, i % 2 == 0 ? 10.0 : 30.0});
    }
    Sheet s{40, 40, {}};
    s.items.emplace_back(p);
    const Image im = draw(s, 254);
    bool full = true, empty = true;
    for (int y = 0; y < 400; ++y) {
        for (int x = 0; x < 400; ++x) {
            const bool in = x > 100 && x < 299 && y > 100 && y < 299;
            const bool out = x < 94 || x > 305 || y < 94 || y > 305;
            if (in) full = full && im.at(x, y).a == 255;
            if (out) empty = empty && im.at(x, y).a == 0;
        }
    }
    CHECK(full);
    CHECK(empty);
}

TEST_CASE("image: clipping cuts at the exact edge") {
    Sheet s{10, 10, {}};
    PathItem p = box(0, 0, 10, 10, {});
    p.clip = Rect{2, 3, 4.5, 2};
    s.items.emplace_back(p);
    const Image im = draw(s);
    CHECK(area(im) == doctest::Approx(9.0).epsilon(1e-2));
    CHECK(im.at(2, 6).a == 255);
    CHECK(im.at(6, 6).a == 128);
    CHECK(im.at(1, 6).a == 0);
    CHECK(im.at(2, 7).a == 0);
}

TEST_CASE("image: markers land where the shape would") {
    MarkerItem m;
    m.shape = box(-1, -1, 2, 2, {9, 8, 7});
    m.at = {{3, 3}, {7, 5}};
    Sheet a{10, 10, {}}, b{10, 10, {}};
    a.items.emplace_back(m);
    b.items.emplace_back(box(2, 2, 2, 2, {9, 8, 7}));
    b.items.emplace_back(box(6, 4, 2, 2, {9, 8, 7}));
    CHECK(draw(a).rgba == draw(b).rgba);
}

TEST_CASE("image: snapped lines cover whole pixels") {
    Sheet s{10, 10, {}};
    PathItem p = polyline(std::vector<Point>{{0, 4.7}, {10, 4.7}}, false,
                          Stroke{.width_mm = 1.3}, "");
    p.snap = true;
    s.items.emplace_back(p);
    const Image im = draw(s);
    // 5.3 mm from the top, one pixel wide: row 5.
    CHECK(im.at(5, 5).a == 255);
    CHECK(im.at(5, 4).a == 0);
    CHECK(im.at(5, 6).a == 0);
}

TEST_CASE("image: refuses sizes out of range") {
    const Sheet s{10, 10, {}};
    for (const double dpi : {0.0, -1.0, 0.5, 1e6, std::nan("")}) {
        const auto r = render_image(s, dpi);
        REQUIRE_FALSE(r.has_value());
        CHECK(r.error().code == code::kImageInvalid);
    }
    CHECK_FALSE(write_png(Image{2, 2, {1, 2, 3}}).has_value());
    CHECK_FALSE(write_png(Image{}).has_value());
}

TEST_CASE("png: reads back to the same pixels, opaque or not") {
    Sheet s{30, 20, {}};
    s.items.emplace_back(box(0, 0, 30, 20, {250, 250, 250}));
    TextItem t;
    t.at = {2, 5};
    t.size_mm = 6;
    t.text = "Größe µ";
    t.angle_deg = 20;
    t.color = {30, 60, 120};
    s.items.emplace_back(t);
    for (int pass = 0; pass < 2; ++pass) {
        const Image im = draw(s, 200);
        const auto png = write_png(im, 200);
        REQUIRE(png.has_value());
        CHECK(png->find(pass == 0 ? std::string("\x08\x02", 2)
                                  : std::string("\x08\x06", 2)) == 24);
        CHECK(decode_png(*png).rgba == im.rgba);
        // 200 dpi = 7874 pixels per metre.
        CHECK(u32(*png, png->find("pHYs") + 4) == 7874);
        CHECK(*write_png(draw(s, 200), 200) == *png);
        s.items.erase(s.items.begin());  // then without the background
    }
}

namespace {

/// Pixels from a list of colours, first row at the top.
Image pixels(int w, int h, const std::vector<Color>& c) {
    Image im;
    im.width = w;
    im.height = h;
    for (const Color v : c) im.rgba.insert(im.rgba.end(), {v.r, v.g, v.b, v.a});
    return im;
}

const Color kRed{255, 0, 0}, kGreen{0, 255, 0}, kBlue{0, 0, 255};

}  // namespace

TEST_CASE("image item: orientation, averages and partly covered pixels") {
    // 2 x 2 cells of 2 mm at one pixel per mm, lower left corner (1, 1).
    ImageItem item;
    item.pixels = pixels(2, 2, {kRed, kGreen, kBlue, {10, 20, 30}});
    item.box = {1, 1, 4, 4};
    Sheet s{6, 6, {item}};
    Image im = draw(s);
    CHECK(im.at(1, 1) == kRed);
    CHECK(im.at(2, 2) == kRed);
    CHECK(im.at(3, 2) == kGreen);
    CHECK(im.at(2, 3) == kBlue);
    CHECK(im.at(4, 4) == Color{10, 20, 30});
    CHECK(im.at(0, 1).a == 0);
    CHECK(im.at(5, 4).a == 0);
    // Half a pixel to the right: the first column is half covered, and the
    // pixel between red and green gets half of each.
    item.box.x = 1.5;
    s.items = {item};
    im = draw(s);
    CHECK(im.at(1, 1) == Color{255, 0, 0, 128});
    CHECK(im.at(3, 1) == Color{128, 128, 0});
    CHECK(im.at(5, 1) == Color{0, 255, 0, 128});
}

TEST_CASE("image item: a finer image is averaged, no row is left out") {
    // 4 x 1 cells on 1 x 1 mm: one quarter each.
    ImageItem item;
    item.pixels = pixels(4, 1, {{200, 0, 0}, {0, 100, 0}, {0, 0, 40}, {4, 4, 4}});
    item.box = {0, 0, 1, 1};
    CHECK(draw({1, 1, {item}}).at(0, 0) == Color{51, 26, 11});
    // 3 cells on 2 pixels: 2/3 of the first and 1/3 of the second.
    item.pixels = pixels(3, 1, {{90, 0, 0}, {0, 90, 0}, {0, 0, 90}});
    item.box = {0, 0, 2, 1};
    const Image im = draw({2, 1, {item}});
    CHECK(im.at(0, 0) == Color{60, 30, 0});
    CHECK(im.at(1, 0) == Color{0, 30, 60});
    // One white line in 1000 still shows: 255 / 100.
    Image fine;
    fine.width = 1;
    fine.height = 1000;
    fine.rgba.assign(4000, 0);
    for (std::size_t i = 3; i < 4000; i += 4) fine.rgba[i] = 255;
    fine.rgba[0] = fine.rgba[1] = fine.rgba[2] = 255;
    item.pixels = fine;
    item.box = {0, 0, 1, 10};
    CHECK(draw({1, 10, {item}}).at(0, 0) == Color{3, 3, 3});
}

TEST_CASE("image item: opacity and clipping") {
    // A transparent cell has no colour of its own: red stays red.
    ImageItem item;
    item.pixels = pixels(2, 1, {kRed, {0, 0, 0, 0}});
    item.box = {0, 0, 1, 1};
    CHECK(draw({1, 1, {item}}).at(0, 0) == Color{255, 0, 0, 128});
    // Over white: 255 (1 - 0.4) = 153.
    item.pixels = pixels(1, 1, {{255, 0, 0, 102}});
    item.box = {0, 0, 4, 4};
    CHECK(draw({4, 4, {box(0, 0, 4, 4, {255, 255, 255}), item}}).at(2, 2) ==
          Color{255, 153, 153});
    // The clip cuts at its exact edge and may lie outside.
    item.pixels = pixels(1, 1, {kBlue});
    item.clip = Rect{1.25, 0, 1.75, 4};
    const Image im = draw({4, 4, {item}});
    CHECK(im.at(0, 1).a == 0);
    CHECK(im.at(1, 1).a == 191);  // 0.75 * 255
    CHECK(im.at(2, 1) == kBlue);
    CHECK(im.at(3, 1).a == 0);
    item.clip = Rect{6, 0, 2, 2};
    CHECK(area(draw({4, 4, {item}})) == 0.0);
    // Larger than the page on all sides.
    item.clip.reset();
    item.box = {-10, -10, 30, 30};
    CHECK(area(draw({4, 4, {item}})) == 16.0);
}

TEST_CASE("image item: refuses what does not fit together") {
    ImageItem good;
    good.pixels = pixels(1, 1, {kRed});
    good.box = {0, 0, 1, 1};
    auto refused = [](const ImageItem& i) {
        const auto r = render_image({5, 5, {i}}, 100);
        return !r.has_value() && r.error().code == code::kSheetInvalid;
    };
    CHECK_FALSE(refused(good));
    ImageItem bad = good;
    bad.pixels.width = 2;
    CHECK(refused(bad));
    bad = good;
    bad.pixels = {};
    CHECK(refused(bad));
    bad = good;
    bad.box.width = 0.0;
    CHECK(refused(bad));
    bad = good;
    bad.box.x = std::nan("");
    CHECK(refused(bad));
}

TEST_CASE("stored image: colour table, repeats and the small PNG") {
    const Image four = pixels(2, 2, {kRed, kGreen, kRed, {0, 0, 0, 0}});
    const auto p = detail::make_palette(four);
    REQUIRE(p.has_value());
    CHECK(p->colors == std::vector<Color>{kRed, kGreen, {0, 0, 0, 0}});
    CHECK(p->index == std::string("\0\1\0\2", 4));
    const std::string png = detail::small_png(four);
    CHECK(static_cast<int>(png[25]) == 3);  // colour type: table
    CHECK(decode_png(png).rgba == four.rgba);

    const Image wide = detail::repeated(pixels(2, 1, {kRed, kBlue}), {2, 3});
    CHECK(wide.width == 4);
    CHECK(wide.height == 3);
    CHECK(wide.rgba == pixels(4, 3, {kRed, kRed, kBlue, kBlue,
                                     kRed, kRed, kBlue, kBlue,
                                     kRed, kRed, kBlue, kBlue}).rgba);

    // 256 colours fit a table, 257 do not.
    std::vector<Color> many;
    for (int i = 0; i < 257; ++i) {
        many.push_back({static_cast<std::uint8_t>(i % 256),
                        static_cast<std::uint8_t>(i / 256), 9});
    }
    const Image full = pixels(257, 1, many);
    CHECK_FALSE(detail::make_palette(full).has_value());
    CHECK(static_cast<int>(detail::small_png(full)[25]) == 2);  // RGB
    CHECK(decode_png(detail::small_png(full)).rgba == full.rgba);
    many.pop_back();
    CHECK(detail::make_palette(pixels(256, 1, many)).has_value());

    // Pixels of 0.45 mm become blocks of 5: 0.09 mm each.
    ImageItem item;
    item.pixels.width = 200;
    item.pixels.height = 1;
    item.box = {0, 0, 90, 10};
    CHECK(detail::sharp_repeat(item).x == 5);
    CHECK(detail::sharp_repeat(item).y == 1);  // no neighbour to blur with
    item.pixels.width = 1500;  // at most 2048 pixels
    CHECK(detail::sharp_repeat(item).x == 1);
    item.pixels.width = 3;
    CHECK(detail::sharp_repeat(item).x == 300);
}
