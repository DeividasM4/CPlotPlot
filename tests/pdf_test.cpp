/// @file
/// The PDF writer read back with the test reader (pdf_test_reader.hpp, no shared code). Oracles: the
/// cross-reference offsets found by searching the bytes, 1 mm = 72/25.4
/// pt by hand, ISO 216 / Letter sizes, FreeType's DejaVu advance widths
/// (font_test.cpp) for the alignment arithmetic, the outlines of the font,
/// and the strings of the display list through the ToUnicode CMap.

#include <cplotplot/version.hpp>
#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>
#include <cplotplot/pdf.hpp>

#include "pdf_test_reader.hpp"
#include "sfnt_test_reader.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace cplotplot;
namespace t = cplotplot::test;

const std::string kMicro = "Ø 25.4 ′ µm";  // Ø 25.4 ′ µm

/// mm -> pt by hand.
double pt(double mm) { return mm * 72.0 / 25.4; }

/// Three pages: A4 with lines, a dashed thick path, a filled triangle,
/// a circle and four texts; A3 with one chain line; Letter empty.
std::vector<Sheet> sample() {
    Sheet a4 = make_sheet(PageFormat::A4);
    a4.items.emplace_back(polyline(std::vector<Point>{{10, 20}, {30, 40}},
                                   false, Stroke{kThinLineMm}, "line"));
    a4.items.emplace_back(polyline(
        std::vector<Point>{{50, 20}, {80, 20}, {80, 60}}, false,
        Stroke{.width_mm = 0.5, .dash_mm = {6.0, 1.5}}, "dashed"));
    PathItem tri = polyline(std::vector<Point>{{5, 5}, {8, 6}, {5, 7}}, true,
                            Stroke{}, "arrow");
    tri.stroke.reset();
    tri.fill = Color{};
    a4.items.emplace_back(tri);
    a4.items.emplace_back(
        circle({200, 150}, 3.0, Stroke{kThinLineMm}, std::nullopt, "circle"));
    TextItem micro;
    micro.at = {100, 50};
    micro.size_mm = 3.5;
    micro.text = kMicro;
    a4.items.emplace_back(micro);
    TextItem centred;
    centred.at = {150, 100};
    centred.size_mm = 5.0;
    centred.text = "A";
    centred.h_align = HAlign::Center;
    centred.v_align = VAlign::Middle;
    a4.items.emplace_back(centred);
    TextItem up;
    up.at = {200, 100};
    up.size_mm = 4.0;
    up.text = "W";
    up.h_align = HAlign::Right;
    up.v_align = VAlign::Top;
    up.angle_deg = 90.0;
    a4.items.emplace_back(up);
    TextItem empty;  // writes nothing
    empty.at = {1, 1};
    a4.items.emplace_back(empty);

    Sheet a3 = make_sheet(PageFormat::A3);
    a3.items.emplace_back(polyline(std::vector<Point>{{0, 148.5}, {420, 148.5}},
                                   false, Stroke{.dash_mm = {6.0, 0.75, 0.125, 0.75}},
                                   "axis"));
    return {a4, a3, make_sheet(PageFormat::Letter)};
}

std::string write(const std::vector<Sheet>& sheets, const PdfInfo& info = {}) {
    auto r = write_pdf(sheets, info);
    REQUIRE(r.has_value());
    return *r;
}

/// The number before @p op in a token list, at the first occurrence of the
/// sequence of tokens ending in op.
double number(const std::string& s) { return std::strtod(s.c_str(), nullptr); }

/// Index of the first token equal to @p tok at or after @p from.
std::size_t find_tok(const std::vector<std::string>& v, const std::string& tok,
                     std::size_t from = 0) {
    for (std::size_t i = from; i < v.size(); ++i) {
        if (v[i] == tok) return i;
    }
    FAIL("token not found: " << tok);
    return v.size();
}

/// The text of a Tj hex string through the ToUnicode map.
std::u32string decode_tj(const std::string& hex,
                         const std::map<std::uint32_t, std::u32string>& map) {
    REQUIRE(hex.front() == '<');
    REQUIRE(hex.back() == '>');
    std::u32string out;
    for (std::size_t k = 1; k + 4 <= hex.size() - 1; k += 4) {
        const std::uint32_t code = t::hex_value(hex.substr(k, 4));
        REQUIRE(map.count(code) == 1);
        out += map.at(code);
    }
    return out;
}

