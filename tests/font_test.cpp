/// @file
/// TrueType metrics reader and the embedded
/// DejaVu Sans. Oracles: a synthetic font assembled byte by byte here
/// (every value known by construction); DejaVu Sans 2.37 metrics read
/// with FreeType 2 (Pillow 12.3 ImageFont at 2048 px = 1 unit/px, basic
/// layout, no kerning; fc-query for the PostScript name), recorded
/// 2026-11-08; the SHA-256 pinned in third_party/dejavu/VERSION.txt;
/// FIPS 180-4 test vectors. Robustness: every truncation and single-byte
/// corruption of the synthetic font, and sampled ones of DejaVu, must
/// parse or be refused, never read out of range (ASan/UBSan at the merge
/// gate).

#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>

#include "writer_common.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace cplotplot;

using Bytes = std::vector<std::uint8_t>;

void put16(Bytes& b, std::uint32_t v) {
    b.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

void put32(Bytes& b, std::uint32_t v) {
    put16(b, v >> 16);
    put16(b, v & 0xFFFFu);
}

void pad_to(Bytes& b, std::size_t n) {
    while (b.size() < n) b.push_back(0);
}

/// Assemble an sfnt from (tag, table) pairs; tables 4-byte aligned.
Bytes sfnt(const std::vector<std::pair<std::string, Bytes>>& tables) {
    Bytes out;
    put32(out, 0x00010000u);
    put16(out, static_cast<std::uint32_t>(tables.size()));
    put16(out, 0);
    put16(out, 0);
    put16(out, 0);
    std::size_t offset = 12 + 16 * tables.size();
    std::vector<std::size_t> offsets;
    for (const auto& [tag, t] : tables) {
        for (const char c : tag) out.push_back(static_cast<std::uint8_t>(c));
        put32(out, 0);  // checksum (not read)
        put32(out, static_cast<std::uint32_t>(offset));
        put32(out, static_cast<std::uint32_t>(t.size()));
        offsets.push_back(offset);
        offset += (t.size() + 3) / 4 * 4;
    }
    for (std::size_t i = 0; i < tables.size(); ++i) {
        pad_to(out, offsets[i]);
        out.insert(out.end(), tables[i].second.begin(),
                   tables[i].second.end());
    }
    pad_to(out, (out.size() + 3) / 4 * 4);
    return out;
}

/// The synthetic font: 6 glyphs, upem 1000; 'A'..'C' -> 1..3 and 'H' ->
/// 3 (delta segments), U+2032, U+2033 -> 4, 5 (glyph-array segment);
/// advances 500, 600, 700, 800 then 800 (short metrics); OS/2 version
/// @p os2_version with cap height 700; glyph 3's outline top (glyf) 650;
/// italic -12.5; PostScript name "Test-Font". With @p fmt12 the cmap is
/// format 12: 'A'..'C' -> 1..3 and U+1F600, U+1F601 -> 4, 5.
Bytes synthetic_font(bool fmt12, std::uint32_t os2_version = 2) {
    Bytes head;
    put32(head, 0x00010000u);  // version
    put32(head, 0);            // fontRevision
    put32(head, 0);            // checkSumAdjustment
    put32(head, 0x5F0F3CF5u);  // magicNumber
    put16(head, 0);            // flags
    put16(head, 1000);         // unitsPerEm
    pad_to(head, 36);
    put16(head, 0xFF9Cu);  // xMin -100
    put16(head, 0xFF38u);  // yMin -200
    put16(head, 900);
    put16(head, 800);
    pad_to(head, 54);

    Bytes maxp;
    put32(maxp, 0x00005000u);
    put16(maxp, 6);

    Bytes hhea;
    put32(hhea, 0x00010000u);
    put16(hhea, 800);      // ascender
    put16(hhea, 0xFF38u);  // descender -200
    pad_to(hhea, 34);
    put16(hhea, 4);  // numberOfHMetrics

    Bytes hmtx;
    for (std::uint32_t a : {500u, 600u, 700u, 800u}) {
        put16(hmtx, a);
        put16(hmtx, 0);
    }
    put16(hmtx, 0);
    put16(hmtx, 0);

    Bytes sub;
    if (!fmt12) {
        const std::uint32_t segs = 4;
        put16(sub, 4);
        put16(sub, 0);  // length, patched below
        put16(sub, 0);
        put16(sub, segs * 2);
        put16(sub, 4);
        put16(sub, 1);
        put16(sub, 2);
        for (std::uint32_t e : {0x43u, 0x48u, 0x2033u, 0xFFFFu}) {
            put16(sub, e);
        }
        put16(sub, 0);  // reservedPad
        for (std::uint32_t s : {0x41u, 0x48u, 0x2032u, 0xFFFFu}) {
            put16(sub, s);
        }
        for (std::uint32_t d : {(1u - 0x41u) & 0xFFFFu, (3u - 0x48u) & 0xFFFFu,
                                0u, 1u}) {
            put16(sub, d);
        }
        // idRangeOffset of segment 2 points at glyphIdArray[0]: 2 * (4 - 2).
        for (std::uint32_t r : {0u, 0u, 4u, 0u}) put16(sub, r);
        put16(sub, 4);
        put16(sub, 5);
        sub[2] = static_cast<std::uint8_t>(sub.size() >> 8);
        sub[3] = static_cast<std::uint8_t>(sub.size() & 0xFFu);
    } else {
        put16(sub, 12);
        put16(sub, 0);
        put32(sub, 16 + 2 * 12);
        put32(sub, 0);
        put32(sub, 2);
        for (std::uint32_t v : {0x41u, 0x43u, 1u, 0x1F600u, 0x1F601u, 4u}) {
            put32(sub, v);
        }
    }
    Bytes cmap;
    put16(cmap, 0);
    put16(cmap, 1);
    put16(cmap, 3);
    put16(cmap, fmt12 ? 10 : 1);
    put32(cmap, 12);
    cmap.insert(cmap.end(), sub.begin(), sub.end());

    Bytes os2;
    put16(os2, os2_version);
    pad_to(os2, 88);
    put16(os2, 700);  // sCapHeight
    pad_to(os2, 96);

    Bytes post;
    put32(post, 0x00030000u);
    put32(post, 0xFFF38000u);  // -12.5 in 16.16
    pad_to(post, 32);

    Bytes name;
    const std::string ps = "Test-Font";
    put16(name, 0);
    put16(name, 1);
    put16(name, 6 + 12);
    put16(name, 3);
    put16(name, 1);
    put16(name, 0x409);
    put16(name, 6);
    put16(name, static_cast<std::uint32_t>(2 * ps.size()));
    put16(name, 0);
    for (const char c : ps) put16(name, static_cast<std::uint8_t>(c));

    // Short loca (offsets / 2): glyphs 0..2 empty, glyph 3 a 10-byte
    // header (one contour, box 0 0 500 650), glyphs 4, 5 empty.
    Bytes loca;
    for (std::uint32_t v : {0u, 0u, 0u, 0u, 5u, 5u, 5u}) put16(loca, v);
    Bytes glyf;
    for (std::uint32_t v : {1u, 0u, 0u, 500u, 650u}) put16(glyf, v);

    return sfnt({{"OS/2", os2}, {"cmap", cmap}, {"glyf", glyf},
                 {"head", head}, {"hhea", hhea}, {"hmtx", hmtx},
                 {"loca", loca}, {"maxp", maxp}, {"name", name},
                 {"post", post}});
}

/// Exercise every accessor; glyph ids must stay below the glyph count.
void probe(const FontMetrics& f) {
    for (const char32_t c : {U'A', U'C', U'D', U'′', U'″',
                             U'\U0001F600', U'￿', U'\0', U'\U0010FFFF'}) {
        const std::uint16_t g = f.glyph(c);
        CHECK((g == 0 || g < f.glyph_count()));
        (void)f.advance(g);
    }
    for (std::uint32_t g = 0; g <= 0xFFFFu; g += 97) {
        (void)f.advance(static_cast<std::uint16_t>(g));
    }
}

std::string hex(const std::array<std::uint8_t, 32>& d) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string s;
    for (const std::uint8_t b : d) {
        s.push_back(kHex[b >> 4]);
        s.push_back(kHex[b & 0xFu]);
    }
    return s;
}

