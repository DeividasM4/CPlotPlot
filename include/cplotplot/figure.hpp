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

#include <cplotplot/colormap.hpp>
#include <cplotplot/expected.hpp>
#include <cplotplot/histogram.hpp>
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
#include <utility>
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
    /// Only the outline of the markers; what lies below shows inside.
    /// Marker::Plus and Marker::Cross have no inside and stay the same.
    bool hollow{false};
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
    bool hollow{false};   ///< Only the outline; see PlotOptions::hollow.
};

/// Which row of an image is the first one of the data.
enum class Origin : std::uint8_t {
    Upper,  ///< The top row, as in matrices and pictures. y runs down.
    Lower,  ///< The bottom row, as in measured x-y data. y runs up.
};

/// Where the outer edges of an image go, in axis units. left > right or
/// bottom > top turns the axis round.
struct Extent {
    double left{0.0};    ///< x at the left edge.
    double right{1.0};   ///< x at the right edge.
    double bottom{0.0};  ///< y at the lower edge.
    double top{1.0};     ///< y at the upper edge.
};

/// Options of Axes::imshow().
struct ImageOptions {
    std::optional<Colormap> cmap{};  ///< Default: the theme's.
    ColorScale scale{};              ///< Limits and scaling of the colours.
    /// Default: every pixel is one unit wide and high, and the centre of
    /// the first one is at (0, 0).
    std::optional<Extent> extent{};
    Origin origin{Origin::Upper};  ///< Where the first row goes.
    double opacity{1.0};           ///< 0 to 1.
};

/// Options of Axes::pcolormesh() and PolarAxes::pcolormesh().
struct MeshOptions {
    std::optional<Colormap> cmap{};  ///< Default: the theme's.
    ColorScale scale{};              ///< Limits and scaling of the colours.
    double opacity{1.0};             ///< 0 to 1.
};

/// Options of Axes::colorbar().
struct ColorbarOptions {
    std::string label{};  ///< What the values are, with their unit.
    /// Values with a tick; default: chosen automatically. Those outside the
    /// limits are not drawn.
    std::optional<std::vector<double>> ticks{};
    /// Texts of the ticks, as many as ticks; empty: the numbers.
    std::vector<std::string> tick_labels{};
};

/// Options of Axes::bar() and barh().
struct BarOptions {
    std::string label{};           ///< Name in the legend; empty: not listed.
    std::optional<Color> color{};  ///< Default: the next of the theme.
    /// Share of the space from one position to the next that the bars there
    /// fill together, above 0 up to 1. With several series the largest
    /// counts.
    double width{0.8};
    /// Put the bars on those of the series before instead of beside them;
    /// negative values go below zero, on the negative ones.
    bool stacked{false};
    double opacity{1.0};  ///< 0 to 1.
};

/// How a histogram is drawn.
enum class HistStyle : std::uint8_t {
    Filled,  ///< Bars that touch but for a thin gap.
    Step,    ///< Only the outline, for several on top of each other.
};

/// Options of Axes::hist().
struct HistOptions {
    std::string label{};           ///< Name in the legend; empty: not listed.
    std::optional<Color> color{};  ///< Default: the next of the theme.
    /// The bins. Histograms of a panel without a range or edges of their
    /// own share the range of all their values, and the automatic number.
    Bins bins{};
    /// Scale the bars so that their area is 1; else they show counts.
    bool density{false};
    HistStyle style{HistStyle::Filled};  ///< Bars or outline.
    /// 0 to 1. Default: 1, or 0.6 with several filled ones in the panel.
    std::optional<double> opacity{};
};

/// Options of Axes::axvline() and axhline().
struct LineOptions {
    std::string label{};           ///< Name in the legend; empty: not listed.
    std::optional<Color> color{};  ///< Default: the theme's muted colour.
    std::optional<double> line_width_pt{};  ///< Default: the theme's.
    Dash dash{};                            ///< Solid by default.
    double opacity{1.0};                    ///< 0 to 1.
    /// Written beside the upper or right end of the line, inside the axes.
    /// Texts of lines close to each other go to the other side of their
    /// line or up to two rows down (axhline(): to the left), clear of data
    /// if they can. One that finds no place is left out; the first calls
    /// choose first.
    std::string text{};
};

