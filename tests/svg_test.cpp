/// @file
/// The SVG writer. Oracles: the
/// y flip y_svg = height - y and the alignment arithmetic by hand with
/// FreeType's DejaVu advance widths; XML escaping by the XML 1.0 rules.

#include <cplotplot/error.hpp>
#include <cplotplot/svg.hpp>

#include <doctest/doctest.h>

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;

std::string svg(const Sheet& s) {
    auto r = write_svg(s);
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
                                  Stroke{kThickLineMm, LineType::Dashed}, ""));
    PathItem tri = polyline(std::vector<Point>{{5, 5}, {8, 6}, {5, 7}}, false,
                            Stroke{}, "");
    tri.paint = Paint::Fill;
    s.items.emplace_back(tri);
    PathItem curve;
    curve.start = {0, 0};
    curve.curve_to({1, 2}, {3, 4}, {5, 6});
    s.items.emplace_back(curve);
    const std::string doc = svg(s);
    CHECK(doc.rfind("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg ", 0) ==
          0);
    CHECK(attr(doc, "width") == "297mm");
    CHECK(attr(doc, "height") == "210mm");
    CHECK(attr(doc, "viewBox") == "0 0 297 210");
    CHECK(doc.find("<path d=\"M 10 190 L 30 170\" fill=\"none\" "
                   "stroke=\"#000\" stroke-width=\"0.25\"/>") !=
          std::string::npos);
    CHECK(doc.find("stroke-width=\"0.5\" stroke-dasharray=\"6 1.5\"/>") !=
          std::string::npos);
    // A filled path is closed even when the item is not.
    CHECK(doc.find("<path d=\"M 5 205 L 8 204 L 5 203 Z\" fill=\"#000\" "
                   "stroke=\"none\"/>") != std::string::npos);
    CHECK(doc.find("d=\"M 0 210 C 1 208 3 206 5 204\"") != std::string::npos);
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
    w.rotation = TextRotation::Ccw90;
    s.items.emplace_back(w);
    TextItem e;
    e.at = {10, 10};
    e.text = "a<b & \"c\" 'Ø 25.4 ′ µm'";
    s.items.emplace_back(e);
    const std::string doc = svg(s);
    const std::size_t t0 = doc.find("<text");
    REQUIRE(t0 != std::string::npos);
    // 'A' advance 1401, cap 1493 of 2048 (FreeType).
    CHECK(std::abs(num(attr(doc, "x", t0)) - (150 - 0.5 * 1401 * 5.0 / 2048)) <=
          0.5e-6);
    CHECK(std::abs(num(attr(doc, "y", t0)) -
                   (210 - (100 - 0.5 * 1493 * 5.0 / 2048))) <= 0.5e-6);
    CHECK(attr(doc, "font-size", t0) == "5");
    const std::size_t t1 = doc.find("<text", t0 + 1);
    const double x1 = 200 + 1493 * 4.0 / 2048;
    const double y1 = 210 - (100 - 2025 * 4.0 / 2048);
    CHECK(std::abs(num(attr(doc, "x", t1)) - x1) <= 0.5e-6);
    CHECK(std::abs(num(attr(doc, "y", t1)) - y1) <= 0.5e-6);
    CHECK(attr(doc, "transform", t1) ==
          "rotate(-90 " + attr(doc, "x", t1) + " " + attr(doc, "y", t1) + ")");
    CHECK(doc.find(">a&lt;b &amp; &quot;c&quot; &apos;Ø 25.4 ′ "
                   "µm&apos;</text>") != std::string::npos);
    CHECK(doc.find("font-family=\"DejaVu Sans\"") != std::string::npos);
}

TEST_CASE("svg: deterministic; refuses what the PDF writer refuses") {
    Sheet s = make_sheet(PageFormat::Letter);
    s.items.emplace_back(
        circle({100, 100}, 10, Stroke{kThinLineMm, LineType::Chain},
               Paint::Stroke, ""));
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
