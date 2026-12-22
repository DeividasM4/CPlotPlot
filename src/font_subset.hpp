#pragma once
/// @file
/// Private: a TrueType font cut down to the glyphs a PDF uses. Not
/// installed.

#include <cplotplot/expected.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cplotplot::detail {

/// The glyphs a document uses, renumbered 0, 1, 2, ... in order of first
/// use. Glyph 0 (.notdef) is always there and stays 0.
class GlyphSubset {
public:
    GlyphSubset() { (void)add(0); }

    /// Add a glyph, unless it is there already.
    /// @param glyph Glyph id in the full font.
    /// @return Its id in the subset.
    std::uint16_t add(std::uint16_t glyph);

    /// Glyph ids in the full font; the index is the id in the subset.
    /// @return The list, starting with 0.
    [[nodiscard]] const std::vector<std::uint16_t>& glyphs() const noexcept {
        return glyphs_;
    }

private:
    std::vector<std::uint16_t> glyphs_;
    std::map<std::uint16_t, std::uint16_t> ids_;  ///< full -> subset
};

/// Build a TrueType file with only the given glyphs, for embedding in a
/// PDF (ISO 32000-1 9.9). Glyphs that composite glyphs are made of are
/// added after them. Outlines, side bearings, advance widths and hinting
/// are kept as they are, and so are the copyright notice and the licence
/// text in `name`, which font licences ask to keep in every copy. Tables a
/// PDF does not need (`cmap`, `OS/2`, `post`, kerning and layout) are left
/// out, so the result is not a font to install.
/// @param font   The complete font file (`glyf` outlines).
/// @param glyphs Glyphs to keep, the new id being the index: distinct,
///               starting with 0.
/// @return The file bytes, or `font.invalid` (missing or truncated table,
///         glyph id or outline out of range).
[[nodiscard]] Expected<std::string> subset_truetype(
    std::span<const std::uint8_t> font, std::vector<std::uint16_t> glyphs);

/// The six capital letters that mark a subset in its PDF font name
/// (ISO 32000-1 9.6.4), derived from the subset's bytes.
/// @param subset The subset font file.
/// @return The tag, without the plus sign.
[[nodiscard]] std::string subset_tag(std::string_view subset);

}  // namespace cplotplot::detail