/// Options of Axes::axvspan() and axhspan().
struct SpanOptions {
    std::string label{};           ///< Name in the legend; empty: not listed.
    std::optional<Color> color{};  ///< Default: the theme's muted colour.
    double opacity{0.2};           ///< 0 to 1.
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
    bool patch{false};  ///< A filled rectangle instead of line and marker.
    bool hollow{false};  ///< Only the outline of the marker.
};

/// Where a legend goes inside the axes.
enum class Loc : std::uint8_t {
    /// A place that covers no data, at the sides if there is one; else the
    /// one of nine places that hides least, above all no peak of a line.
    Best,
    UpperRight, UpperLeft, LowerLeft, LowerRight, CenterRight, CenterLeft,
    UpperCenter, LowerCenter, Center,
    OutsideRight,  ///< Beside the axes, which get narrower for it.
    OutsideBelow,  ///< Below the axes, which get lower for it.
};

/// Options of Axes::legend().
struct LegendOptions {
    Loc loc{Loc::Best};  ///< Place inside the axes.
    /// Number of columns, filled top to bottom. 0: below the axes as many as
    /// fit; else one, and more when the legend would be too high. A legend
    /// that fits in no way is an error (`figure.invalid`), never cut.
    int columns{0};
    double marker_scale{1.0};  ///< Marker size relative to the plot.
    /// Entries written by hand; empty: every series with a label.
    std::vector<LegendEntry> entries{};
    std::string title{};  ///< A line above the entries.
};

/// Options of Figure::legend(), the legend below all panels.
struct FigureLegendOptions {
    int columns{0};            ///< 0: as many as fit in the width.
    double marker_scale{1.0};  ///< Marker size relative to the plot.
    /// Entries written by hand; empty: every series with a label. A label
    /// with the same look in several panels is listed once.
    std::vector<LegendEntry> entries{};
    std::string title{};  ///< A line above the entries.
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

    /// Show values as an image, one coloured rectangle per value. A value
    /// that is not finite is transparent. The panel then has no grid and
    /// equal scaling on both axes, unless grid() or set_aspect() say
    /// otherwise, and its limits end at the image. Images lie below lines
    /// and points.
    /// @param values  The values, row by row; rows times columns of them.
    /// @param rows    Number of rows, >= 1.
    /// @param columns Number of columns, >= 1.
    /// @param options Colours and place.
    void imshow(std::span<const double> values, int rows, int columns,
                const ImageOptions& options = {});
    /// Show values as an image whose columns and rows have different widths
    /// and heights, also on logarithmic axes. A value that is not finite is
    /// transparent. The panel then has no grid, and its limits end at the
    /// cells; its scaling stays free unless set_aspect() says otherwise.
    /// The first row belongs to the first y, and y runs up.
    ///
    /// The cells are stored as an image, without gaps between them. Edges
    /// that lie on a common raster, such as even ones, are exact; others are
    /// drawn with pixels of 0.04 mm (or 1/4096 of a side longer than 164 mm)
    /// that mix the colours at an edge by area.
    /// @param x       Centres of the columns, or their edges, one more;
    ///                rising or falling. Edges are taken halfway between
    ///                centres, as seen on the axis; a single centre gets a
    ///                width of 1, or of a decade.
    /// @param y       Centres of the rows, or edges if @p x has edges.
    /// @param values  The values, row by row: one per column in each row.
    /// @param options Colours.
    void pcolormesh(std::span<const double> x, std::span<const double> y,
                    std::span<const double> values,
                    const MeshOptions& options = {});
    /// Show values at points in rows and columns with any x and y, such as a
    /// slanted or curved grid. Each value fills the cell around its point;
    /// the corners lie in the middle of four points. Where cells overlap,
    /// the later one is seen. The cells are drawn with the pixels described
    /// above; one takes the colour of the cell at its middle.
    /// @param x       Row by row; rows times columns of them, all finite.
    /// @param y       As many as @p x.
    /// @param values  As many as @p x.
    /// @param rows    Number of rows, >= 2.
    /// @param columns Number of columns, >= 2.
    /// @param options Colours.
    void pcolormesh(std::span<const double> x, std::span<const double> y,
                    std::span<const double> values, int rows, int columns,
                    const MeshOptions& options = {});
    /// Add a colour bar at the right of the panel, for its last image.
    /// @param options Label and ticks.
    void colorbar(const ColorbarOptions& options = {});

