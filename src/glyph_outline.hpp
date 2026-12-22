#pragma once
/// @file
/// Outlines of TrueType glyphs, for the SVG writer and the pixel renderer.
/// Not installed.

#include <cplotplot/expected.hpp>
#include <cplotplot/font.hpp>
#include <cplotplot/sheet.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace cplotplot::detail {

/// One piece of a contour, from the end of the piece before it.
struct GlyphSegment {
    bool curve{false};  ///< Quadratic Bézier, else a straight line.
    Point c{};          ///< Control point (curve only) [font units].
    Point to{};         ///< End point [font units].
};

/// One closed contour. Fill with the non-zero winding rule.
struct GlyphContour {
    Point start{};                       ///< First point [font units].
    std::vector<GlyphSegment> segments;  ///< The last one ends at start.
};

/// Read the outline of a glyph from the `glyf` table, composite glyphs
/// included; hinting is ignored.
/// @param font  The TrueType file.
/// @param glyph Glyph index.
/// @return The contours (none for a space), or `font.invalid` for a glyph
///         index or data out of range.
[[nodiscard]] Expected<std::vector<GlyphContour>> glyph_outline(
    std::span<const std::uint8_t> font, std::uint16_t glyph);

/// The outline of a glyph of the built-in font.
/// @param weight Regular or bold.
/// @param glyph  Glyph index in that font.
/// @return The contours.
[[nodiscard]] std::vector<GlyphContour> builtin_outline(FontWeight weight,
                                                        std::uint16_t glyph);

}  // namespace cplotplot::detail
