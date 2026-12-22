#pragma once
/// @file
/// Where the bars of a panel stand: bar charts and histograms, in the units
/// of the axes. Not installed.

#include <cplotplot/expected.hpp>

#include "figure_data.hpp"

#include <limits>
#include <span>
#include <vector>

namespace cplotplot::detail {

/// One bar.
struct Block {
    double low{0.0}, high{0.0};  ///< Its sides along the positions.
    double from{0.0}, to{0.0};   ///< Its ends along the values.
    /// Whether another bar can touch it at the low or high side; a thin
    /// gap is left there.
    bool gap_low{false}, gap_high{false};
};

/// All bars of a panel.
struct BarPlan {
    /// One list per series; empty for lines and points.
    std::vector<std::vector<Block>> blocks;
    /// Where the axis of the positions ends when nothing else is drawn,
    /// for bar(); low > high: there is no such series.
    double low{std::numeric_limits<double>::infinity()};
    double high{-std::numeric_limits<double>::infinity()};
    bool horizontal{false};  ///< For bar(): the positions are on y.
};

/// Place the bars of a panel.
/// @param series What the panel shows.
/// @return The bars, or `figure.invalid` naming the series.
[[nodiscard]] Expected<BarPlan> place_bars(const std::vector<Series>& series);

/// The edges that histogram() uses.
/// @param values The values.
/// @param bins   The bins.
/// @return The edges, or `bins.invalid`.
[[nodiscard]] Expected<std::vector<double>> bin_edges(
    std::span<const double> values, const Bins& bins);

}  // namespace cplotplot::detail