    /// Draw upright bars from zero, one for each name. Bars of further
    /// calls stand beside the first ones, or on them with `stacked`; they
    /// need the same names. Bars lie below lines and points. The limits
    /// end at zero when no value lies on its other side. A value that is
    /// not finite has no bar.
    /// @param names   Texts below the bars; the first is at x = 0, the next
    ///                at 1, and so on.
    /// @param values  Where the bars end, as many as @p names.
    /// @param options Look and label.
    void bar(const std::vector<std::string>& names,
             std::span<const double> values, const BarOptions& options = {});
    /// Draw upright bars at numbers on the x axis.
    /// @param x       Middle of the bars at each position; the same for
    ///                all calls in a panel.
    /// @param values  Where the bars end, as many as @p x.
    /// @param options Look and label.
    void bar(std::span<const double> x, std::span<const double> values,
             const BarOptions& options = {});
    /// Draw bars from left to right, the first name at the top; see bar().
    /// @param names   Texts beside the bars; the first is at y = 0.
    /// @param values  Where the bars end, as many as @p names.
    /// @param options Look and label.
    void barh(const std::vector<std::string>& names,
              std::span<const double> values, const BarOptions& options = {});
    /// Draw bars from left to right at numbers on the y axis, which runs up
    /// as usual.
    /// @param y       Middle of the bars at each position.
    /// @param values  Where the bars end, as many as @p y.
    /// @param options Look and label.
    void barh(std::span<const double> y, std::span<const double> values,
              const BarOptions& options = {});
    /// Count values in bins and draw the counts; see histogram(), which
    /// returns the numbers.
    /// @param values  The values; those that are not finite are left out.
    /// @param options Bins, look and label.
    void hist(std::span<const double> values,
              const HistOptions& options = {});
    /// Draw a line from the bottom to the top of the panel.
    /// @param x       Its place, finite. The limits include it.
    /// @param options Look, label and text.
    void axvline(double x, const LineOptions& options = {});
    /// Draw a line from the left to the right of the panel.
    /// @param y       Its place, finite. The limits include it.
    /// @param options Look, label and text.
    void axhline(double y, const LineOptions& options = {});
    /// Shade the panel between two x values. Bands lie above images and
    /// below the grid, bars, lines and points, in the order of the calls.
    /// @param first   One end; an infinite one is open: the band goes on to
    ///                the edge of the panel. So does one that is not above
    ///                zero on a log axis.
    /// @param last    The other end, in any order. The limits include a
    ///                band with two ends and ignore one with an open end.
    ///                Without a width nothing is drawn.
    /// @param options Look and label.
    void axvspan(double first, double last, const SpanOptions& options = {});
    /// Shade the panel between two y values; see axvspan().
    /// @param first   One end.
    /// @param last    The other end.
    /// @param options Look and label.
    void axhspan(double first, double last, const SpanOptions& options = {});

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
    /// Place the ticks of the x axis yourself. Texts that would touch are
    /// turned by 45 or 90 degrees; those without room even then are left
    /// out.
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
    /// Free or equal scaling of both axes. Default: equal with an image,
    /// else free.
    /// @param aspect The choice.
    void set_aspect(Aspect aspect);
    /// Show or hide the grid. Default: hidden with an image, else shown.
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

/// Where the angle 0 points on the page.
enum class ThetaZero : std::uint8_t {
    East,   ///< To the right.
    North,  ///< Up.
    West,   ///< To the left.
    South,  ///< Down.
};

/// Which way angles grow.
enum class ThetaDirection : std::uint8_t {
    CounterClockwise,  ///< As in mathematics.
    Clockwise,         ///< As on a compass.
};

struct PolarPlot;

/// A round panel for values over an angle. Made by Figure::polar(); the
/// reference stays valid as long as the figure, also when the figure is
/// moved. Angles of data are in radians, those of ticks in degrees.
class PolarAxes {
public:
    PolarAxes(const PolarAxes&) = delete;
    PolarAxes& operator=(const PolarAxes&) = delete;
    ~PolarAxes();

