#pragma once
/// @file
/// Pixels: draw a sheet into memory and write it as a PNG file.
///
/// The renderer runs on the CPU and draws the same display list as the SVG
/// writer. Every shape, glyphs and lines included, is filled with the
/// non-zero winding rule on 16 lines per pixel row with exact horizontal
/// coverage. Coordinates are rounded to 1/256 pixel first and everything
/// after that is integer arithmetic. Colours are mixed in sRGB, as browsers
/// and matplotlib do.

#include <cplotplot/expected.hpp>
#include <cplotplot/sheet.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cplotplot {

/// Largest width and height of an image [pixels].
inline constexpr int kMaxImageSide = 32768;
/// Largest number of pixels of an image.
inline constexpr std::int64_t kMaxImagePixels = std::int64_t{1} << 28;

/// An image in memory, ready to upload as an RGBA8 texture (sRGB).
struct Image {
    int width{0};   ///< Pixels per row.
    int height{0};  ///< Rows.
    /// Red, green, blue, opacity per pixel, rows from the top without
    /// padding; opacity is not multiplied into the colours.
    std::vector<std::uint8_t> rgba{};

    /// The colour of a pixel.
    /// @param x Column, 0 at the left; must be < width.
    /// @param y Row, 0 at the top; must be < height.
    /// @return The colour.
    [[nodiscard]] Color at(int x, int y) const;
};

/// Draw a sheet into a transparent image. The size is the page size times
/// the resolution, rounded to whole pixels.
/// @param sheet The sheet.
/// @param dpi   Pixels per inch, > 0.
/// @return The image, `image.invalid` when the size is 0 or beyond
///         kMaxImageSide or kMaxImagePixels, or write_svg()'s errors for
///         the same sheet.
[[nodiscard]] Expected<Image> render_image(const Sheet& sheet, double dpi);

/// Write an image as a PNG file, without an opacity channel when every
/// pixel is opaque.
/// @param image The image.
/// @param dpi   Resolution stored in the file, or 0 for none.
/// @return The file bytes, or `image.invalid` when the pixel data do not
///         match the size.
[[nodiscard]] Expected<std::string> write_png(const Image& image,
                                              double dpi = 0.0);

}  // namespace cplotplot