/// Pages in /Kids order.
std::vector<std::size_t> pages(const t::PdfDoc& d) {
    const std::string cat = t::object(d, 1);
    CHECK(cat.find("/Type /Catalog") != std::string::npos);
    const std::string tree = t::object(d, t::dict_ref(cat, "/Pages "));
    CHECK(tree.find("/Type /Pages") != std::string::npos);
    std::vector<std::size_t> out;
    std::size_t i = tree.find("/Kids [") + 7;
    while (tree[i] != ']') {
        out.push_back(t::parse_uint(tree, i));
        REQUIRE(tree.compare(i, 4, " 0 R") == 0);
        i += 4;
        if (tree[i] == ' ') ++i;
    }
    CHECK(t::dict_uint(tree, "/Count ") == out.size());
    return out;
}

}  // namespace

TEST_CASE("pdf: cross-reference table, trailer and page tree") {
    const t::PdfDoc d = t::read_pdf(write(sample()));
    // read_pdf checked every offset; the table has no gaps: 3 + 5 font
    // objects + 2 per page.
    CHECK(d.offsets.size() == 1 + 8 + 2 * 3);
    CHECK(t::dict_uint(d.trailer, "/Size ") == d.offsets.size());
    CHECK(t::dict_ref(d.trailer, "/Root ") == 1);
    const std::size_t info = t::dict_ref(d.trailer, "/Info ");
    CHECK(t::object(d, info).find("/Producer (CPlotPlot " +
                                  std::string(cplotplot::version()) + ")") !=
          std::string::npos);
    // /ID: two equal 16-byte hex strings.
    const std::size_t id = d.trailer.find("/ID [<");
    REQUIRE(id != std::string::npos);
    const std::string a = d.trailer.substr(id + 6, 32);
    CHECK(d.trailer.substr(id + 38, 4) == "> <" + a.substr(0, 1));
    CHECK(d.trailer.substr(id + 41, 32) == a);
    // Every object is listed: count the "obj" headers in the file.
    std::size_t objs = 0;
    for (std::size_t n = 1; n < d.offsets.size(); ++n) {
        if (d.bytes.find("\n" + std::to_string(n) + " 0 obj\n") !=
            std::string::npos) {
            ++objs;
        }
    }
    CHECK(objs == d.offsets.size() - 1);
    CHECK(pages(d).size() == 3);
}

TEST_CASE("pdf: landscape MediaBox per page, no /Rotate") {
    const t::PdfDoc d = t::read_pdf(write(sample()));
    const std::vector<std::size_t> p = pages(d);
    REQUIRE(p.size() == 3);
    // Points by hand: A4 297 x 210 mm, A3 420 x 297 mm, Letter 792 x 612.
    CHECK(t::object(d, p[0]).find("/MediaBox [0 0 841.8898 595.2756]") !=
          std::string::npos);
    CHECK(t::object(d, p[1]).find("/MediaBox [0 0 1190.5512 841.8898]") !=
          std::string::npos);
    CHECK(t::object(d, p[2]).find("/MediaBox [0 0 792 612]") !=
          std::string::npos);
    CHECK(d.bytes.find("/Rotate") == std::string::npos);
    for (const std::size_t n : p) {
        CHECK(t::object(d, n).find("/Parent 2 0 R") != std::string::npos);
    }
    // Only the page with text has the font resource.
    CHECK(t::object(d, p[0]).find("/Font << /F1 4 0 R >>") != std::string::npos);
    CHECK(t::object(d, p[1]).find("/Resources << >>") != std::string::npos);
}