    /// Draw a line through points, straight from one to the next. A point
    /// that is not finite breaks it; radii below the centre's value are
    /// drawn at the centre.
    /// @param theta   Angles [rad].
    /// @param r       Radii, as many as @p theta.
    /// @param options Look and label.
    void plot(std::span<const double> theta, std::span<const double> r,
              const PlotOptions& options = {});
    /// Draw single points. One that is not finite or outside the limits is
    /// left out.
    /// @param theta   Angles [rad].
    /// @param r       Radii, as many as @p theta.
    /// @param options Look and label.
    void scatter(std::span<const double> theta, std::span<const double> r,
                 const ScatterOptions& options = {});
    /// Show values over angle and radius as coloured cells, like
    /// Axes::pcolormesh(). A value that is not finite is transparent. The
    /// panel then has no rings and lines, and its limits end at the cells,
    /// or at 0 in the centre. Where cells overlap after a full turn, the
    /// first one is seen. The cells are stored as one image with pixels of
    /// 0.04 mm (or 1/4096 of a circle wider than 164 mm); each takes the
    /// colour of the cell at its middle.
    /// @param theta   Centres of the cells [rad], or their edges, one more;
    ///                rising or falling.
    /// @param r       Centres of the cells, or edges if @p theta has edges;
    ///                rising or falling.
    /// @param values  The values, angle by angle: one per radius for each.
    /// @param options Colours.
    void pcolormesh(std::span<const double> theta, std::span<const double> r,
                    std::span<const double> values,
                    const MeshOptions& options = {});

    /// Set the limits of the radius. Default: from 0, or a round value
    /// below the data when some are negative, to a round value above them.
    /// @param centre Value at the centre.
    /// @param edge   Value at the outer circle.
    void set_rlim(double centre, double edge);
    /// Place the rings yourself.
    /// @param values Their radii; those outside the limits are not drawn.
    /// @param labels Their texts, as many as values; empty: the numbers.
    void set_rticks(std::vector<double> values,
                    std::vector<std::string> labels = {});
    /// Where the numbers of the rings stand. Default: between two angles
    /// with a label, where they cover least data.
    /// @param angle The angle [degrees].
    void set_rlabel_position_deg(double angle);
    /// Draw the numbers of the rings over the data or behind them.
    /// @param above Default: true.
    void set_rlabels_above(bool above);
    /// Place the lines from the centre and their labels yourself. Default:
    /// every 45 degrees.
    /// @param angles The angles [degrees].
    /// @param labels Their texts, as many as angles; empty: the numbers.
    void set_thetaticks_deg(std::vector<double> angles,
                            std::vector<std::string> labels = {});
    /// Where the angle 0 points. @param zero The side; default: East.
    void set_theta_zero(ThetaZero zero);
    /// Which way angles grow. @param direction Default: CounterClockwise.
    void set_theta_direction(ThetaDirection direction);
    /// Title above the panel. @param text One line of text.
    void set_title(std::string text);
    /// Show or hide the rings and lines.
    /// @param visible Default: true without cells of pcolormesh().
    void grid(bool visible);
    /// Add a legend; Loc::Best is below the panel.
    /// @param options Place, columns, entries.
    void legend(const LegendOptions& options = {});

private:
    friend class Figure;
    friend struct FigureLayout;
    PolarAxes();
    std::unique_ptr<PolarPlot> plot_;
};

/// How a 3D panel is seen.
enum class Projection : std::uint8_t {
    Perspective,   ///< From a distance of about five times the box.
    Orthographic,  ///< From far away: parallel edges stay parallel.
};

/// The direction from which a 3D panel is seen.
struct View {
    double elevation_deg{30.0};  ///< Above the x-y plane, -90 to 90.
    /// Turn around the z axis: 0 looks from +x, 90 from +y.
    double azimuth_deg{-60.0};
    Projection projection{Projection::Perspective};  ///< With depth or not.
};

/// For SurfaceOptions::max_cells: draw every cell of the data, however many.
/// Vector files grow with it, by roughly 130 bytes per cell in SVG.
inline constexpr int kAllCells = 2147483647;

/// Options of Axes3D::plot_surface().
struct SurfaceOptions {
    std::optional<Colormap> cmap{};  ///< Default: the theme's.
    ColorScale scale{};              ///< Limits and scaling of the colours.
    /// Values that set the colours, as many as z; empty: z itself. Where
    /// one is not finite, the surface has a hole.
    std::vector<double> color_values{};
    /// Lines along the edges of the drawn cells. Default: none.
    std::optional<Color> line_color{};
    double line_width_pt{0.4};  ///< Width of these lines.
    /// Most cells drawn in each direction. Larger data are thinned: every
    /// second, third or further row and column is used. Limits of axes and
    /// colours come from all data. kAllCells turns this off.
    int max_cells{120};
};

struct SpacePlot;

/// A 3D panel. Made by Figure::axes3d(); the reference stays valid as long
/// as the figure, also when the figure is moved. Its box is drawn as large
/// as fits with all labels.
class Axes3D {
public:
    Axes3D(const Axes3D&) = delete;
    Axes3D& operator=(const Axes3D&) = delete;
    ~Axes3D();

