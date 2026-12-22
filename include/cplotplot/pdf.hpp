#pragma once
/// @file
/// Minimal PDF 1.7 writer for sheets.
///
/// write_pdf() turns sheets into the bytes of one PDF file (ISO 32000-1):
/// one page per sheet, `/MediaBox` the sheet size (no
/// `/Rotate`), objects in a fixed order with a classic cross-reference
/// table, content streams uncompressed. Coordinates are written in points
/// (1 mm = 72 / 25.4 pt) with at most 4 decimals. Text uses one `Type0`
/// font (`CIDFontType2`, `Identity-H`) with a subset of DejaVu Sans as
/// `FontFile2`: only the glyphs used, numbered in order of first use
/// (CID = that number), with outlines and hinting unchanged and the font's
/// licence text (about 5 kB). `W` widths and a `ToUnicode` CMap of the same
/// glyphs make text search and copy work. The font objects are written only
/// when a sheet has text.
///
/// Output is a pure function of the arguments and the build (the
/// `/Producer` names the CPlotPlot version): no clock, no locale, no random
/// numbers, no thread dependence. `/ID` is derived from a SHA-256 of the
/// file body. Not claimed: PDF/A, tagged PDF, encryption, compression.

#include <cplotplot/expected.hpp>
#include <cplotplot/sheet.hpp>

#include <string>
#include <vector>

namespace cplotplot {

/// Document metadata of a PDF (the `/Info` dictionary).
struct PdfInfo {
    /// `/Title`: the user's figure title (UTF-8), omitted when empty.
    std::string title;
    /// `/CreationDate`: the figure's date field. Written (as
    /// `D:YYYYMMDD`) only when it is an ISO 8601 calendar date
    /// `YYYY-MM-DD` with a valid month and day; otherwise omitted. The
    /// writer never reads the clock.
    std::string date;
    /// `/Creator`: the program that made the figure (UTF-8), omitted
    /// when empty.
    std::string creator;
};

/// Write sheets as one PDF file.
/// @param sheets The pages, in order; at least one.
/// @param info   Metadata.
/// @return The file bytes, or the first problem: `sheet.invalid`
///         (no sheet; a page size not finite or not > 0 or above
///         kMaxCoordinateMm; a coordinate, line width, dash or font size
///         not finite, out of range or not > 0; a fill on an open path is
///         allowed and closes it), `text.invalid`,
///         `font.missing_glyph` (decode_text()), or `format.unsupported`:
///         the writer draws only black lines, areas and regular text so
///         far (docs/ROADMAP.md, milestone 2).
[[nodiscard]] Expected<std::string> write_pdf(const std::vector<Sheet>& sheets,
                                              const PdfInfo& info);

}  // namespace cplotplot