TEST_CASE("pdf: path operators and coordinates in points") {
    const t::PdfDoc d = t::read_pdf(write(sample()));
    const std::vector<std::size_t> p = pages(d);
    const std::string cs = t::stream(d, t::dict_ref(t::object(d, p[0]),
                                                    "/Contents "));
    const auto tok = t::tokens(cs);
    // Thin solid line 10,20 -> 30,40 mm.
    std::size_t i = find_tok(tok, "w");
    CHECK(tok[i - 1] == "0.7087");  // 0.25 mm
    i = find_tok(tok, "m", i);
    CHECK(std::abs(number(tok[i - 2]) - pt(10)) <= 0.5e-4);
    CHECK(std::abs(number(tok[i - 1]) - pt(20)) <= 0.5e-4);
    CHECK(tok[i + 3] == "l");
    CHECK(tok[i + 4] == "S");
    CHECK(std::abs(number(tok[i + 1]) - pt(30)) <= 0.5e-4);
    CHECK(std::abs(number(tok[i + 2]) - pt(40)) <= 0.5e-4);
    // Dashed 0.5 mm: width 1.4173 pt, dashes 6 mm and 1.5 mm.
    i = find_tok(tok, "w", i);
    CHECK(tok[i - 1] == "1.4173");
    CHECK(tok[i + 1] == "[17.0079");
    CHECK(tok[i + 2] == "4.252]");
    CHECK(tok[i + 3] == "0");
    CHECK(tok[i + 4] == "d");
    // The filled triangle closes and fills, without changing the width.
    i = find_tok(tok, "f", i);
    CHECK(tok[i - 1] == "h");
    // The circle: Bézier curves ("c"), closed, ending back at (203, 150).
    i = find_tok(tok, "c", i);
    CHECK(std::abs(number(tok[i - 6]) - pt(203)) <= 0.5e-4);  // c1.x
    const std::size_t stroke = find_tok(tok, "S", i);
    CHECK(tok[stroke - 1] == "h");
    CHECK(tok[stroke - 2] == "c");
    CHECK(std::abs(number(tok[stroke - 4]) - pt(203)) <= 0.5e-4);
    CHECK(std::abs(number(tok[stroke - 3]) - pt(150)) <= 0.5e-4);
    // A3 page: chain line [24d 3d 0.5d 3d], d = 0.25 mm.
    const std::string cs3 = t::stream(d, t::dict_ref(t::object(d, p[1]),
                                                     "/Contents "));
    CHECK(cs3.find("[17.0079 2.126 0.3543 2.126] 0 d") != std::string::npos);
    // Letter page: only the initial state.
    CHECK(t::stream(d, t::dict_ref(t::object(d, p[2]), "/Contents ")) ==
          "0 G 0 g 0 J 1 j\n");
}

TEST_CASE("pdf: text through ToUnicode and the alignment arithmetic") {
    const t::PdfDoc d = t::read_pdf(write(sample()));
    const std::vector<std::size_t> p = pages(d);
    const std::string cs = t::stream(d, t::dict_ref(t::object(d, p[0]),
                                                    "/Contents "));
    const std::string type0 = t::object(d, 4);
    CHECK(type0.find("/Subtype /Type0") != std::string::npos);
    CHECK(type0.find("+DejaVuSans ") != std::string::npos);
    CHECK(type0.find("/Encoding /Identity-H") != std::string::npos);
    const auto map = t::to_unicode(t::stream(d, t::dict_ref(type0,
                                                           "/ToUnicode ")));
    const auto tok = t::tokens(cs);
    std::vector<std::u32string> texts;
    std::vector<std::vector<double>> tm;
    for (std::size_t i = 0; i < tok.size(); ++i) {
        if (tok[i] == "Tj") texts.push_back(decode_tj(tok[i - 1], map));
        if (tok[i] == "Tm") {
            std::vector<double> m;
            for (std::size_t k = 6; k >= 1; --k) m.push_back(number(tok[i - k]));
            tm.push_back(m);
        }
    }
    REQUIRE(texts.size() == 3);  // the empty text writes nothing
    CHECK(texts[0] == U"Ø 25.4 ′ µm");
    CHECK(texts[1] == U"A");
    CHECK(texts[2] == U"W");
    REQUIRE(tm.size() == 3);
    const double tol = 0.5e-4 + 1e-9;
    // Left, baseline at (100, 50) mm.
    CHECK(tm[0][0] == 1.0);
    CHECK(std::abs(tm[0][4] - pt(100)) <= tol);
    CHECK(std::abs(tm[0][5] - pt(50)) <= tol);
    // Centred 'A' (advance 1401, cap 1493 of 2048) at 5 mm, middle.
    CHECK(std::abs(tm[1][4] - pt(150 - 0.5 * 1401 * 5.0 / 2048)) <= tol);
    CHECK(std::abs(tm[1][5] - pt(100 - 0.5 * 1493 * 5.0 / 2048)) <= tol);
    // 'W' (2025) rotated 90 degrees, right/top at (200, 100), 4 mm: the
    // baseline starts at x = 200 + cap, y = 100 - width.
    CHECK(tm[2][0] == 0.0);
    CHECK(tm[2][1] == 1.0);
    CHECK(tm[2][2] == -1.0);
    CHECK(tm[2][3] == 0.0);
    CHECK(std::abs(tm[2][4] - pt(200 + 1493 * 4.0 / 2048)) <= tol);
    CHECK(std::abs(tm[2][5] - pt(100 - 2025 * 4.0 / 2048)) <= tol);
    // Font size 3.5 mm = 9.9213 pt.
    CHECK(cs.find("/F1 9.9213 Tf") != std::string::npos);
}

