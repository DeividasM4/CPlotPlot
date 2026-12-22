#pragma once
/// @file
/// Figures and axes: the plotting API.
///
///     Figure fig({.width_mm = 150, .height_mm = 90});
///     Axes& ax = fig.subplot(1, 1, 0);
///     ax.plot(x, y, {.label = "measured"});
///     ax.set_xlabel("Time (s)");
///     ax.legend();
///     auto saved = fig.save("figure.svg");
///
/// Names follow matplotlib. Options are structs with named members, given
/// in the order in which the struct declares them. Data are copied. Adding
/// data never fails: what is wrong with it is reported by save(), render()
/// and the like, naming the panel and the series.

#include <cplotplot/expected.hpp>
#include <cplotplot/image.hpp>
#include <cplotplot/pdf.hpp>
#include <cplotplot/sheet.hpp>
#include <cplotplot/style.hpp>
#include <cplotplot/svg.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace cplotplot {

/// Options of Axes::plot().
struct PlotOptions {
    std::string label{};           ///< Name in the legend; empty: not listed.
    std::optional<Color> color{};  ///< Default: the next of the theme.
    std::optional<double> line_width_pt{};   ///< Default: the theme's.
    Dash dash{};                             ///< Solid by default.
    Marker marker{Marker::None};             ///< Drawn at every point.
    std::optional<double> marker_size_pt{};  ///< Width; default: theme's.
    double opacity{1.0};                     ///< 0 to 1.
};

/// Options of Axes::scatter().
struct ScatterOptions {
    std::string label{};           ///< Name in the legend; empty: not listed.
    std::optional<Color> color{};  ///< Default: the next of the theme.
    Marker marker{Marker::Circle};  ///< Shape of the points.
    /// Width of a point (matplotlib's `s` is this squared). Default: the
    /// theme's.
    std::optional<double> marker_size_pt{};
    double opacity{1.0};  ///< 0 to 1.
};

/// One line of a legend written by hand.
struct LegendEntry {
    std::string label{};           ///< The text.
    std::optional<Color> color{};  ///< Default: the theme's muted colour.
    std::optional<double> line_width_pt{};   ///< Default: the theme's.
    Dash dash{};                             ///< Solid by default.
    Marker marker{Marker::None};             ///< Drawn in the middle.
    std::optional<double> marker_size_pt{};  ///< Default: the theme's.
    bool line{true};                         ///< False: only the marker.
};

/// Where a legend goes inside the axes.
enum class Loc : std::uint8_t {
    Best,  ///< The place where it covers least data.
    UpperRight, UpperLeft, LowerLeft, LowerRight, CenterRight, CenterLeft,
    UpperCenter, LowerCenter, Center,
};

/// Options of Axes::legend().
struct LegendOptions {
    Loc loc{Loc::Best};  ///< Place inside the axes.
    int columns{1};      ///< Number of columns, filled top to bottom.
    double marker_scale{1.0};  ///< Marker size relative to the plot.
    /// Entries written by hand; empty: every series with a label.
    std::vector<LegendEntry> entries{};
};

/// Options of Figure::legend(), the legend below all panels.
struct FigureLegendOptions {
    int columns{0};            ///< 0: as many as fit in the width.
    double marker_scale{1.0};  ///< Marker size relative to the plot.
    /// Entries written by hand; empty: every series with a label. A label
    /// with the same look in several panels is listed once.
    std::vector<LegendEntry> entries{};
};

/// How values are placed along an axis.
enum class Scale : std::uint8_t {
    Linear,  ///< Equal steps for equal differences.
    Log,     ///< Equal steps for equal ratios; values <= 0 are left out.
};

/// Shape of the plotting area.
enum class Aspect : std::uint8_t {
    Auto,   ///< Fills the space there is.
    Equal,  ///< One unit is equally long on both axes.
};

/// One panel of a figure. Made by Figure; the reference stays valid as
/// long as the figure, also when the figure is moved.
class Axes {
public:
    Axes(const Axes&) = delete;
    Axes& operator=(const Axes&) = delete;
    ~Axes();

    /// Draw a line through points. A point that is not finite breaks it.
    /// @param x       Horizontal values.
    /// @param y       Vertical values, as many as @p x.
    /// @param options Look and label.
    void plot(std::span<const double> x, std::span<const double> y,
              const PlotOptions& options = {});
    /// Draw single points. A point that is not finite is left out.
    /// @param x       Horizontal values.
    /// @param y       Vertical values, as many as @p x.
    /// @param options Look and label.
    void scatter(std::span<const double> x, std::span<const double> y,
                 const ScatterOptions& options = {});

