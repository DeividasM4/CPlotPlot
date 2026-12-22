/// @file
/// The TrueType subsetter. Oracles: a font of five glyphs assembled here,
/// whose subset is written out by hand; the outlines and metrics of the
/// full DejaVu Sans, read with a reader that shares no code with the
/// library (sfnt_test_reader.hpp). Robustness: every truncation and
/// single-byte corruption of the hand-made font is refused or subset,
/// never read out of range (run with ASan/UBSan to see such reads).

#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>

#include "font_subset.hpp"
#include "sfnt_test_reader.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace cplotplot;
namespace t = cplotplot::test;
using Ids = std::vector<std::uint16_t>;

/// 16-bit big-endian words.
std::string words(std::initializer_list<std::uint32_t> v) {
    std::string s;
    for (const std::uint32_t w : v) {
        s.push_back(static_cast<char>((w >> 8) & 0xFFu));
        s.push_back(static_cast<char>(w & 0xFFu));
    }
    return s;
}

std::span<const std::uint8_t> bytes(const std::string& s) {
    return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()};
}

std::string sfnt(const std::vector<std::pair<std::string, std::string>>& ts) {
    const auto n = static_cast<std::uint32_t>(ts.size());
    std::string dir = words({1, 0, n, 0, 0, 0});
    std::string body;
    for (const auto& [tag, data] : ts) {
        const auto at = static_cast<std::uint32_t>(12 + 16 * n + body.size());
        dir += tag + words({0, 0, 0, at, 0,
                            static_cast<std::uint32_t>(data.size())});
        body += data;
        body.resize((body.size() + 3) / 4 * 4);
    }
    return dir + body;
}

// Outlines of the hand-made font. Only the glyph header and component
// records matter here, so the simple ones are a header and a number.
const std::string kNotdef = words({1, 0, 0, 10, 10, 0x1111});
const std::string kSimple = words({1, 0, 0, 30, 30, 0x3333, 0x3333});
/// Glyph 2: glyph 3 (word offsets, one scale), then glyph 4 (byte
/// offsets), then two bytes of instructions.
std::string outer(std::uint32_t a, std::uint32_t b) {
    return words({0xFFFF, 0, 0, 20, 20, 0x0029, a, 5, 6, 0x4000,  //
                  0x0100, b, 0x0102, 1, 0xAB00});
}
/// Glyph 4: glyph 3 (x and y scale), then glyph 3 again (2 by 2 matrix).
std::string inner(std::uint32_t a) {
    return words({0xFFFF, 0, 0, 40, 40, 0x0060, a, 0, 0x4000, 0x4000,  //
                  0x0080, a, 0, 1, 2, 3, 4});
}

std::string head(std::uint32_t adjust_hi, std::uint32_t adjust_lo,
                 std::uint32_t loca_format) {
    return words({1, 0, 0, 0, adjust_hi, adjust_lo, 0x5F0F, 0x3CF5, 0, 1000,
                  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 50, 50, 0, 0, 0, loca_format,
                  0});
}

std::string hhea(std::uint32_t long_metrics) {
    return words({1, 0, 800, 0xFF38, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                  long_metrics});
}

/// Glyphs: 0 .notdef, 1 empty, 2 outer, 3 simple, 4 inner. Offsets are
/// short (halved); three long metrics, so 3 and 4 share advance 700.
std::string hand_made() {
    return sfnt({
        {"cmap", words({7, 7})},
        {"cvt ", words({11, 12})},
        {"glyf", kNotdef + outer(3, 4) + kSimple + inner(3)},
        {"head", head(0xDEAD, 0xBEEF, 0)},
        {"hhea", hhea(3)},
        {"hmtx", words({500, 1, 600, 2, 700, 3, 4, 5})},
        {"loca", words({0, 6, 6, 21, 28, 45})},
        {"maxp", words({0, 0x5000, 5})},
        // Copyright (id 0) and family (1) for Macintosh and Windows, the
        // licence (13) for Windows only.
        {"name", words({0, 5, 66,                 //
                        1, 0, 0, 0, 3, 0,         //
                        1, 0, 0, 1, 4, 3,         //
                        3, 1, 0x409, 0, 4, 7,     //
                        3, 1, 0x409, 1, 2, 11,    //
                        3, 1, 0x409, 13, 4, 13}) +
                     "(c)Hand" + words({'(', 'W', 'H', 'L', '1'})},
        {"prep", words({13})},
    });
}

