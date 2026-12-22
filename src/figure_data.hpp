#pragma once
/// @file
/// What Figure and Axes store. Not installed.

#include <cplotplot/figure.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cplotplot {

/// One call of plot() or scatter().
struct Series {
    std::vector<double> x, y;
    std::string label;
    std::optional<Color> color;
    std::optional<double> line_width_pt;
    Dash dash;
    Marker marker{Marker::None};
    std::optional<double> marker_size_pt;
    double opacity{1.0};
    bool line{true};
};

/// One call of imshow().
struct ImagePlot {
    std::vector<double> values;
    int rows{0}, columns{0};
    ImageOptions options;

    /// The edges, also when the user gave none.
    [[nodiscard]] Extent extent() const {
        if (options.extent) return *options.extent;
        const double right = columns - 0.5, last = rows - 0.5;
        return options.origin == Origin::Upper
                   ? Extent{-0.5, right, last, -0.5}
                   : Extent{-0.5, right, -0.5, last};
    }
};

/// One axis as the user set it up.
struct AxisSettings {
    std::optional<std::pair<double, double>> limits;
    Scale scale{Scale::Linear};
    std::optional<std::vector<double>> ticks;
    std::vector<std::string> tick_labels;
    std::string label;
};

struct Axes::Data {
    Cell cell;
    Axes* share_x{nullptr};  ///< May belong to another figure: compare it
    Axes* share_y{nullptr};  ///< with the figure's panels before use.
    std::vector<Series> series;
    std::vector<ImagePlot> images;
    std::optional<ColorbarOptions> colorbar;
    AxisSettings x, y;
    std::string title;
    std::optional<Aspect> aspect;  ///< Empty: depends on the images.
    std::optional<bool> grid;      ///< Likewise.
    std::optional<LegendOptions> legend;

    [[nodiscard]] bool equal() const {
        return aspect ? *aspect == Aspect::Equal : !images.empty();
    }
    [[nodiscard]] bool grid_shown() const {
        return grid.value_or(images.empty());
    }
};

struct Figure::Data {
    FigureOptions options;
    int rows{0}, columns{0};  ///< 0: no panel yet.
    bool bad_grid{false};     ///< Panels from different grids.
    GridOptions share;
    std::vector<std::unique_ptr<Axes>> axes;
    std::vector<std::pair<Cell, std::vector<Readout>>> readouts;
    std::optional<FigureLegendOptions> legend;
};

}  // namespace cplotplot