    /// Set the limits of the x axis; first > last turns it round.
    /// @param first Value at the left edge.
    /// @param last  Value at the right edge.
    void set_xlim(double first, double last);
    /// Set the limits of the y axis; first > last turns it round.
    /// @param first Value at the lower edge.
    /// @param last  Value at the upper edge.
    void set_ylim(double first, double last);
    /// Linear or logarithmic x axis.
    /// @param scale The scale.
    void set_xscale(Scale scale);
    /// Linear or logarithmic y axis.
    /// @param scale The scale.
    void set_yscale(Scale scale);
    /// Place the ticks of the x axis yourself.
    /// @param values Where; empty: no ticks. Those outside the limits are
    ///               not drawn.
    /// @param labels Their texts, as many as values; empty: the numbers.
    void set_xticks(std::vector<double> values,
                    std::vector<std::string> labels = {});
    /// Place the ticks of the y axis yourself; see set_xticks().
    /// @param values Where.
    /// @param labels Their texts, or empty.
    void set_yticks(std::vector<double> values,
                    std::vector<std::string> labels = {});
    /// Label of the x axis. @param text One line of text.
    void set_xlabel(std::string text);
    /// Label of the y axis. @param text One line of text.
    void set_ylabel(std::string text);
    /// Title above the panel. @param text One line of text.
    void set_title(std::string text);
    /// Free or equal scaling of both axes.
    /// @param aspect The choice.
    void set_aspect(Aspect aspect);
    /// Show or hide the grid.
    /// @param visible Whether it is drawn.
    void grid(bool visible);
    /// Add a legend inside the axes.
    /// @param options Place, columns, entries.
    void legend(const LegendOptions& options = {});

private:
    friend class Figure;
    friend struct FigureLayout;
    struct Data;
    Axes();
    std::unique_ptr<Data> data_;
};

/// The panels made by Figure::subplots(). A small handle: copy it freely,
/// it stays valid as long as the figure.
class AxesGrid {
public:
    /// A panel by its number, row by row from the top left.
    /// @param index Number, 0 .. size() - 1.
    /// @return The panel.
    [[nodiscard]] Axes& operator[](std::size_t index) const {
        return *axes_[index];
    }
    /// A panel by row and column.
    /// @param row    Row, 0 at the top.
    /// @param column Column, 0 at the left.
    /// @return The panel.
    [[nodiscard]] Axes& operator()(int row, int column) const {
        return *axes_[static_cast<std::size_t>(row * columns_ + column)];
    }
    /// Number of panels. @return Rows times columns.
    [[nodiscard]] std::size_t size() const noexcept { return axes_.size(); }

private:
    friend class Figure;
    std::vector<Axes*> axes_;
    int columns_{1};
};

/// Options of Figure::subplots().
struct GridOptions {
    /// One set of x limits for all panels; numbers only below the lowest.
    bool share_x{false};
    /// One set of y limits for all panels; numbers only at the left.
    bool share_y{false};
};

/// Options of a figure.
struct FigureOptions {
    double width_mm{150.0};        ///< Page width.
    double height_mm{90.0};        ///< Page height.
    Theme theme{themes::light()};  ///< The look.
};

/// Options of Figure::save(), render() and show().
struct SaveOptions {
    double dpi{200.0};                ///< Pixels per inch (PNG, image).
    SvgText svg_text{SvgText::Outlines};  ///< How SVG files hold text.
    PdfInfo pdf{};  ///< Title, date and program stored in PDF files.
};

/// A page with one or more panels. Spacing is automatic: labels, titles
/// and legends get the room they need and the panels share the rest.
class Figure {
public:
    /// An empty figure.
    /// @param options Size and theme.
    explicit Figure(FigureOptions options = {});
    ~Figure();
    Figure(Figure&&) noexcept;
    Figure& operator=(Figure&&) noexcept;

    /// The panel at a place in a grid of equal panels; made on the first
    /// call. All panels of a figure use the same grid.
    /// @param rows    Rows of the grid.
    /// @param columns Columns of the grid.
    /// @param index   Place, row by row from the top left, from 0.
    /// @return The panel.
    Axes& subplot(int rows, int columns, int index);
    /// Make all panels of a grid.
    /// @param rows    Rows, >= 1.
    /// @param columns Columns, >= 1.
    /// @param options Shared axes.
    /// @return The panels.
    AxesGrid subplots(int rows, int columns, const GridOptions& options = {});
    /// Add one legend for all panels below them.
    /// @param options Columns and entries.
    void legend(const FigureLegendOptions& options = {});

    /// Lay the figure out as a display list, which every output format
    /// draws.
    /// @return The sheet, or `figure.invalid`, `text.invalid` or
    ///         `font.missing_glyph`.
    [[nodiscard]] Expected<Sheet> to_sheet() const;
    /// The figure as an SVG document.
    /// @param options `svg_text` applies.
    /// @return The document, or to_sheet()'s errors.
    [[nodiscard]] Expected<std::string> to_svg(
        const SaveOptions& options = {}) const;
    /// The figure as a PDF file.
    /// @param options `pdf` applies.
    /// @return The file bytes, or write_pdf()'s and to_sheet()'s errors.
    [[nodiscard]] Expected<std::string> to_pdf(
        const SaveOptions& options = {}) const;
    /// The figure as pixels, for example for a texture.
    /// @param options `dpi` applies.
    /// @return The image, `image.invalid`, or to_sheet()'s errors.
    [[nodiscard]] Expected<Image> render(
        const SaveOptions& options = {}) const;
    /// Write a file; its ending chooses the format: .svg, .pdf or
    /// .png.
    /// @param path    The file; replaced when it exists.
    /// @param options Resolution and text.
    /// @return Success, `format.unsupported` for another ending,
    ///         `io.failed`, or the errors of the format.
    [[nodiscard]] Expected<void> save(const std::filesystem::path& path,
                                      const SaveOptions& options = {}) const;
    /// Write a PNG file to the temporary folder and open it in the
    /// system's image viewer (Windows, Linux). For scripts and small
    /// tools; the call does not wait for the viewer.
    /// @param options `dpi` applies.
    /// @return Success, `io.failed`, or render()'s errors.
    [[nodiscard]] Expected<void> show(const SaveOptions& options = {}) const;

private:
    friend struct FigureLayout;
    struct Data;
    std::unique_ptr<Data> data_;
};

}  // namespace cplotplot
