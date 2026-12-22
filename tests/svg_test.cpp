/// @file
/// The SVG writer. Oracles: the
/// y flip y_svg = height - y and the alignment arithmetic by hand with
/// FreeType's DejaVu advance widths; XML escaping by the XML 1.0 rules.

#include <cplotplot/error.hpp>
#include <cplotplot/svg.hpp>

#include <doctest/doctest.h>

#include "glyph_outline.hpp"
#include "png_test_reader.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;

std::string svg(const Sheet& s, SvgText text = SvgText::Outlines) {
    auto r = write_svg(s, {.text = text});
    REQUIRE(r.has_value());
    return *r;
}

/// The value of attribute @p name in the first element starting at or
/// after @p from that has it.
std::string attr(const std::string& doc, const std::string& name,
                 std::size_t from = 0) {
    const std::string key = " " + name + "=\"";
    const std::size_t at = doc.find(key, from);
    REQUIRE(at != std::string::npos);
    const std::size_t v = at + key.size();
    return doc.substr(v, doc.find('"', v) - v);
}

double num(const std::string& s) { return std::strtod(s.c_str(), nullptr); }

}  // namespace

TEST_CASE("svg: root, paths with the y axis flipped, line types") {
    Sheet s = make_sheet(PageFormat::A4);
    s.items.emplace_back(polyline(std::vector<Point>{{10, 20}, {30, 40}},
                                  false, Stroke{kThinLineMm}, "line"));
    s.items.emplace_back(polyline(std::vector<Point>{{1, 2}, {3, 4}}, false,
                                  Stroke{.width_mm = 0.5, .dash_mm = {6.0, 1.5}}, ""));
    PathItem tri = polyline(std::vector<Point>{{5, 5}, {8, 6}, {5, 7}}, false,
                            Stroke{}, "");
    tri.stroke.reset();
    tri.fill = Color{};
    s.items.emplace_back(tri);
    PathItem curve;
    curve.start = {0, 0};
    curve.curve_to({1, 2}, {3, 4}, {5, 6});
    curve.stroke = Stroke{};
    s.items.emplace_back(curve);
    const std::string doc = svg(s);
    CHECK(doc.rfind("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg ", 0) ==
          0);
    CHECK(attr(doc, "width") == "297mm");
    CHECK(attr(doc, "height") == "210mm");
    CHECK(attr(doc, "viewBox") == "0 0 297 210");
    CHECK(doc.find("<path d=\"M10 190L30 170\" fill=\"none\" "
                   "stroke=\"#000000\" stroke-width=\"0.25\"/>") !=
          std::string::npos);
    CHECK(doc.find("stroke-width=\"0.5\" stroke-dasharray=\"6 1.5\"/>") !=
          std::string::npos);
    // A filled path is closed even when the item is not.
    CHECK(doc.find("<path d=\"M5 205L8 204 5 203Z\" fill=\"#000000\"/>") != std::string::npos);
    CHECK(doc.find("d=\"M0 210C1 208 3 206 5 204\"") != std::string::npos);
    CHECK(doc.substr(doc.size() - 12) == "</g>\n</svg>\n");
}

