#pragma once
/// @file
/// A colour with opacity.
///
/// Depends on nothing but the standard library.

#include <cstdint>

namespace cplotplot {

/// An sRGB colour, 8 bits per channel; opacity is not multiplied in.
struct Color {
    std::uint8_t r{0};    ///< Red.
    std::uint8_t g{0};    ///< Green.
    std::uint8_t b{0};    ///< Blue.
    std::uint8_t a{255};  ///< Opacity: 0 transparent, 255 opaque.

    /// Memberwise equality.
    friend bool operator==(const Color&, const Color&) = default;
};

}  // namespace cplotplot