TEST_CASE("pdf: font objects embed the glyphs used, with W widths") {
    const t::PdfDoc d = t::read_pdf(write(sample()));
    const std::string cid = t::object(d, 5);
    CHECK(cid.find("/Subtype /CIDFontType2") != std::string::npos);
    CHECK(cid.find("/CIDToGIDMap /Identity") != std::string::npos);
    CHECK(cid.find("/Registry (Adobe) /Ordering (Identity) /Supplement 0") !=
          std::string::npos);
    // W: glyph id -> width in 1/1000 em, read back here.
    std::map<std::uint32_t, double> w;
    {
        const std::size_t at = cid.find("/W [") + 4;
        auto tok = t::tokens(cid.substr(at, cid.rfind(" ]") - at));
        std::size_t i = 0;
        while (i < tok.size()) {
            std::uint32_t g = static_cast<std::uint32_t>(number(tok[i++]));
            REQUIRE(tok[i].front() == '[');
            tok[i].erase(0, 1);  // first width follows the bracket
            bool end = false;
            while (!end) {
                std::string v = tok[i++];
                end = v.back() == ']';
                if (end) v.pop_back();
                w[g++] = number(v);
            }
        }
    }
    // Codes count up in order of first use. Ø 1612, µ 1303, W 2025 font
    // units of 2048 (FreeType).
    const std::u32string order = U"Ø 25.4′µmAW";
    CHECK(w.at(1) == 787.109375);
    CHECK(w.at(8) == 636.230469);
    CHECK(w.at(11) == doctest::Approx(988.769531).epsilon(1e-12));
    CHECK(w.size() == 11);  // Ø space 2 5 . 4 ′ µ m A W
    const std::string desc = t::object(d, t::dict_ref(cid, "/FontDescriptor "));
    CHECK(desc.find("/Type /FontDescriptor") != std::string::npos);
    // One name in all three objects: six capitals, plus sign, font name.
    const std::size_t name_at = desc.find("/FontName /") + 11;
    const std::string name = desc.substr(name_at, 17);
    for (std::size_t i = 0; i < 6; ++i) {
        CHECK((name[i] >= 'A' && name[i] <= 'Z'));
    }
    CHECK(name.substr(6) == "+DejaVuSans");
    CHECK(cid.find("/BaseFont /" + name + " ") != std::string::npos);
    CHECK(t::object(d, 4).find("/BaseFont /" + name + " ") !=
          std::string::npos);
    // Ascent 1901, Descent -483, CapHeight 1493 in 1/1000 em.
    CHECK(desc.find("/Ascent 928.222656") != std::string::npos);
    CHECK(desc.find("/Descent -235.839844") != std::string::npos);
    CHECK(desc.find("/CapHeight 729.003906") != std::string::npos);
    const std::size_t ff = t::dict_ref(desc, "/FontFile2 ");
    const std::string ttf = t::stream(d, ff);
    CHECK(t::dict_uint(t::object(d, ff), "/Length1 ") == ttf.size());
    t::check_sfnt(ttf);
    // Each code draws its character: the outline is the full font's. None
    // of these characters is built from others.
    const auto ref = dejavu_sans_ttf();
    const t::SfntTables full =
        t::sfnt_tables(std::string(ref.begin(), ref.end()));
    const t::SfntTables sub = t::sfnt_tables(ttf);
    CHECK(t::be16(sub.at("maxp"), 4) == 1 + order.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        const std::uint16_t g = dejavu_sans().glyph(order[i]);
        std::string want = t::outline(full, g);
        REQUIRE(t::component_positions(want).empty());
        want.resize((want.size() + 3) / 4 * 4);
        CHECK(t::outline(sub, i + 1) == want);
        CHECK(t::metrics(sub, i + 1) == t::metrics(full, g));
    }
    CHECK(d.bytes.size() < 12000);  // 762 kB with the full font
}