TEST_CASE("svg: text at the PDF's baseline start, escaped") {
    Sheet s = make_sheet(PageFormat::A4);
    TextItem a;
    a.at = {150, 100};
    a.size_mm = 5.0;
    a.text = "A";
    a.h_align = HAlign::Center;
    a.v_align = VAlign::Middle;
    s.items.emplace_back(a);
    TextItem w;
    w.at = {200, 100};
    w.size_mm = 4.0;
    w.text = "W";
    w.h_align = HAlign::Right;
    w.v_align = VAlign::Top;
    w.angle_deg = 90.0;
    s.items.emplace_back(w);
    TextItem e;
    e.at = {10, 10};
    e.text = "a<b & \"c\" 'Ø 25.4 ′ µm'";
    s.items.emplace_back(e);
    const std::string doc = svg(s, SvgText::Text);
    const std::size_t t0 = doc.find("<text");
    REQUIRE(t0 != std::string::npos);
    // 'A' advance 1401, cap 1493 of 2048 (FreeType).
    CHECK(std::abs(num(attr(doc, "x", t0)) - (150 - 0.5 * 1401 * 5.0 / 2048)) <=
          0.5e-4);
    CHECK(std::abs(num(attr(doc, "y", t0)) -
                   (210 - (100 - 0.5 * 1493 * 5.0 / 2048))) <= 0.5e-4);
    CHECK(attr(doc, "font-size", t0) == "5");
    const std::size_t t1 = doc.find("<text", t0 + 1);
    const double x1 = 200 + 1493 * 4.0 / 2048;
    const double y1 = 210 - (100 - 2025 * 4.0 / 2048);
    CHECK(std::abs(num(attr(doc, "x", t1)) - x1) <= 0.5e-4);
    CHECK(std::abs(num(attr(doc, "y", t1)) - y1) <= 0.5e-4);
    CHECK(attr(doc, "transform", t1) ==
          "rotate(-90 " + attr(doc, "x", t1) + " " + attr(doc, "y", t1) + ")");
    CHECK(doc.find(">a&lt;b &amp; &quot;c&quot; &apos;Ø 25.4 ′ "
                   "µm&apos;</text>") != std::string::npos);
    CHECK(doc.find("font-family=\"DejaVu Sans\"") != std::string::npos);
}

TEST_CASE("svg: deterministic; refuses what the PDF writer refuses") {
    Sheet s = make_sheet(PageFormat::Letter);
    s.items.emplace_back(
        circle({100, 100}, 10, Stroke{.dash_mm = {6, 0.75, 0.125, 0.75}},
               std::nullopt, ""));
    const std::string a = svg(s);
    CHECK(svg(s) == a);
    CHECK(attr(a, "width") == "279.4mm");
    CHECK(attr(a, "height") == "215.9mm");
    TextItem bad;
    bad.text = "\U0010FFFD";
    s.items.emplace_back(bad);
    const auto r = write_svg(s);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().code == code::kFontMissingGlyph);
    Sheet nan = make_sheet(PageFormat::A4);
    nan.height_mm = std::nan("");
    const auto r2 = write_svg(nan);
    REQUIRE_FALSE(r2.has_value());
    CHECK(r2.error().code == code::kSheetInvalid);
}

TEST_CASE("svg: colours, opacity, caps, joins and the dash offset") {
    Sheet s{40, 30, {}};
    PathItem p = polyline(std::vector<Point>{{1, 2}, {3, 4}}, true,
                          Stroke{.width_mm = 0.5,
                                 .color = {76, 114, 176, 51},
                                 .dash_mm = {2, 1},
                                 .dash_offset_mm = 0.5,
                                 .cap = LineCap::Round,
                                 .join = LineJoin::Miter},
                          "");
    p.fill = Color{255, 0, 16};
    s.items.emplace_back(p);
    // 51 / 255 = 0.2.
    CHECK(svg(s).find("<path d=\"M1 28L3 26Z\" fill=\"#ff0010\" "
                      "stroke=\"#4c72b0\" stroke-opacity=\"0.2\" "
                      "stroke-width=\"0.5\" stroke-linecap=\"round\" "
                      "stroke-linejoin=\"miter\" stroke-dasharray=\"2 1\" "
                      "stroke-dashoffset=\"0.5\"/>") != std::string::npos);
}