    /// Draw a surface over a rectangular grid. Colours show the value, one
    /// for each cell between four points, without light or shadow. Where a
    /// value is not finite, the surface has a hole. Surfaces that cut
    /// through each other can be drawn in the wrong order.
    /// @param x       One value per column, rising or falling.
    /// @param y       One value per row, rising or falling.
    /// @param z       Heights, row by row; as many as x times y.
    /// @param options Colours, lines and number of cells.
    void plot_surface(std::span<const double> x, std::span<const double> y,
                      std::span<const double> z,
                      const SurfaceOptions& options = {});
    /// Draw a surface through points in rows and columns with any x and y,
    /// for example rings and spokes.
    /// @param x       Row by row; rows times columns of them.
    /// @param y       As many as @p x.
    /// @param z       As many as @p x.
    /// @param rows    Number of rows, >= 2.
    /// @param columns Number of columns, >= 2.
    /// @param options Colours, lines and number of cells.
    void plot_surface(std::span<const double> x, std::span<const double> y,
                      std::span<const double> z, int rows, int columns,
                      const SurfaceOptions& options = {});
    /// Add a colour bar at the right, for the last surface.
    /// @param options Label and ticks.
    void colorbar(const ColorbarOptions& options = {});

    /// Set the direction from which the box is seen. An axis that points at
    /// the viewer has no numbers.
    /// @param view Angles and projection.
    void view_init(const View& view);
    /// Set the shape of the box. Default: 1 : 1 : 0.55.
    /// @param x Length of the x side, > 0; only the ratios count.
    /// @param y Length of the y side, > 0.
    /// @param z Height, > 0.
    void set_box_aspect(double x, double y, double z);
    /// Set the limits of the x axis; first > last turns it round. Surfaces
    /// are cut at the limits.
    /// @param first Value at one end.
    /// @param last  Value at the other end.
    void set_xlim(double first, double last);
    /// Set the limits of the y axis; see set_xlim().
    /// @param first Value at one end.
    /// @param last  Value at the other end.
    void set_ylim(double first, double last);
    /// Set the limits of the z axis; see set_xlim().
    /// @param first Value at the bottom.
    /// @param last  Value at the top.
    void set_zlim(double first, double last);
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
    /// Place the ticks of the z axis yourself; see set_xticks().
    /// @param values Where.
    /// @param labels Their texts, or empty.
    void set_zticks(std::vector<double> values,
                    std::vector<std::string> labels = {});
    /// Label of the x axis. @param text One line of text.
    void set_xlabel(std::string text);
    /// Label of the y axis. @param text One line of text.
    void set_ylabel(std::string text);
    /// Label of the z axis, written along it. @param text One line of text.
    void set_zlabel(std::string text);
    /// Title above the panel. @param text One line of text.
    void set_title(std::string text);
    /// Show or hide the grid on the walls. @param visible Default: true.
    void grid(bool visible);

private:
    friend class Figure;
    friend struct FigureLayout;
    Axes3D();
    std::unique_ptr<SpacePlot> plot_;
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

/// Options of Figure::subplots() and Figure::gridspec().
struct GridOptions {
    /// One set of x limits for all panels; numbers only below the lowest.
    bool share_x{false};
    /// One set of y limits for all panels; numbers only at the left.
    bool share_y{false};
    /// Widths of the columns relative to each other, one per column; empty:
    /// all equal. They apply to the plotting areas, without labels.
    std::vector<double> width_ratios{};
    /// Heights of the rows relative to each other, from the top.
    std::vector<double> height_ratios{};
};

/// A place in the grid of a figure: one cell, or several side by side.
struct Cell {
    int row{0};          ///< First row, 0 at the top.
    int column{0};       ///< First column, 0 at the left.
    int row_span{1};     ///< Rows covered.
    int column_span{1};  ///< Columns covered.