/// Deterministic xorshift for the sampled corruptions.
struct Rng {
    std::uint64_t s{0x9E3779B97F4A7C15ull};
    std::uint64_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return s;
    }
};

}  // namespace

TEST_CASE("font: synthetic format-4 font, every value by construction") {
    const Bytes b = synthetic_font(false);
    const auto f = FontMetrics::parse(b);
    REQUIRE(f.has_value());
    CHECK(f->units_per_em() == 1000);
    CHECK(f->glyph_count() == 6);
    CHECK(f->ascender() == 800);
    CHECK(f->descender() == -200);
    CHECK(f->cap_height() == 700);
    CHECK(f->bbox() == std::array<std::int16_t, 4>{-100, -200, 900, 800});
    CHECK(f->italic_angle() == -12.5);
    CHECK(f->postscript_name() == "Test-Font");
    CHECK(f->glyph(U'A') == 1);
    CHECK(f->glyph(U'B') == 2);
    CHECK(f->glyph(U'C') == 3);
    CHECK(f->glyph(U'D') == 0);
    CHECK(f->glyph(U'H') == 3);
    CHECK(f->glyph(U'@') == 0);
    CHECK(f->glyph(U'′') == 4);
    CHECK(f->glyph(U'″') == 5);
    CHECK(f->glyph(U'\U0001F600') == 0);
    CHECK(f->advance(0) == 500);
    CHECK(f->advance(3) == 800);
    CHECK(f->advance(4) == 800);  // past the long metrics: the last one
    CHECK(f->advance(5) == 800);
    CHECK(f->advance(6) == 0);    // no such glyph
}

