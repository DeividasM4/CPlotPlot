#pragma once
/// @file
/// Private: the colour bar beside a panel, the same for images and
/// surfaces. Not installed.

#include <cplotplot/colormap.hpp>
#include <cplotplot/figure.hpp>

#include "color_mapper.hpp"
#include "drawing.hpp"
#include "ticks.hpp"

namespace cplotplot::detail {

/// Distance from a frame to the note above it [mm].
inline constexpr double kNoteRise = 5.0 * kMmPerPt;

/// The colour bar of a panel.
struct Bar {
    ColorMapper mapper;
    Colormap map{Colormap::Viridis};
    ColorScale scale{};
    double opacity{1.0};
    Ticks ticks{};
    double number_width{0.0};  ///< Of the widest number [mm].
};

/// Choose the ticks of a colour bar.
/// @param b       The bar; its ticks are replaced.
/// @param options What the user set.
/// @param theme   For the text size.
/// @param length  Length of the bar [mm].
void make_bar_ticks(Bar& b, const ColorbarOptions& options,
                    const Theme& theme, double length);

/// Room that a colour bar needs beside and above its panel.
/// @param b       The bar with its ticks.
/// @param options What the user set.
/// @param theme   Sizes.
/// @param height  Height of the panel [mm].
/// @return Distances from the panel's edges; the left one is 0.
[[nodiscard]] Margins bar_margins(const Bar& b,
                                  const ColorbarOptions& options,
                                  const Theme& theme, double height);

/// Draw a colour bar at the right of a panel.
/// @param drawing Where it is drawn.
/// @param panel   The panel [mm]; the bar has its height.
/// @param b       The bar with its ticks.
/// @param options What the user set.
void draw_bar(Drawing& drawing, const Rect& panel, const Bar& b,
              const ColorbarOptions& options);

}  // namespace cplotplot::detail
