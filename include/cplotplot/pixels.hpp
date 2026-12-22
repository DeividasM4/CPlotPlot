#pragma once
/// @file
/// Pixels in memory: what the CPU renderer returns, and what an image on a
/// sheet consists of.

#include <cplotplot/color.hpp>

#include <cstdint>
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

}  // namespace cplotplot