std::string subset(const std::string& font, Ids ids) {
    auto r = detail::subset_truetype(bytes(font), std::move(ids));
    REQUIRE(r.has_value());
    return *r;
}

std::string dejavu() {
    const auto b = dejavu_sans_ttf();
    return {b.begin(), b.end()};
}

/// Glyph @p id of @p sub is glyph @p g of @p full: same outline bytes but
/// for the component ids, which @p new_id translates; same metrics.
template <class NewId>
bool same_glyph(const t::SfntTables& sub, std::size_t id,
                const t::SfntTables& full, std::size_t g, NewId new_id) {
    std::string want = t::outline(full, g);
    for (const std::size_t at : t::component_positions(want)) {
        want.replace(at, 2, words({new_id(t::be16(want, at))}));
    }
    want.resize((want.size() + 3) / 4 * 4);
    return t::outline(sub, id) == want &&
           t::metrics(sub, id) == t::metrics(full, g);
}

}  // namespace

TEST_CASE("subset: ids in order of first use") {
    detail::GlyphSubset s;
    CHECK(s.glyphs() == Ids{0});
    CHECK(s.add(40) == 1);
    CHECK(s.add(7) == 2);
    CHECK(s.add(40) == 1);
    CHECK(s.add(0) == 0);
    CHECK(s.glyphs() == Ids{0, 40, 7});
}

TEST_CASE("subset: hand-made font, every table written out") {
    // Glyph 2 brings its parts 3 and 4: 0, 2, 3, 4 become 0, 1, 2, 3.
    const std::string f = subset(hand_made(), {0, 2});
    t::check_sfnt(f);
    t::SfntTables got = t::sfnt_tables(f);
    const std::string pad = words({0});
    // Sizes 12, 30 + 2, 14 + 2 and 34 + 2 bytes.
    CHECK(got.at("glyf") ==
          kNotdef + outer(2, 3) + pad + kSimple + pad + inner(2) + pad);
    CHECK(got.at("loca") == words({0, 0, 0, 12, 0, 44, 0, 60, 0, 96}));
    CHECK(got.at("hmtx") == words({500, 1, 700, 3, 700, 4, 700, 5}));
    CHECK(got.at("hhea") == hhea(4));
    CHECK(got.at("maxp") == words({0, 0x5000, 4}));
    CHECK(got.at("cvt ") == words({11, 12}));
    CHECK(got.at("prep") == words({13}));
    // The copyright from its Macintosh record, the licence, no family.
    CHECK(got.at("name") == words({0, 2, 30,          //
                                   1, 0, 0, 0, 3, 0,  //
                                   3, 1, 0x409, 13, 4, 3}) +
                                "(c)" + words({'L', '1'}));
    got.at("head").replace(8, 4, 4, '\0');  // checked by check_sfnt
    CHECK(got.at("head") == head(0, 0, 1));
    CHECK(got.size() == 9);  // no cmap
}

TEST_CASE("subset: an empty glyph, and only .notdef") {
    const std::string f = subset(hand_made(), {0, 1});
    t::check_sfnt(f);
    const t::SfntTables got = t::sfnt_tables(f);
    CHECK(got.at("glyf") == kNotdef);
    CHECK(got.at("loca") == words({0, 0, 0, 12, 0, 12}));
    CHECK(got.at("hmtx") == words({500, 1, 600, 2}));
    CHECK(t::sfnt_tables(subset(hand_made(), {0})).at("glyf") == kNotdef);
}

TEST_CASE("subset: refusals name font.invalid") {
    auto refused = [](const std::string& font, Ids ids) {
        const auto r = detail::subset_truetype(bytes(font), std::move(ids));
        return !r.has_value() && r.error().code == code::kFontInvalid;
    };
    CHECK(refused("", {0}));
    CHECK(refused(sfnt({{"head", head(0, 0, 0)}}), {0}));
    CHECK(refused(hand_made(), {0, 5}));  // glyphs 0..4 exist
    // A component that does not exist.
    std::string bad = hand_made();
    bad.replace(bad.find(kSimple) - 30, 30, outer(3, 9));
    CHECK(refused(bad, {0, 2}));
    CHECK_FALSE(refused(bad, {0, 3}));  // not needed, not looked at
    // A composite whose last component promises one more.
    bad = hand_made();
    const std::size_t at = bad.find(inner(3));
    bad.replace(at + 20, 2, words({0x00A0}));
    CHECK(refused(bad, {0, 4}));
}

