#pragma once
/// @file
/// SVG writer for sheets.
///
/// write_svg() turns one sheet into a standalone SVG 1.1 document from the
/// same display list and the same font metrics as every other format: the
/// root is `width="<w>mm" height="<h>mm"` with `viewBox="0 0 <w> <h>"`
/// (user unit = 1 mm), the y axis flipped (`y_svg = height - y`), paths as
/// `<path d>` with the same segments and Bézier control points.
///
/// Text is drawn as glyph outlines by default, each glyph stored once, so
/// a file looks the same on every machine; an `aria-label` holds the text
/// for screen readers. With SvgText::Text it is written as `<text>` that
/// can be searched and edited; the font "DejaVu Sans" is then only named,
/// and a machine without it shows another one.
///
/// Markers are stored once and referred to. Names of stored shapes come
/// from their content, so several files can be placed in one web page.
/// Coordinates have 4 decimals (0.1 µm). Deterministic like write_pdf().

#include <cplotplot/expected.hpp>
#include <cplotplot/sheet.hpp>

#include <cstdint>
#include <string>

namespace cplotplot {

/// How text is written to an SVG file.
enum class SvgText : std::uint8_t {
    Outlines,  ///< As shapes: the same look everywhere.
    Text,      ///< As text: searchable, needs DejaVu Sans installed.
};

/// Settings of the SVG writer.
struct SvgOptions {
    SvgText text{SvgText::Outlines};  ///< Text as shapes or as text.
};

/// Write one sheet as an SVG document (UTF-8).
/// @param sheet   The sheet.
/// @param options Settings.
/// @return The document, or `sheet.invalid`, `text.invalid` or
///         `font.missing_glyph` for a sheet that cannot be drawn.
[[nodiscard]] Expected<std::string> write_svg(const Sheet& sheet,
                                              const SvgOptions& options = {});

}  // namespace cplotplot