TEST_CASE("svg: neighbours share one clip group, markers one shape") {
    Sheet s{40, 30, {}};
    PathItem p = polyline(std::vector<Point>{{0, 0}, {40, 30}}, false,
                          Stroke{}, "");
    p.clip = Rect{10, 5, 20, 15};
    s.items.emplace_back(p);
    s.items.emplace_back(p);
    MarkerItem m;
    m.shape = polyline(std::vector<Point>{{-1, -1}, {1, -1}, {0, 1}}, true,
                       Stroke{}, "");
    m.shape.stroke.reset();
    m.shape.fill = Color{1, 2, 3};
    m.at = {{12, 7}, {20, 10}};
    m.clip = p.clip;
    s.items.emplace_back(m);
    p.clip.reset();
    s.items.emplace_back(p);
    const std::string doc = svg(s);
    auto count = [&](const std::string& what) {
        std::size_t n = 0;
        for (std::size_t at = doc.find(what); at != std::string::npos;
             at = doc.find(what, at + 1)) ++n;
        return n;
    };
    CHECK(count("<clipPath ") == 1);
    CHECK(count("<g clip-path=") == 1);
    // y from the top: 30 - 5 - 15 = 10.
    CHECK(doc.find("<rect x=\"10\" y=\"10\" width=\"20\" height=\"15\"/>") !=
          std::string::npos);
    CHECK(count("<path id=\"m") == 1);
    CHECK(count("d=\"M-1 1L1 1 0 -1Z\"") == 1);
    CHECK(count("<use ") == 2);
    CHECK(doc.find("x=\"12\" y=\"23\"/>") != std::string::npos);
    CHECK(doc.find("x=\"20\" y=\"20\"/>") != std::string::npos);
    // Every opened group is closed.
    CHECK(count("<g") == count("</g>"));
}

TEST_CASE("svg: text as outlines keeps the text for screen readers") {
    Sheet s{40, 30, {}};
    TextItem t;
    t.at = {10, 10};
    t.size_mm = 2.048;  // 0.001 mm per font unit
    t.text = "A&A";
    s.items.emplace_back(t);
    t.weight = FontWeight::Bold;
    t.angle_deg = 90;
    s.items.emplace_back(t);
    const std::string doc = svg(s);
    CHECK(doc.find("<text") == std::string::npos);
    CHECK(doc.find("aria-label=\"A&amp;A\"") != std::string::npos);
    CHECK(doc.find("matrix(0.001 0 0 -0.001 10 20)") != std::string::npos);
    CHECK(doc.find("matrix(0 -0.001 -0.001 0 10 20)") != std::string::npos);
    // 'A' is stored once per weight: advance 1401 regular, 1585 bold, and
    // '&' 1597 regular (FreeType).
    CHECK(doc.find("x=\"1401\"/>") != std::string::npos);
    CHECK(doc.find("x=\"" + std::to_string(1401 + 1597) + "\"/>") !=
          std::string::npos);
    CHECK(doc.find("x=\"1585\"/>") != std::string::npos);
}

TEST_CASE("glyph outlines: known shapes and refused input") {
    // 'l' of DejaVu Sans is one upright bar: x 193 to 377, y 0 to 1556.
    const auto l = detail::builtin_outline(FontWeight::Regular,
                                           dejavu_sans().glyph(U'l'));
    REQUIRE(l.size() == 1);
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (const auto& g : l[0].segments) {
        CHECK_FALSE(g.curve);
        x0 = std::min(x0, g.to.x);
        x1 = std::max(x1, g.to.x);
        y0 = std::min(y0, g.to.y);
        y1 = std::max(y1, g.to.y);
    }
    CHECK(x0 == 193);
    CHECK(x1 == 377);
    CHECK(y0 == 0);
    CHECK(y1 == 1556);
    CHECK(detail::builtin_outline(FontWeight::Regular,
                                  dejavu_sans().glyph(U' ')).empty());
    // 'o' has an outside and an inside; 'ä' is a composite: 'a' + 2 dots.
    CHECK(detail::builtin_outline(FontWeight::Bold,
                                  builtin_font(FontWeight::Bold).glyph(U'o'))
              .size() == 2);
    CHECK(detail::builtin_outline(FontWeight::Regular,
                                  dejavu_sans().glyph(U'ä')).size() == 4);
    // Every glyph of both fonts reads, and closes its contours.
    for (const FontWeight w : {FontWeight::Regular, FontWeight::Bold}) {
        const auto ttf = w == FontWeight::Bold ? dejavu_sans_bold_ttf()
                                               : dejavu_sans_ttf();
        bool closed = true;
        const std::uint16_t n = builtin_font(w).glyph_count();
        for (std::uint16_t g = 0; g < n; ++g) {
            const auto o = detail::glyph_outline(ttf, g);
            REQUIRE(o.has_value());
            for (const auto& c : *o) {
                closed = closed && !c.segments.empty() &&
                         c.segments.back().to == c.start;
            }
        }
        CHECK(closed);
        CHECK_FALSE(detail::glyph_outline(ttf, n).has_value());
        CHECK_FALSE(detail::glyph_outline(ttf.first(5000), 36).has_value());
    }
}

