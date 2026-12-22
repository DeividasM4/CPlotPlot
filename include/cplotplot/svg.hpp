#pragma once
/// @file
/// SVG writer for sheets.
///
/// write_svg() turns one sheet into a standalone SVG 1.1 document for
/// files and an app's preview, from the same display list and the same
/// font metrics as the PDF: the root is `width="<w>mm" height="<h>mm"`
/// with `viewBox="0 0 <w> <h>"` (user unit = 1 mm), the y axis flipped
/// (`y_svg = height - y`), paths as `<path d>` with the same segments and
/// Bézier control points, text as `<text>` at the baseline start the PDF
/// uses (alignment resolved with the font's advance widths, so no
/// `text-anchor`), `font-family="DejaVu Sans"`. The font is referenced by
/// name, not embedded. Numbers have at most 6 decimals (1 nm).
/// Deterministic like write_pdf().

#include <cplotplot/expected.hpp>
#include <cplotplot/sheet.hpp>

#include <string>

namespace cplotplot {

/// Write one sheet as an SVG document (UTF-8).
/// @param sheet The sheet.
/// @return The document, or write_pdf()'s errors for the same sheet.
[[nodiscard]] Expected<std::string> write_svg(const Sheet& sheet);

}  // namespace cplotplot
