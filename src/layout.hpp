#pragma once
/// @file
/// From a figure to a display list. Not installed.

#include <cplotplot/figure.hpp>

namespace cplotplot {

/// Reads the private data of Figure and Axes (friend).
struct FigureLayout {
    /// Lay out a figure.
    /// @param figure The figure.
    /// @return The sheet, or the first problem found.
    [[nodiscard]] static Expected<Sheet> run(const Figure& figure);
};

}  // namespace cplotplot
