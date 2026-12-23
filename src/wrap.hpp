#pragma once
/// @file
/// Private: text broken into lines. Not installed.

#include <cplotplot/font.hpp>

#include <string>
#include <vector>

namespace cplotplot::detail {

/// Split a text at its line breaks. Blank space at the end of the text is
/// dropped, a line break may be "\n" or "\r\n".
/// @param text The text.
/// @return The lines; none for a blank text.
[[nodiscard]] std::vector<std::string> split_lines(const std::string& text);

/// Break lines that are too long at spaces, or inside a word that is longer
/// than a whole line.
/// @param lines   Valid text, see decode_text().
/// @param size_mm Font size [mm].
/// @param weight  Regular or bold.
/// @param width   Room for a line [mm]. A character always gets one.
/// @return The lines, none wider than @p width.
[[nodiscard]] std::vector<std::string> wrap_lines(
    const std::vector<std::string>& lines, double size_mm, FontWeight weight,
    double width);

}  // namespace cplotplot::detail