TEST_CASE("font: capital height from glyf when OS/2 has none") {
    const auto f = FontMetrics::parse(synthetic_font(false, 1));
    REQUIRE(f.has_value());
    CHECK(f->cap_height() == 650);
}

TEST_CASE("font: synthetic format-12 font maps beyond the BMP") {
    const auto f = FontMetrics::parse(synthetic_font(true));
    REQUIRE(f.has_value());
    CHECK(f->glyph(U'A') == 1);
    CHECK(f->glyph(U'C') == 3);
    CHECK(f->glyph(U'D') == 0);
    CHECK(f->glyph(U'\U0001F600') == 4);
    CHECK(f->glyph(U'\U0001F601') == 5);
    CHECK(f->glyph(U'\U0001F602') == 0);
}

TEST_CASE("font: refusals name font.invalid") {
    const auto empty = FontMetrics::parse({});
    REQUIRE_FALSE(empty.has_value());
    CHECK(empty.error().code == code::kFontInvalid);
    Bytes otf = synthetic_font(false);
    otf[0] = 'O';  // "OTTO" style tag: not TrueType outlines
    CHECK_FALSE(FontMetrics::parse(otf).has_value());
    Bytes no_magic = synthetic_font(false);
    // head is the fourth table: its record starts at 12 + 3 * 16.
    const std::size_t head_off = (std::size_t{no_magic[12 + 48 + 8]} << 24) |
                                 (std::size_t{no_magic[12 + 48 + 9]} << 16) |
                                 (std::size_t{no_magic[12 + 48 + 10]} << 8) |
                                 std::size_t{no_magic[12 + 48 + 11]};
    no_magic[head_off + 12] ^= 0xFFu;
    CHECK_FALSE(FontMetrics::parse(no_magic).has_value());
}

