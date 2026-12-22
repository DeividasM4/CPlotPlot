#pragma once
/// @file
/// Private: images as SVG and PDF files store them. Not installed.

#include <cplotplot/sheet.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cplotplot::detail {

/// Pixels as numbers in a colour table.
struct Palette {
    std::vector<Color> colors;  ///< At most 256, in order of first use.
    std::string index;          ///< One byte per pixel.
};

/// The colour table of an image.
/// @param image The image.
/// @return The table, or none when there are more than 256 colours.
[[nodiscard]] std::optional<Palette> make_palette(const Image& image);

/// Whether any pixel lets the background show through.
/// @param image The image.
/// @return True unless every opacity is 255.
[[nodiscard]] bool see_through(const Image& image) noexcept;

/// How often a vector file repeats each pixel across and down.
struct Repeat {
    int x{1};  ///< Times across.
    int y{1};  ///< Times down.
};

/// Some viewers blur between pixels although the file asks for sharp ones.
/// Large pixels are therefore written as blocks of small equal ones, so
/// that the blur stays below kMaxBlurMm; never more than kMaxRepeatedSide
/// pixels per side.
/// @param item The image on its sheet.
/// @return The number of repeats.
[[nodiscard]] Repeat sharp_repeat(const ImageItem& item) noexcept;
inline constexpr double kMaxBlurMm = 0.1;       ///< See sharp_repeat().
inline constexpr int kMaxRepeatedSide = 2048;   ///< See sharp_repeat().

/// An image with every pixel repeated.
/// @param image The image.
/// @param by    How often.
/// @return The larger image, showing the same.
[[nodiscard]] Image repeated(const Image& image, Repeat by);

/// The rows of an image, each with the PNG filter (PNG specification, 9)
/// that promises the best compression, for PNG and for PDF's PNG
/// predictors.
/// @param raw Bytes of all rows.
/// @param row Bytes per row.
/// @param bpp Bytes per pixel.
/// @return Per row a byte naming the filter, then the filtered bytes.
[[nodiscard]] std::string png_filtered(std::string_view raw, std::size_t row,
                                       std::size_t bpp);

/// A PNG file that uses a colour table where that is possible.
/// @param image The image; its size and data match.
/// @return The file bytes.
[[nodiscard]] std::string small_png(const Image& image);

}  // namespace cplotplot::detail
