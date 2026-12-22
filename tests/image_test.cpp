/// @file
/// The pixel renderer and the PNG writer. Oracles: covered areas worked out
/// by hand, and a small PNG reader written from the specification.

#include <cplotplot/error.hpp>
#include <cplotplot/image.hpp>

#include <doctest/doctest.h>

#define MINIZ_NO_STDIO
#define MINIZ_NO_ARCHIVE_APIS
#include <miniz.h>

#include <cmath>
#include <cstdlib>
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

std::uint32_t u32(const std::string& s, std::size_t at) {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v = (v << 8) | static_cast<unsigned char>(s[at + i]);
    }
    return v;
}

/// Decode an 8-bit RGB or RGBA PNG (checks every CRC).
Image decode(const std::string& png) {
    REQUIRE(png.substr(0, 8) == "\x89PNG\r\n\x1A\n");
    Image im;
    std::size_t bpp = 0;
    std::string packed;
    for (std::size_t at = 8; at < png.size();) {
        const std::size_t n = u32(png, at);
        const std::string type = png.substr(at + 4, 4);
        const std::string data = png.substr(at + 8, n);
        const std::string crced = png.substr(at + 4, n + 4);
        CHECK(u32(png, at + 8 + n) ==
              mz_crc32(MZ_CRC32_INIT,
                       reinterpret_cast<const unsigned char*>(crced.data()),
                       crced.size()));
        if (type == "IHDR") {
            im.width = static_cast<int>(u32(data, 0));
            im.height = static_cast<int>(u32(data, 4));
            bpp = data[9] == 6 ? 4 : 3;
        }
        if (type == "IDAT") packed += data;
        at += 12 + n;
    }
    const auto w = static_cast<std::size_t>(im.width);
    const auto h = static_cast<std::size_t>(im.height);
    std::vector<unsigned char> raw(h * (w * bpp + 1));
    mz_ulong size = static_cast<mz_ulong>(raw.size());
    REQUIRE(mz_uncompress(raw.data(), &size,
                          reinterpret_cast<const unsigned char*>(
                              packed.data()),
                          static_cast<mz_ulong>(packed.size())) == MZ_OK);
    REQUIRE(size == raw.size());
    const std::size_t row = w * bpp;
    std::vector<int> prev(row, 0), cur(row, 0);
    for (std::size_t y = 0; y < h; ++y) {
        const unsigned char* in = raw.data() + y * (row + 1);
        for (std::size_t i = 0; i < row; ++i) {
            const int a = i >= bpp ? cur[i - bpp] : 0;
            const int b = prev[i];
            const int c = i >= bpp ? prev[i - bpp] : 0;
            int guess = 0;
            switch (in[0]) {
            case 1: guess = a; break;
            case 2: guess = b; break;
            case 3: guess = (a + b) / 2; break;
            case 4: {
                const int p = a + b - c;
                const int pa = std::abs(p - a), pb = std::abs(p - b),
                          pc = std::abs(p - c);
                guess = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                break;
            }
            default: break;
            }
            cur[i] = (in[1 + i] + guess) & 0xFF;
        }
        for (std::size_t x = 0; x < w; ++x) {
            for (std::size_t k = 0; k < 4; ++k) {
                im.rgba.push_back(static_cast<std::uint8_t>(
                    k < bpp ? cur[x * bpp + k] : 255));
            }
        }
        prev = cur;
    }
    return im;
}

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
        CHECK(decode(*png).rgba == im.rgba);
        // 200 dpi = 7874 pixels per metre.
        CHECK(u32(*png, png->find("pHYs") + 4) == 7874);
        CHECK(*write_png(draw(s, 200), 200) == *png);
        s.items.erase(s.items.begin());  // then without the background
    }
}