TEST_CASE("font: every truncation and byte corruption of the synthetic "
          "fonts is handled") {
    for (const int variant : {0, 1, 2}) {
        const Bytes full = synthetic_font(variant == 1, variant == 2 ? 1u : 2u);
        for (std::size_t n = 0; n < full.size(); ++n) {
            const std::span<const std::uint8_t> cut(full.data(), n);
            const auto f = FontMetrics::parse(cut);
            // Every table must lie inside the file: no prefix is a font
            // (the last table ends on the last byte but for padding).
            if (f) probe(*f);
        }
        Bytes b = full;
        for (std::size_t i = 0; i < b.size(); ++i) {
            const std::uint8_t keep = b[i];
            for (const std::uint8_t v :
                 {std::uint8_t{0}, std::uint8_t{0xFF},
                  static_cast<std::uint8_t>(keep ^ 0x80u),
                  static_cast<std::uint8_t>(keep + 1u)}) {
                b[i] = v;
                const auto f = FontMetrics::parse(b);
                if (f) probe(*f);
            }
            b[i] = keep;
        }
    }
}

TEST_CASE("font: the embedded DejaVu Sans is the pinned file") {
    const std::span<const std::uint8_t> ttf = dejavu_sans_ttf();
    CHECK(ttf.size() == 757076);
    const std::string_view bytes(reinterpret_cast<const char*>(ttf.data()),
                                 ttf.size());
    CHECK(hex(detail::sha256(bytes)) ==
          "7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954");
}

TEST_CASE("font: DejaVu Sans metrics equal FreeType's") {
    const FontMetrics& f = dejavu_sans();
    CHECK(f.units_per_em() == 2048);
    CHECK(f.ascender() == 1901);
    CHECK(f.descender() == -483);
    CHECK(f.cap_height() == 1493);  // top of 'H' through FreeType
    CHECK(f.italic_angle() == 0.0);
    CHECK(f.postscript_name() == "DejaVuSans");
    CHECK(f.glyph_count() > 6000);
    struct Adv {
        char32_t c;
        int units;
    };
    // FreeType advance widths (font units).
    for (const Adv a : {Adv{U'A', 1401}, Adv{U' ', 651}, Adv{U'0', 1303},
                        Adv{U'W', 2025}, Adv{U'Ø', 1612},   // Ø
                        Adv{U'′', 465}, Adv{U'µ', 1303},  // ′ µ
                        Adv{U'⌀', 1233}, Adv{U'±', 1716},  // ⌀ ±
                        Adv{U'°', 1024}, Adv{U'×', 1716},  // ° ×
                        Adv{U'λ', 1212}, Adv{U'σ', 1298},  // λ σ
                        Adv{U'Δ', 1401}, Adv{U'–', 1024},  // Δ –
                        Adv{U'…', 2048}, Adv{U'″', 765},   // … ″
                        Adv{U'ą', 1255}, Adv{U'ž', 1075},  // ą ž
                        Adv{U'Ж', 2206}, Adv{U'.', 651},        // Ж
                        Adv{U'i', 569}, Adv{U'm', 1995},
                        Adv{U'μ', 1303}}) {
        const std::uint16_t g = f.glyph(a.c);
        CAPTURE(static_cast<std::uint32_t>(a.c));
        CHECK(g != 0);
        CHECK(f.advance(g) == a.units);
    }
    // Lithuanian (Latin Extended-A) and the program's symbols are covered
    for (const char32_t c : std::u32string(U"ąčęėįšųūžĄČĘĖĮŠŲŪŽ±°′″Øµ×λσΔ–…⌀")) {
        CAPTURE(static_cast<std::uint32_t>(c));
        CHECK(f.glyph(c) != 0);
    }
    // 11888 units for "Ø 25.4 ′ µm" (FreeType, no kerning).
    const auto w = text_width_mm("Ø 25.4 ′ µm", 2.048);
    REQUIRE(w.has_value());
    CHECK(*w == doctest::Approx(11.888).epsilon(1e-15));
}