namespace {

/// Decode base64 (RFC 4648) by looking every digit up.
std::string from_base64(const std::string& s) {
    const std::string digits =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    REQUIRE(s.size() % 4 == 0);
    std::string out;
    unsigned bits = 0;
    int have = 0;
    for (const char c : s) {
        if (c == '=') break;
        const std::size_t v = digits.find(c);
        REQUIRE(v != std::string::npos);
        bits = (bits << 6 | static_cast<unsigned>(v)) & 0xFFFFu;
        have += 6;
        if (have >= 8) {
            have -= 8;
            out.push_back(static_cast<char>(bits >> have & 0xFFu));
        }
    }
    return out;
}

}  // namespace

TEST_CASE("svg: an image is embedded once, sharp and the right way up") {
    // Three lengths of the PNG file cover all endings of base64.
    for (int w = 1; w <= 6; ++w) {
        ImageItem item;
        item.pixels.width = w;
        item.pixels.height = 1;
        for (int i = 0; i < w; ++i) {
            const auto v = static_cast<std::uint8_t>(40 * i);
            item.pixels.rgba.insert(item.pixels.rgba.end(), {v, 7, 9, 255});
        }
        // 0.05 mm per pixel is fine enough to be stored as it is.
        item.box = {10, 20, 0.05 * w, 5};
        const std::string doc = svg({100, 80, {item}});
        const std::size_t at = doc.find("<image");
        REQUIRE(at != std::string::npos);
        CHECK(num(attr(doc, "x", at)) == 10);
        CHECK(num(attr(doc, "y", at)) == 55);  // 80 - 20 - 5
        CHECK(num(attr(doc, "width", at)) == doctest::Approx(0.05 * w));
        CHECK(num(attr(doc, "height", at)) == 5);
        CHECK(attr(doc, "preserveAspectRatio", at) == "none");
        CHECK(doc.find("image-rendering") == std::string::npos);
        const std::string data = attr(doc, "xlink:href", at);
        const std::string head = "data:image/png;base64,";
        REQUIRE(data.substr(0, head.size()) == head);
        const Image back =
            test::decode_png(from_base64(data.substr(head.size())));
        CHECK(back.width == w);
        CHECK(back.rgba == item.pixels.rgba);
    }
    // Large pixels are repeated, and the viewer is asked not to blur them.
    ImageItem large;
    large.pixels = {2, 1, {1, 2, 3, 255, 4, 5, 6, 255}};
    large.box = {0, 0, 0.6, 1};
    large.clip = Rect{0, 0, 0.5, 1};
    const std::string doc = svg({10, 10, {large}});
    CHECK(doc.find("<g clip-path") < doc.find("<image"));
    CHECK(doc.find("image-rendering:pixelated") != std::string::npos);
    const std::string data = attr(doc, "xlink:href", doc.find("<image"));
    const Image back = test::decode_png(from_base64(data.substr(22)));
    CHECK(back.width == 6);  // 0.3 mm in three blocks each
    CHECK(back.at(2, 0) == Color{1, 2, 3});
    CHECK(back.at(3, 0) == Color{4, 5, 6});
}
