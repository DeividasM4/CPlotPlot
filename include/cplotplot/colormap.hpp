#pragma once
/// @file
/// Colour maps, and scaling values to their colours.
///
/// A map is a table of 256 colours over the positions 0 to 1. The sources
/// and licences of the tables are in third_party/colormaps/.

#include <cplotplot/color.hpp>
#include <cplotplot/expected.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace cplotplot {

/// The built-in colour maps.
enum class Colormap : std::uint8_t {
    Viridis,  ///< The default: evenly spaced, dark to light.
    Turbo,    ///< Rainbow: shows faint detail, not evenly spaced.
    Balance,  ///< Diverging, for signed data: blue, light grey, red.
    RomaO,    ///< Cyclic, for phase: the last colour meets the first.
    /// Cyclic, too: nearly white at both ends, nearly black in the middle,
    /// through blue below it and red above.
    Twilight,
    Inferno,  ///< Evenly spaced like Viridis, from black to pale yellow.
};

/// How a value moves along the colour map between the two limits.
enum class Scaling : std::uint8_t {
    Linear,  ///< In proportion to the value.
    Log,     ///< In proportion to its logarithm.
    Power,   ///< Position to the power ColorScale::gamma.
};

/// How map_colors() turns values into positions in a colour map.
///
/// A limit left empty is chosen as follows, from the finite values only:
/// - Viridis, Turbo, Inferno: the smallest and the largest value. With Log,
///   values at or below zero are not counted.
/// - Balance: minus and plus the largest absolute value, so zero has the
///   middle colour. If one limit is given, the other is its negative.
/// - RomaO, Twilight: -pi and pi. If one limit is given, the other is 2 pi away.
struct ColorScale {
    std::optional<double> vmin{};       ///< Value at position 0.
    std::optional<double> vmax{};       ///< Value at position 1.
    Scaling scaling{Scaling::Linear};   ///< How values are spread.
    /// Exponent for Scaling::Power, > 0. Below 1 it lifts faint values.
    /// For Balance it acts from the middle outwards, on both sides alike.
    double gamma{0.5};
};

/// The colour at one position of a map.
/// @param map The colour map.
/// @param t   Position. Outside 0 to 1 the end colour is used; RomaO
///            and Twilight wrap round instead.
/// @return The colour, opaque; transparent when @p t is not finite.
[[nodiscard]] Color sample(Colormap map, double t) noexcept;

/// One colour for each value.
///
/// Values outside the limits get the end colours; for RomaO and Twilight
/// they wrap round, because phase repeats. With Log, a value at or below zero counts
/// as below the limits. If both limits are automatic and all values are
/// equal, Viridis, Turbo and Inferno give the middle colour. Values that
/// are not finite are transparent.
/// @param values The values, in any order.
/// @param map    The colour map.
/// @param scale  Limits and scaling.
/// @return As many colours as values, in the same order; or
///         `scale.invalid` for a limit that is not finite, vmin not below
///         vmax, Log with a limit at or below zero, or a Power gamma that
///         is not finite and > 0.
[[nodiscard]] Expected<std::vector<Color>> map_colors(
    std::span<const double> values, Colormap map,
    const ColorScale& scale = {});

}  // namespace cplotplot
