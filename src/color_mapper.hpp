#pragma once
/// @file
/// Private: values to positions in a colour map, for images and for their
/// colour bars. Not installed.

#include <cplotplot/colormap.hpp>

#include <span>

namespace cplotplot::detail {

/// Whether positions wrap round, for phase.
/// @param map The colour map.
/// @return True for the cyclic ones.
[[nodiscard]] constexpr bool cyclic(Colormap map) noexcept {
    return map == Colormap::RomaO || map == Colormap::Twilight;
}

/// A colour map with its limits filled in. ColorScale describes the rules.
class ColorMapper {
public:
    /// Choose the limits.
    /// @param values The values to colour; they set the automatic limits.
    /// @param map    The colour map.
    /// @param scale  Limits and scaling.
    /// @return The mapper, or map_colors()'s errors.
    [[nodiscard]] static Expected<ColorMapper> make(
        std::span<const double> values, Colormap map,
        const ColorScale& scale);

    /// The colour of a value; transparent when it is not finite.
    /// @param v The value.
    /// @return The colour.
    [[nodiscard]] Color color(double v) const noexcept;

    /// Lower limit of a colour bar. It lies below upper() also when all
    /// values are equal or none is usable.
    /// @return The value.
    [[nodiscard]] double lower() const noexcept { return bar_low_; }
    /// Upper limit of a colour bar.
    /// @return The value.
    [[nodiscard]] double upper() const noexcept { return bar_high_; }
    /// Where a value stands on a colour bar.
    /// @param v A finite value.
    /// @return 0 at lower() to 1 at upper().
    [[nodiscard]] double bar_position(double v) const noexcept;

private:
    ColorMapper() = default;
    [[nodiscard]] double position(double v) const noexcept;

    Colormap map_{Colormap::Viridis};
    ColorScale scale_{};
    double low_{0.0}, high_{1.0};
    double bar_low_{0.0}, bar_high_{1.0};
    bool all_equal_{false};
};

}  // namespace cplotplot::detail
