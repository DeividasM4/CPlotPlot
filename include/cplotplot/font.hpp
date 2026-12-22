#pragma once
/// @file
/// TrueType metrics reader and the embedded font.
///
/// FontMetrics reads only what text layout and the PDF font objects need
/// from a TrueType (`glyf`-outline sfnt) file: `head` (units per em,
/// bounding box), `hhea` (ascender, descender, number of advance widths),
/// `maxp` (glyph count), `hmtx` (advance widths), `cmap` (format 4 from
/// the Windows Unicode BMP subtable, format 12 from the Windows or
/// Unicode full-repertoire subtable), and, when present, `OS/2` (capital
/// height; without it the bounding box of 'H' from `loca` and the `glyf`
/// glyph header), `post` (italic angle) and `name` (PostScript name). Every
/// read is bounds-checked: malformed input is refused with
/// `font.invalid`, never read out of range. Checksums, hinting,
/// outlines and layout tables (kerning, GSUB/GPOS) are not read.
///
/// The fonts are DejaVu Sans Book and Bold 2.37 (third_party/dejavu/),
/// compiled into the library as byte arrays at build time; nothing is
/// looked up on the file system at run time.

#include <cplotplot/expected.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cplotplot {

/// Weight of the built-in font.
enum class FontWeight : std::uint8_t {
    Regular,  ///< DejaVu Sans Book.
    Bold,     ///< DejaVu Sans Bold.
};

/// Glyph-level metrics of one TrueType font. Immutable after parse();
/// safe to share between threads.
class FontMetrics {
public:
    /// Parse the tables of a TrueType font file. The bytes are not kept.
    /// @param bytes The complete font file.
    /// @return The metrics, or `font.invalid` naming the first
    ///         problem (missing or truncated table, inconsistent counts,
    ///         unsupported cmap, units per em outside 16..16384).
    [[nodiscard]] static Expected<FontMetrics> parse(
        std::span<const std::uint8_t> bytes);

    /// Glyph index of a Unicode code point.
    /// @param code_point Unicode scalar value.
    /// @return The glyph id, or 0 (.notdef) when the font has no glyph for
    ///         it.
    [[nodiscard]] std::uint16_t glyph(char32_t code_point) const noexcept;

    /// Advance width of a glyph [font units].
    /// @param glyph_id Glyph index (< glyph_count()).
    /// @return Its advance; the last advance-width entry for glyphs past
    ///         the hmtx long metrics (TrueType rule); 0 for an id >=
    ///         glyph_count().
    [[nodiscard]] std::uint16_t advance(std::uint16_t glyph_id) const noexcept;

    /// Font design units per em (`head.unitsPerEm`).
    /// @return Units per em, 16..16384.
    [[nodiscard]] std::uint16_t units_per_em() const noexcept {
        return units_per_em_;
    }
    /// Number of glyphs (`maxp.numGlyphs`). @return The count.
    [[nodiscard]] std::uint16_t glyph_count() const noexcept {
        return glyph_count_;
    }
    /// Typographic ascender (`hhea.ascender`) [font units]. @return It.
    [[nodiscard]] std::int16_t ascender() const noexcept { return ascender_; }
    /// Typographic descender (`hhea.descender`, negative below the
    /// baseline) [font units]. @return It.
    [[nodiscard]] std::int16_t descender() const noexcept {
        return descender_;
    }
    /// Capital height [font units]: `OS/2.sCapHeight` (table version >= 2),
    /// else the top of the outline of 'H' (`loca`, `glyf` header), else
    /// the ascender.
    /// @return The capital height.
    [[nodiscard]] std::int16_t cap_height() const noexcept {
        return cap_height_;
    }
    /// Font bounding box (`head` xMin, yMin, xMax, yMax) [font units].
    /// @return The four values in that order.
    [[nodiscard]] const std::array<std::int16_t, 4>& bbox() const noexcept {
        return bbox_;
    }
    /// Italic angle (`post.italicAngle`) [degrees], 0 without `post`.
    /// @return The angle.
    [[nodiscard]] double italic_angle() const noexcept {
        return italic_angle_;
    }
    /// PostScript name (`name` id 6), empty when absent or not ASCII.
    /// @return The name.
    [[nodiscard]] const std::string& postscript_name() const noexcept {
        return postscript_name_;
    }

private:
    /// One format-12 group: code points first..last map to glyphs
    /// start_glyph + (cp - first).
    struct CmapRange {
        char32_t first{0};             ///< First code point.
        char32_t last{0};              ///< Last code point (inclusive).
        std::uint32_t start_glyph{0};  ///< Glyph of first.
    };

    FontMetrics() = default;
    friend class FontParser;

    std::uint16_t units_per_em_{0};
    std::uint16_t glyph_count_{0};
    std::int16_t ascender_{0};
    std::int16_t descender_{0};
    std::int16_t cap_height_{0};
    std::array<std::int16_t, 4> bbox_{};
    double italic_angle_{0.0};
    std::string postscript_name_;
    std::vector<std::uint16_t> advances_;  ///< hmtx long metrics.
    /// Format-12 groups, sorted by first, non-overlapping (empty when the
    /// font has only a format-4 map).
    std::vector<CmapRange> ranges_;
    /// Format-4 map expanded to (code point, glyph), sorted by code point,
    /// glyph != 0 (used when ranges_ is empty).
    std::vector<std::pair<char32_t, std::uint16_t>> bmp_;
};

/// The bytes of the embedded DejaVu Sans Book 2.37 TrueType file,
/// unmodified (third_party/dejavu/VERSION.txt gives its SHA-256).
/// @return A view of static storage.
[[nodiscard]] std::span<const std::uint8_t> dejavu_sans_ttf() noexcept;

/// The metrics of the embedded DejaVu Sans, parsed once on first use
/// (thread-safe static initialisation).
/// @return The metrics; the build guarantees the font parses.
[[nodiscard]] const FontMetrics& dejavu_sans();

/// The bytes of the embedded DejaVu Sans Bold 2.37 TrueType file,
/// unmodified.
/// @return A view of static storage.
[[nodiscard]] std::span<const std::uint8_t> dejavu_sans_bold_ttf() noexcept;

/// The metrics of a weight of the built-in font, parsed once on first use
/// (thread-safe static initialisation).
/// @param weight Regular (dejavu_sans()) or bold.
/// @return The metrics; the build guarantees both fonts parse.
[[nodiscard]] const FontMetrics& builtin_font(FontWeight weight);

/// Decode UTF-8 text for the font: strict UTF-8 (no overlong
/// forms, surrogates, values above U+10FFFF), no control characters
/// (U+0000..U+001F, U+007F..U+009F), and every character with a glyph in
/// @p font.
/// @param utf8 The text.
/// @param font The font.
/// @return The code points, or `text.invalid` (bad UTF-8 or a
///         control character, naming the byte offset) or
///         `font.missing_glyph` (naming the character as U+XXXX).
[[nodiscard]] Expected<std::u32string> decode_text(std::string_view utf8,
                                                   const FontMetrics& font);

/// Advance width of a text line in the font (DejaVu Sans) at
/// @p size_mm, the sum of the glyph advances (no kerning). This
/// is the width the writers use for alignment.
/// @param utf8    The text (decode_text() rules).
/// @param size_mm Font size (em) [mm].
/// @param weight  Regular or bold.
/// @return The width [mm], or decode_text()'s error.
[[nodiscard]] Expected<double> text_width_mm(
    std::string_view utf8, double size_mm,
    FontWeight weight = FontWeight::Regular);

}  // namespace cplotplot