    /// Memberwise equality.
    friend bool operator==(const Cell&, const Cell&) = default;
};

/// Options of Figure::subplot() for a cell.
///
/// Panels that share an axis have one set of limits and ticks on it, and
/// numbers only on the lowest or leftmost of them. A panel above or below
/// an equally scaled one, such as an image, with which it shares x is
/// exactly as wide as that one; likewise beside it with y.
struct SubplotOptions {
    Axes* share_x{nullptr};  ///< A panel of the same figure.
    Axes* share_y{nullptr};  ///< A panel of the same figure.
};

/// A result to read off: a small name above a large value.
struct Readout {
    std::string name{};   ///< Such as "Central diameter".
    std::string value{};  ///< Such as "83.5 µm".
};

/// Options of a figure.
struct FigureOptions {
    double width_mm{150.0};        ///< Page width.
    double height_mm{90.0};        ///< Page height, without a note.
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
    /// Set the grid for panels of different sizes; subplot() and readout()
    /// then fill its cells. A cell may stay empty.
    /// @param rows    Rows, >= 1.
    /// @param columns Columns, >= 1.
    /// @param options Size ratios; share_x and share_y apply to all panels.
    void gridspec(int rows, int columns, const GridOptions& options = {});
    /// The panel in one or more cells of the grid set by gridspec(); made
    /// on the first call.
    /// @param cell    The place.
    /// @param options Panels to share axes with.
    /// @return The panel.
    Axes& subplot(const Cell& cell, const SubplotOptions& options = {});
    /// The polar panel at a place in a grid of equal panels; made on the
    /// first call. Polar and other panels share the grid of the figure.
    /// @param rows    Rows of the grid.
    /// @param columns Columns of the grid.
    /// @param index   Place, row by row from the top left, from 0.
    /// @return The panel.
    PolarAxes& polar(int rows, int columns, int index);
    /// The polar panel in cells of the grid set by gridspec(); made on the
    /// first call.
    /// @param cell The place.
    /// @return The panel.
    PolarAxes& polar(const Cell& cell);
    /// The 3D panel at a place in a grid of equal panels; made on the first
    /// call. All kinds of panels share the grid of the figure.
    /// @param rows    Rows of the grid.
    /// @param columns Columns of the grid.
    /// @param index   Place, row by row from the top left, from 0.
    /// @return The panel.
    Axes3D& axes3d(int rows, int columns, int index);
    /// The 3D panel in cells of the grid set by gridspec(); made on the
    /// first call.
    /// @param cell The place.
    /// @return The panel.
    Axes3D& axes3d(const Cell& cell);
    /// Write results into a free cell of the grid.
    /// @param cell   The place.
    /// @param values Names and values, from the top.
    void readout(const Cell& cell, std::vector<Readout> values);
    /// Make all panels of a grid.
    /// @param rows    Rows, >= 1.
    /// @param columns Columns, >= 1.
    /// @param options Shared axes.
    /// @return The panels.
    AxesGrid subplots(int rows, int columns, const GridOptions& options = {});
    /// Add one legend for all panels below them.
    /// @param options Columns and entries.
    void legend(const FigureLegendOptions& options = {});
    /// Title above all panels, which get lower for it; panels keep their own
    /// titles.
    /// @param text The title. It is broken into lines where it is wider than
    ///             the page and at every '\n'. Blank: none.
    void suptitle(std::string text);
    /// Small text below everything else, also below the legend. The figure
    /// keeps its size and place, and the page gets higher by the room of the
    /// note: to_sheet() and render() tell the new height.
    /// @param text The note, broken into lines like suptitle(). Blank: none.
    void note(std::string text);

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
    Cell place(int rows, int columns, int index);
    std::unique_ptr<Data> data_;
};

}  // namespace cplotplot
