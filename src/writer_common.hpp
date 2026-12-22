#pragma once
/// @file
/// Private helpers shared by the PDF and SVG writers. Not
/// installed.

#include <cplotplot/expected.hpp>
#include <cplotplot/font.hpp>
#include <cplotplot/sheet.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cplotplot::detail {

/// The embedded font file (generated source, cmake/EmbedFile.cmake).
extern const std::uint8_t kDejaVuSansTtf[];
/// Its size in bytes.
extern const std::size_t kDejaVuSansTtfSize;

/// The embedded bold font file and its size in bytes.
extern const std::uint8_t kDejaVuSansBoldTtf[];
extern const std::size_t kDejaVuSansBoldTtfSize;

/// Format a finite number in fixed notation with at most @p decimals
/// decimals, rounded correctly (std::to_chars), trailing zeros and a
/// trailing point removed, `-0` written as `0`; locale-independent.
/// @param value    The number (finite, |value| <= 1e9).
/// @param decimals Decimals, 0..9.
/// @return The text, e.g. 12.5, -0.0001, 3.
[[nodiscard]] std::string format_number(double value, int decimals);

/// Decode strict UTF-8 (no overlong forms, surrogates or values above
/// U+10FFFF) without control characters (U+0000..U+001F,
/// U+007F..U+009F).
/// @param utf8 The text.
/// @return The code points, or `text.invalid` naming the byte
///         offset.
[[nodiscard]] Expected<std::u32string> decode_utf8(std::string_view utf8);

/// Check every number of a sheet (page size, coordinates, line widths,
/// font sizes) for the writers.
/// @param sheet The sheet.
/// @return Success, or `sheet.invalid` naming the item index.
[[nodiscard]] Expected<void> check_sheet(const Sheet& sheet);

/// A text item resolved for writing.
struct PlacedText {
    std::u32string chars;              ///< Code points, in order.
    std::vector<std::uint16_t> glyphs; ///< Glyph ids, one per code point.
    Point origin{};       ///< Start of the baseline [mm].
    double size_mm{0.0};  ///< Font size (em) [mm].
    /// Unit vector along the line; the glyphs' up direction is (-y, x).
    Point along{1.0, 0.0};
};

/// Resolve a text item's glyphs and the baseline start from its anchor,
/// alignment and the advance widths of its font (no kerning).
/// @param item The text item (numbers already checked).
/// @return The placed text, or decode_text()'s error.
[[nodiscard]] Expected<PlacedText> place_text(const TextItem& item);

/// SHA-256 of a byte string (FIPS 180-4).
/// @param data The bytes.
/// @return The 32-byte digest.
[[nodiscard]] std::array<std::uint8_t, 32> sha256(std::string_view data);

}  // namespace cplotplot::detail
