#pragma once
/// @file
/// Small types to describe how lines and points look, and the themes.

#include <cplotplot/color.hpp>
#include <cplotplot/colormap.hpp>

#include <cstdint>
#include <vector>

namespace cplotplot {

/// A colour from its usual hex form, `rgb(0x4C72B0)`.
/// @param hex Red, green and blue, two hex digits each.
/// @return The opaque colour.
[[nodiscard]] constexpr Color rgb(std::uint32_t hex) noexcept {
    return {static_cast<std::uint8_t>((hex >> 16) & 0xFFu),
            static_cast<std::uint8_t>((hex >> 8) & 0xFFu),
            static_cast<std::uint8_t>(hex & 0xFFu)};
}

/// The dashes of a line, as multiples of the line width: dash, gap, dash,
/// gap, ... An empty list is a solid line. `Dash{{8, 3}}` makes your own.
struct Dash {
    /// Lengths of dashes and gaps in turn; an even number of values.
    std::vector<double> pattern{};

    /// No gaps.
    /// @return The empty list.
    [[nodiscard]] static Dash solid() { return {}; }
    /// Dashes of 5 with gaps of 2 line widths.
    /// @return The list.
    [[nodiscard]] static Dash dashed() { return {{5.0, 2.0}}; }
    /// Square dots.
    /// @return The list.
    [[nodiscard]] static Dash dotted() { return {{1.0, 1.65}}; }
    /// Dash and dot in turn.
    /// @return The list.
    [[nodiscard]] static Dash dash_dot() { return {{6.0, 2.0, 1.0, 2.0}}; }

    /// Memberwise equality.
    friend bool operator==(const Dash&, const Dash&) = default;
};

/// The shape of a point.
enum class Marker : std::uint8_t {
    None,      ///< No marker.
    Circle,    ///< Filled circle.
    Square,    ///< Filled square.
    Triangle,  ///< Filled triangle, tip up.
    Diamond,   ///< Filled square on its corner.
    Plus,      ///< Two lines, upright.
    Cross,     ///< Two lines, diagonal.
    Star,      ///< Filled star with five points, one of them up.
};

/// Every visual setting of a figure. Copy a theme from `themes`, change
/// what you like and pass it to the figure. Sizes are in points
/// (1 pt = 1/72 inch) at the figure's final size.
struct Theme {
    Color background{};         ///< The page.
    Color panel{};              ///< Inside of the axes.
    Color text{};               ///< Titles, labels, legends.
    Color tick_text{};          ///< Numbers on the axes.
    Color muted{};              ///< Reference lines, secondary text.
    Color frame{};              ///< Frame and ticks.
    Color grid{};               ///< Grid lines.
    Color legend_background{};  ///< Behind a legend inside the axes.
    std::vector<Color> cycle{};  ///< Colours of the series, in this order.

    Colormap colormap{Colormap::Viridis};  ///< Images without their own.

    double title_size_pt{10.0};  ///< Panel titles (bold).
    double label_size_pt{9.0};   ///< Axis labels.
    double tick_size_pt{8.0};    ///< Numbers on the axes.
    double legend_size_pt{8.0};  ///< Legend text.
    double readout_name_size_pt{8.0};    ///< Names in a read-out.
    double readout_value_size_pt{13.0};  ///< Values in a read-out (bold).
    double suptitle_size_pt{12.0};  ///< Title of the whole figure (bold).
    double note_size_pt{8.0};       ///< Note below the figure.

    double line_width_pt{1.5};         ///< Plotted lines.
    double marker_size_pt{4.5};        ///< Width of a marker.
    /// Outline of a hollow marker; at most a fifth of its width.
    double marker_edge_width_pt{1.0};
    double frame_width_pt{0.8};        ///< Frame and ticks.
    double grid_width_pt{0.6};         ///< Grid lines.
    double tick_length_pt{3.0};        ///< Ticks, outside the frame.
    double minor_tick_length_pt{1.8};  ///< Ticks without a number.

    double edge_pad_pt{3.0};   ///< Page edge to the outermost text.
    double tick_pad_pt{3.5};   ///< Tick to its number.
    double label_pad_pt{4.0};  ///< Numbers to the axis label.
    double title_pad_pt{7.0};  ///< Frame to the title.
    double suptitle_pad_pt{9.0};  ///< Panels with their titles to the
                                  ///< figure's title.
    double note_pad_pt{7.0};      ///< The rest of the figure to the note.
    double panel_gap_pt{8.0};  ///< Between neighbouring panels.
    double colorbar_gap_pt{8.0};     ///< Panel to its colour bar.
    double colorbar_width_pt{10.0};  ///< Width of a colour bar.
    /// Free space around the data when the limits are automatic, as a
    /// fraction of the data's extent.
    double data_margin{0.05};
};

namespace themes {

/// For papers, documents and reports. The default.
/// @return The theme.
[[nodiscard]] Theme light();
/// For screens and dark user interfaces.
/// @return The theme.
[[nodiscard]] Theme dark();

}  // namespace themes

}  // namespace cplotplot