TEST_CASE("font: sampled truncations and corruptions of DejaVu Sans") {
    const std::span<const std::uint8_t> ttf = dejavu_sans_ttf();
    Bytes b(ttf.begin(), ttf.end());
    Rng rng;
    for (std::size_t n = 0; n < 1024; ++n) {
        const auto f = FontMetrics::parse({b.data(), n});
        CHECK_FALSE(f.has_value());
    }
    for (int i = 0; i < 200; ++i) {
        const std::size_t n = rng.next() % b.size();
        const auto f = FontMetrics::parse({b.data(), n});
        if (f) probe(*f);
    }
    // Corrupt the table directory and the tables the reader reads; their
    // ranges come from the directory, read here independently.
    const std::size_t count = (std::size_t{b[4]} << 8) | b[5];
    std::vector<std::pair<std::size_t, std::size_t>> spans{{0, 12 + 16 * count}};
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t r = 12 + 16 * i;
        const std::string tag(reinterpret_cast<const char*>(&b[r]), 4);
        auto be32 = [&](std::size_t o) {
            return (std::size_t{b[o]} << 24) | (std::size_t{b[o + 1]} << 16) |
                   (std::size_t{b[o + 2]} << 8) | std::size_t{b[o + 3]};
        };
        if (tag == "head" || tag == "hhea" || tag == "maxp" ||
            tag == "cmap" || tag == "OS/2" || tag == "post" ||
            tag == "name" || tag == "loca") {
            spans.emplace_back(be32(r + 8), std::min<std::size_t>(be32(r + 12), 4096));
        }
    }
    int parsed = 0;
    for (int i = 0; i < 1500; ++i) {
        const auto& [off, len] = spans[rng.next() % spans.size()];
        const std::size_t at = off + rng.next() % len;
        const std::uint8_t keep = b[at];
        b[at] = static_cast<std::uint8_t>(rng.next());
        const auto f = FontMetrics::parse(b);
        if (f) {
            ++parsed;
            probe(*f);
        }
        b[at] = keep;
    }
    CHECK(parsed > 0);  // most corruptions of unread fields still parse
}

TEST_CASE("font: decode_text refuses bad UTF-8, controls and missing "
          "glyphs") {
    const FontMetrics& f = dejavu_sans();
    const auto ok = decode_text("Ø 25.4 ′ µm", f);
    REQUIRE(ok.has_value());
    CHECK(*ok == U"Ø 25.4 ′ µm");
    for (const std::string& bad :
         {std::string("\xC3"), std::string("\xC0\xAF"),  // truncated, overlong
          std::string("\xED\xA0\x80"),                   // surrogate
          std::string("\xF4\x90\x80\x80"),               // > U+10FFFF
          std::string("\xFF"), std::string("a\tb"), std::string("a\nb"),
          std::string("\xC2\x85"), std::string("\x7F")}) {
        const auto r = decode_text(bad, f);
        REQUIRE_FALSE(r.has_value());
        CHECK(r.error().code == code::kTextInvalid);
    }
    // A private-use character DejaVu Sans has no glyph for.
    const auto miss = decode_text("a\U0010FFFD", f);
    REQUIRE_FALSE(miss.has_value());
    CHECK(miss.error().code == code::kFontMissingGlyph);
    CHECK(miss.error().message.find("U+10FFFD") != std::string::npos);
}

TEST_CASE("font: SHA-256 FIPS 180-4 test vectors") {
    CHECK(hex(detail::sha256("")) ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hex(detail::sha256("abc")) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hex(detail::sha256(
              "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(hex(detail::sha256(std::string(1000000, 'a'))) ==
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // 55, 56 and 64 bytes: the padding boundaries (Python hashlib).
    CHECK(hex(detail::sha256(std::string(55, 'a'))) ==
          "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    CHECK(hex(detail::sha256(std::string(56, 'a'))) ==
          "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    CHECK(hex(detail::sha256(std::string(64, 'a'))) ==
          "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
}
