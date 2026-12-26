#pragma once
/// @file
/// What Figure and Axes store. Not installed.

#include <cplotplot/figure.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cplotplot {

/// What a series is.
enum class SeriesKind : std::uint8_t {
    Curve,      ///< plot() or scatter().
    Bars,       ///< bar() or barh().
    Histogram,  ///< hist(); y holds the values.
    Rule,       ///< axvline(): x holds its place; axhline(): y does.
    Band,       ///< axvspan(): x holds both ends; axhspan(): y does.
};

/// One call of plot(), scatter(), bar(), hist() or the like.
struct Series {
    std::vector<double> x, y;
    std::string label;
    std::optional<Color> color;
    std::optional<double> line_width_pt;
    Dash dash;
    Marker marker{Marker::None};
    std::optional<double> marker_size_pt;
    double opacity{1.0};
    bool own_opacity{true};  ///< False: depends on the number of histograms.
    bool line{true};
    SeriesKind kind{SeriesKind::Curve};
    bool horizontal{false};          ///< Bars or a rule from left to right.
    std::vector<std::string> names;  ///< Of bars, in place of x.
    double width{0.8};               ///< Of bars.
    bool stacked{false};             ///< Bars on the series before.
    Bins bins;                       ///< Of a histogram.
    bool density{false};
    bool outline{false};
    std::string text;  ///< Beside a rule.
    bool hollow{false};  ///< Only the outline of the markers.
};

/// One call of imshow() or pcolormesh().
struct ImagePlot {
    std::vector<double> values;
    int rows{0}, columns{0};
    ImageOptions options;
    bool mesh{false};     ///< From pcolormesh(), with x and y.
    bool slanted{false};  ///< x and y per value, not per column and row.
    std::vector<double> x{}, y{};

    /// The edges, also when the user gave none. Not for a mesh.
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
        return aspect ? *aspect == Aspect::Equal
                      : std::ranges::any_of(images, [](const ImagePlot& i) {
                            return !i.mesh;
                        });
    }
    [[nodiscard]] bool grid_shown() const {
        return grid.value_or(images.empty());
    }
};

/// What PolarAxes stores.
struct PolarPlot {
    Cell cell;
    std::vector<Series> series;  ///< x: angles [rad], y: radii.
    std::vector<ImagePlot> images;  ///< x: radii, y: angles [rad].
    AxisSettings r;
    std::optional<std::vector<double>> angles;  ///< [degrees]
    std::vector<std::string> angle_labels;
    std::optional<double> number_angle;  ///< [degrees]
    bool numbers_above{true};            ///< Over the data.
    ThetaZero zero{ThetaZero::East};
    ThetaDirection direction{ThetaDirection::CounterClockwise};
    std::string title;
    std::optional<bool> grid;  ///< Empty: depends on the images.
    std::optional<LegendOptions> legend;

    [[nodiscard]] bool grid_shown() const {
        return grid.value_or(images.empty());
    }
};

/// One call of plot_surface().
struct SurfacePlot {
    std::vector<double> x, y, z;
    int rows{0}, columns{0};
    bool grid{false};  ///< x per column and y per row, not per point.
    SurfaceOptions options;
};

/// What Axes3D stores.
struct SpacePlot {
    Cell cell;
    std::vector<SurfacePlot> surfaces;
    std::optional<ColorbarOptions> colorbar;
    View view;
    std::array<double, 3> aspect{1.0, 1.0, 0.55};
    std::array<AxisSettings, 3> axes;  ///< x, y, z.
    std::string title;
    bool grid{true};
};

struct Figure::Data {
    FigureOptions options;
    int rows{0}, columns{0};  ///< 0: no panel yet.
    bool bad_grid{false};     ///< Panels from different grids.
    GridOptions share;
    std::vector<std::unique_ptr<Axes>> axes;
    std::vector<std::unique_ptr<PolarAxes>> polar;
    std::vector<std::unique_ptr<Axes3D>> space;
    std::vector<std::pair<Cell, std::vector<Readout>>> readouts;
    std::optional<FigureLegendOptions> legend;
    std::string suptitle, note;
};

}  // namespace cplotplot
