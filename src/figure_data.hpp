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

/// One axis as the user set it up.
struct AxisSettings {
    std::optional<std::pair<double, double>> limits;
    Scale scale{Scale::Linear};
    std::optional<std::vector<double>> ticks;
    std::vector<std::string> tick_labels;
    std::string label;
};

struct Axes::Data {
    int index{0};  ///< Place in the grid.
    std::vector<Series> series;
    AxisSettings x, y;
    std::string title;
    Aspect aspect{Aspect::Auto};
    bool grid{true};
    std::optional<LegendOptions> legend;
};

struct Figure::Data {
    FigureOptions options;
    int rows{0}, columns{0};  ///< 0: no panel yet.
    bool bad_grid{false};     ///< Panels from different grids.
    GridOptions share;
    std::vector<std::unique_ptr<Axes>> axes;
    std::optional<FigureLegendOptions> legend;
};

}  // namespace cplotplot