TEST_CASE("pdf: byte-identical output, also from concurrent threads") {
    const std::vector<Sheet> s = sample();
    PdfInfo info;
    info.title = "Figure";
    info.date = "2026-11-08";
    const std::string a = write(s, info);
    CHECK(write(s, info) == a);
    std::vector<std::string> out(4);
    {
        std::vector<std::thread> threads;
        for (std::size_t k = 0; k < out.size(); ++k) {
            threads.emplace_back([&, k] {
                auto r = write_pdf(s, info);
                if (r) out[k] = *r;
            });
        }
        for (auto& th : threads) th.join();
    }
    for (const std::string& o : out) CHECK(o == a);
    // A different input changes the /ID.
    PdfInfo other = info;
    other.title = "Figure 2";
    const t::PdfDoc d1 = t::read_pdf(a);
    const t::PdfDoc d2 = t::read_pdf(write(s, other));
    CHECK(d1.trailer.substr(d1.trailer.find("/ID")) !=
          d2.trailer.substr(d2.trailer.find("/ID")));
}

TEST_CASE("pdf: a sheet without text has no font objects") {
    Sheet s = make_sheet(PageFormat::A4);
    s.items.emplace_back(polyline(std::vector<Point>{{0, 0}, {1, 1}}, false,
                                  Stroke{}, ""));
    const std::string bytes = write({s});
    const t::PdfDoc d = t::read_pdf(bytes);
    CHECK(d.offsets.size() == 1 + 3 + 2);
    CHECK(bytes.find("/FontFile2") == std::string::npos);
    CHECK(bytes.size() < 2000);
}

TEST_CASE("pdf: /Info strings and dates") {
    const std::vector<Sheet> s{make_sheet(PageFormat::A4)};
    auto info_of = [&](const PdfInfo& in) {
        const t::PdfDoc d = t::read_pdf(write(s, in));
        return t::object(d, t::dict_ref(d.trailer, "/Info "));
    };
    PdfInfo in;
    in.title = "a(b)\\c";
    in.date = "2024-02-29";
    in.creator = "my_tool 1.0";
    std::string info = info_of(in);
    CHECK(info.find("/Title (a\\(b\\)\\\\c)") != std::string::npos);
    CHECK(info.find("/CreationDate (D:20240229)") != std::string::npos);
    CHECK(info.find("/Creator (my_tool 1.0)") != std::string::npos);
    // Non-ASCII: UTF-16BE with BOM; "Linsė Ø" (ė U+0117, Ø U+00D8).
    in.title = "Linsė Ø";
    info = info_of(in);
    CHECK(info.find("/Title <FEFF004C0069006E007301170020" "00D8>") !=
          std::string::npos);
    // Invalid dates and empty fields are omitted; no clock is read.
    for (const char* bad : {"2026-02-29", "2026-13-01", "2026-00-10",
                            "2026-1-01", "08.11.2026", "", "2026-04-31"}) {
        in.date = bad;
        in.title.clear();
        in.creator.clear();
        info = info_of(in);
        CHECK(info.find("/CreationDate") == std::string::npos);
        CHECK(info.find("/Title") == std::string::npos);
        CHECK(info.find("/Creator") == std::string::npos);
    }
}

TEST_CASE("pdf: refusals") {
    auto code_of = [](const std::vector<Sheet>& s, const PdfInfo& in = {}) {
        const auto r = write_pdf(s, in);
        REQUIRE_FALSE(r.has_value());
        return r.error().code;
    };
    CHECK(code_of({}) == code::kSheetInvalid);
    Sheet s = make_sheet(PageFormat::A4);
    s.items.emplace_back(polyline(std::vector<Point>{{0, 0}, {std::nan(""), 1}},
                                  false, Stroke{}, ""));
    CHECK(code_of({s}) == code::kSheetInvalid);
    s.items.clear();
    s.items.emplace_back(polyline(std::vector<Point>{{0, 0}, {2e5, 1}}, false,
                                  Stroke{}, ""));
    CHECK(code_of({s}) == code::kSheetInvalid);
    s.items.clear();
    s.items.emplace_back(polyline(std::vector<Point>{{0, 0}, {1, 1}}, false,
                                  Stroke{0.0}, ""));
    CHECK(code_of({s}) == code::kSheetInvalid);
    s.items.clear();
    TextItem tx;
    tx.text = "x";
    tx.size_mm = 0.0;
    s.items.emplace_back(tx);
    CHECK(code_of({s}) == code::kSheetInvalid);
    s.items.clear();
    tx.size_mm = 3.5;
    tx.text = "\U0010FFFD";
    s.items.emplace_back(tx);
    CHECK(code_of({s}) == code::kFontMissingGlyph);
    s.items.clear();
    tx.text = "a\xFF";
    s.items.emplace_back(tx);
    CHECK(code_of({s}) == code::kTextInvalid);
    Sheet bad_page = make_sheet(PageFormat::A4);
    bad_page.width_mm = 0.0;
    CHECK(code_of({bad_page}) == code::kSheetInvalid);
    PdfInfo in;
    in.title = "\xC0\xAF";
    CHECK(code_of({make_sheet(PageFormat::A4)}, in) == code::kTextInvalid);
}