TEST_CASE("subset: every truncation and byte corruption") {
    const std::string good = hand_made();
    std::size_t accepted = 0;
    auto run = [&](const std::string& f) {
        // A buffer of the exact size, so that ASan sees a read past it.
        const std::vector<std::uint8_t> b(f.begin(), f.end());
        const auto r = detail::subset_truetype(b, {0, 1, 2});
        if (!r) return r.error().code == code::kFontInvalid;
        ++accepted;
        return t::word_sum(*r) == 0xB1B0AFBAu;
    };
    bool ok = true;
    for (std::size_t n = 0; n < good.size(); ++n) {
        ok = ok && run(good.substr(0, n));
    }
    for (std::size_t i = 0; i < good.size(); ++i) {
        for (const char v : {'\0', '\x01', '\x7F', '\x80', '\xFF'}) {
            std::string bad = good;
            bad[i] = v;
            ok = ok && run(bad);
        }
    }
    CHECK(ok);
    CHECK(accepted > 0);
}

TEST_CASE("subset: DejaVu Sans, accented letters bring their parts") {
    const std::string full_file = dejavu();
    const t::SfntTables full = t::sfnt_tables(full_file);
    detail::GlyphSubset used;
    for (const char32_t c : std::u32string(U"MTF 0.5 µm éėšž αβΩ −")) {
        used.add(dejavu_sans().glyph(c));
    }
    const std::string f = subset(full_file, used.glyphs());
    t::check_sfnt(f);
    const t::SfntTables sub = t::sfnt_tables(f);
    const std::size_t count = t::be16(sub.at("maxp"), 4);
    CHECK(count > used.glyphs().size());
    // Follow the components from the requested glyphs to find which full
    // glyph each added id is.
    std::map<std::size_t, std::size_t> origin;
    for (std::size_t i = 0; i < used.glyphs().size(); ++i) {
        origin[i] = used.glyphs()[i];
    }
    for (std::size_t id = 0; id < count; ++id) {
        REQUIRE(origin.count(id) == 1);
        const std::string a = t::outline(sub, id);
        const std::string b = t::outline(full, origin[id]);
        for (const std::size_t at : t::component_positions(b)) {
            const auto [it, fresh] =
                origin.emplace(t::be16(a, at), t::be16(b, at));
            CHECK(it->second == t::be16(b, at));
        }
        CHECK(same_glyph(sub, id, full, origin[id], [&](std::uint32_t g) {
            for (const auto& [i, o] : origin) {
                if (o == g) return static_cast<std::uint32_t>(i);
            }
            return 0xFFFFu;
        }));
    }
    CHECK(origin.size() == count);
    for (const char* tag : {"cvt ", "fpgm", "prep"}) {
        CHECK(sub.at(tag) == full.at(tag));
    }
    // The font's licence travels with the copy, in plain characters.
    for (const char* text :
         {"Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved.",
          "Copyright (c) 2006 by Tavmjong Bah. All Rights Reserved.",
          "The above copyright and trademark notices and this permission "
          "notice shall\nbe included in all copies"}) {
        CHECK(sub.at("name").find(text) != std::string::npos);
    }
    CHECK(f.size() < 20000);  // of 757076
}

TEST_CASE("subset: all 6253 glyphs of DejaVu Sans in reverse order") {
    const std::string full_file = dejavu();
    const t::SfntTables full = t::sfnt_tables(full_file);
    constexpr std::uint32_t kCount = 6253;
    Ids ids{0};
    for (std::uint32_t g = kCount - 1; g > 0; --g) {
        ids.push_back(static_cast<std::uint16_t>(g));
    }
    const std::string f = subset(full_file, ids);
    t::check_sfnt(f);
    const t::SfntTables sub = t::sfnt_tables(f);
    CHECK(t::be16(sub.at("maxp"), 4) == kCount);
    auto new_id = [](std::uint32_t g) { return g == 0 ? 0 : kCount - g; };
    std::size_t wrong = 0;
    for (std::uint32_t g = 0; g < kCount; ++g) {
        if (!same_glyph(sub, new_id(g), full, g, new_id)) ++wrong;
    }
    CHECK(wrong == 0);
}

TEST_CASE("subset: name tag") {
    // SHA-256("abc") starts ba 78 16 bf 8f 01 (FIPS 180-4); modulo 26:
    // 4, 16, 22, 9, 13, 1.
    CHECK(detail::subset_tag("abc") == "EQWJNB");
}