namespace {

/// The first page of a sheet: its dictionary and its content.
struct OnePage {
    t::PdfDoc doc;
    std::string dict, content;
};

OnePage one_page(std::vector<Item> items) {
    Sheet s = make_sheet(PageFormat::A4);
    s.items = std::move(items);
    OnePage p{t::read_pdf(write({s})), {}, {}};
    p.dict = t::object(p.doc, pages(p.doc).at(0));
    p.content = t::stream(p.doc, t::dict_ref(p.dict, "/Contents "));
    return p;
}

bool has(const std::string& s, const std::string& part) {
    return s.find(part) != std::string::npos;
}

std::size_t count(const std::string& s, const std::string& part) {
    std::size_t n = 0;
    for (std::size_t i = s.find(part); i != std::string::npos;
         i = s.find(part, i + 1)) {
        ++n;
    }
    return n;
}

/// A line of one inch, which is 72 pt.
PathItem ruler() {
    return polyline(std::vector<Point>{{0, 0}, {25.4, 0}}, false, Stroke{},
                    "");
}

const std::string kStart = "0 G 0 g 0 J 1 j\n";

}  // namespace

TEST_CASE("pdf: colours and opacity") {
    PathItem a = ruler();
    a.stroke = Stroke{.width_mm = 25.4, .color = {255, 51, 0}};
    PathItem b = a;
    b.stroke->color.a = 102;  // 0.4
    // 51 / 255 = 0.2. The width and the dash are set once.
    const OnePage p = one_page({a, b, a});
    CHECK(p.content == kStart +
                           "1 0.2 0 RG\n72 w\n[] 0 d\n0 0 m\n72 0 l\nS\n"
                           "/S102 gs\n0 0 m\n72 0 l\nS\n"
                           "/S255 gs\n0 0 m\n72 0 l\nS\n");
    CHECK(has(p.dict, "/S102 << /CA 0.4 >>"));
    CHECK(has(p.dict, "/S255 << /CA 1 >>"));
    CHECK(has(p.dict, "/Group << /S /Transparency /CS /DeviceRGB >>"));
    CHECK_FALSE(has(one_page({a}).dict, "/Group"));

    // Areas use the other set of operators.
    PathItem area = polyline(std::vector<Point>{{0, 0}, {25.4, 0}, {0, 25.4}},
                             true, Stroke{}, "");
    area.fill = Color{0, 0, 255, 51};
    area.stroke.reset();
    const OnePage q = one_page({area});
    CHECK(q.content == kStart + "0 0 1 rg\n/A51 gs\n"
                                "0 0 m\n72 0 l\n0 72 l\nh f\n");
    CHECK(has(q.dict, "/A51 << /ca 0.2 >>"));
}

TEST_CASE("pdf: a see-through outline keeps the area under it") {
    PathItem p = polyline(std::vector<Point>{{0, 0}, {25.4, 0}, {0, 25.4}},
                          true, Stroke{.width_mm = 2.54}, "");
    p.fill = Color{255, 0, 0};
    CHECK(count(one_page({p}).content, "h B\n") == 1);
    p.stroke->color.a = 128;
    const std::string cs = one_page({p}).content;
    CHECK_FALSE(has(cs, "h B\n"));
    CHECK(cs.find("h f\n") < cs.find("h S\n"));
    CHECK(count(cs, "h S\n") == 1);
}

TEST_CASE("pdf: dash offset, line ends and corners") {
    PathItem a = ruler();
    a.stroke = Stroke{.width_mm = 25.4, .dash_mm = {25.4, 12.7},
                      .dash_offset_mm = 6.35, .cap = LineCap::Round,
                      .join = LineJoin::Miter};
    PathItem b = ruler();
    b.stroke->width_mm = 25.4;
    CHECK(one_page({a, b}).content ==
          kStart + "72 w\n[72 36] 18 d\n1 J\n0 j 4 M\n0 0 m\n72 0 l\nS\n"
                   "[] 0 d\n0 J\n1 j\n0 0 m\n72 0 l\nS\n");
}

TEST_CASE("pdf: clipping wraps neighbours and restores the state") {
    PathItem a = ruler();
    a.stroke = Stroke{.width_mm = 25.4, .color = {255, 0, 0}};
    a.clip = Rect{25.4, 50.8, 12.7, 6.35};
    PathItem b = a;
    b.clip.reset();
    // The colour is set again after the clip has ended.
    CHECK(one_page({a, a, b}).content ==
          kStart + "q 72 144 36 18 re W n\n"
                   "1 0 0 RG\n72 w\n[] 0 d\n0 0 m\n72 0 l\nS\n"
                   "0 0 m\n72 0 l\nS\nQ\n"
                   "1 0 0 RG\n72 w\n[] 0 d\n0 0 m\n72 0 l\nS\n");
    // An open clip ends with the page.
    CHECK(one_page({a}).content.ends_with("S\nQ\n"));
}

TEST_CASE("pdf: a marker shape is stored once and drawn at each position") {
    PathItem shape = polyline(
        std::vector<Point>{{-1, -1}, {1, -1}, {0, 1.54}}, true, Stroke{}, "");
    shape.stroke.reset();
    shape.fill = Color{0, 255, 0};
    MarkerItem m{shape, {{25.4, 50.8}, {76.2, 25.4}}, {}, ""};
    MarkerItem other = m;
    other.shape.fill = Color{0, 0, 255};  // same outline, other colour
    other.at = {{0, 0}};
    const OnePage p = one_page({m, other});
    CHECK(p.content == kStart + "0 1 0 rg\nq 1 0 0 1 72 144 cm /M1 Do Q\n"
                                "q 1 0 0 1 216 72 cm /M1 Do Q\n"
                                "0 0 1 rg\nq 1 0 0 1 0 0 cm /M1 Do Q\n");
    CHECK(count(p.doc.bytes, "/Subtype /Form") == 1);
    const std::size_t form = t::dict_ref(p.dict, "/XObject << /M1 ");
    // 1 mm = 2.8346 pt, 1.54 mm = 4.3654 pt.
    CHECK(t::stream(p.doc, form) == "-2.8346 -2.8346 m\n2.8346 -2.8346 l\n"
                                    "0 4.3654 l\nh f\n");
    CHECK(has(t::object(p.doc, form),
              "/BBox [-2.8346 -2.8346 2.8346 4.3654]"));
    // With a line around it, the box leaves room for the sharp corners.
    m.shape.stroke = Stroke{.width_mm = 0.5, .join = LineJoin::Miter};
    const OnePage q = one_page({m});
    CHECK(has(t::object(q.doc, t::dict_ref(q.dict, "/XObject << /M1 ")),
              "/BBox [-5.6693 -5.6693 5.6693 7.2]"));
    // Nothing to draw, nothing written.
    CHECK(one_page({MarkerItem{shape, {}, {}, ""}}).content == kStart);
}

TEST_CASE("pdf: bold text has a font of its own") {
    TextItem regular;
    regular.text = "Wide";
    regular.color = Color{255, 0, 0};
    TextItem bold = regular;
    bold.text = "Bold";
    bold.weight = FontWeight::Bold;
    const OnePage p = one_page({regular, bold});
    CHECK(has(p.dict, "/Font << /F1 4 0 R /F2 9 0 R >>"));
    CHECK(count(p.content, "1 0 0 rg\n") == 1);
    const std::string font = t::object(p.doc, 9);
    CHECK(has(font, "+DejaVuSans-Bold "));
    const auto tok = t::tokens(p.content);
    const std::size_t second = find_tok(tok, "Tj", find_tok(tok, "Tj") + 1);
    CHECK(decode_tj(tok[second - 1],
                    t::to_unicode(t::stream(
                        p.doc, t::dict_ref(font, "/ToUnicode ")))) ==
          U"Bold");
    // The outlines come from the bold font.
    const std::string desc = t::object(p.doc, 11);
    const std::string ttf =
        t::stream(p.doc, t::dict_ref(desc, "/FontFile2 "));
    t::check_sfnt(ttf);
    const auto ref = dejavu_sans_bold_ttf();
    std::string want =
        t::outline(t::sfnt_tables(std::string(ref.begin(), ref.end())),
                   builtin_font(FontWeight::Bold).glyph(U'B'));
    want.resize((want.size() + 3) / 4 * 4);
    CHECK(t::outline(t::sfnt_tables(ttf), 1) == want);
    // Bold alone takes the first free object numbers.
    CHECK(has(one_page({bold}).dict, "/Font << /F2 4 0 R >>"));
}

TEST_CASE("pdf: images with a colour table, with RGB and with opacity") {
    ImageItem item;
    item.pixels = {2, 1, {255, 0, 0, 255, 0, 0, 16, 255}};
    item.box = {25.4, 50.8, 0.127, 12.7};  // 0.06 mm per pixel
    OnePage p = one_page({item});
    CHECK(p.content == kStart + "q 0.36 0 0 36 72 144 cm /I1 Do Q\n");
    CHECK_FALSE(has(p.dict, "/Group"));
    std::size_t at = t::dict_ref(p.dict, "/XObject << /I1 ");
    std::string dict = t::object(p.doc, at);
    CHECK(has(dict, "/Subtype /Image /Width 2 /Height 1 "
                    "/BitsPerComponent 8 /ColorSpace [/Indexed /DeviceRGB 1 "
                    "<FF0000000010>]"));
    CHECK_FALSE(has(dict, "/SMask"));
    CHECK(t::stream(p.doc, at) == std::string("\0\1", 2));

    // Opacity is an image of its own, in the object after it.
    item.pixels.rgba[7] = 51;
    p = one_page({item});
    CHECK(has(p.dict, "/Group"));
    at = t::dict_ref(p.dict, "/I1 ");
    const std::size_t mask = t::dict_ref(t::object(p.doc, at), "/SMask ");
    CHECK(mask == at + 1);
    CHECK(has(t::object(p.doc, mask), "/Width 2 /Height 1 "
                                      "/BitsPerComponent 8 "
                                      "/ColorSpace /DeviceGray"));
    CHECK(t::stream(p.doc, mask) == "\xFF\x33");

    // Pixels of 6.35 mm are repeated 64 times across: 0.0992 mm.
    item.pixels.rgba[7] = 255;
    item.box.width = 12.7;
    p = one_page({item});
    CHECK(has(p.doc.bytes, "/Width 128 /Height 1 "));

    // An image after a see-through area is not see-through itself.
    PathItem area = circle({5, 5}, 2, std::nullopt, Color{0, 0, 0, 51}, "");
    p = one_page({area, item});
    CHECK(p.content.find("/A255 gs\n") < p.content.find("/I1 Do"));

    // More than 256 colours: rows with PNG filters, undone here.
    ImageItem many;
    many.pixels.width = 300;
    many.pixels.height = 2;
    for (int i = 0; i < 600; ++i) {
        many.pixels.rgba.insert(
            many.pixels.rgba.end(),
            {static_cast<std::uint8_t>(i % 251),
             static_cast<std::uint8_t>(i / 251), 5, 255});
    }
    many.box = {0, 0, 10, 0.2};
    p = one_page({many});
    at = t::dict_ref(p.dict, "/I1 ");
    CHECK(has(t::object(p.doc, at),
              "/ColorSpace /DeviceRGB /DecodeParms << /Predictor 15 "
              "/Colors 3 /Columns 300 >>"));
    const std::string raw = t::stream(p.doc, at);
    REQUIRE(raw.size() == 2 * 901);
    auto u8 = [&](std::size_t i) {
        return static_cast<int>(static_cast<unsigned char>(raw[i]));
    };
    std::vector<int> up(900, 0);
    bool same = true;
    for (std::size_t y = 0; y < 2; ++y) {
        std::vector<int> row(900, 0);
        for (std::size_t i = 0; i < 900; ++i) {
            const int a = i >= 3 ? row[i - 3] : 0, b = up[i];
            const int c = i >= 3 ? up[i - 3] : 0;
            const int e = a + b - c;
            const int ea = std::abs(e - a), eb = std::abs(e - b),
                      ec = std::abs(e - c);
            const int paeth = ea <= eb && ea <= ec ? a : eb <= ec ? b : c;
            const int guess[5] = {0, a, b, (a + b) / 2, paeth};
            REQUIRE(u8(y * 901) < 5);
            row[i] = (u8(y * 901 + 1 + i) + guess[u8(y * 901)]) & 0xFF;
            const std::size_t px = 4 * (300 * y + i / 3) + i % 3;
            same = same && row[i] == int{many.pixels.rgba[px]};
        }
        up = row;
    }
    CHECK(same);
}
