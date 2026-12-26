#pragma once
/// @file
/// Private: images whose cells differ in width and height, or are slanted.
/// Not installed.
///
/// Such an image is stored as pixels like any other, so that no gaps show
/// between its cells and the file stays small however many there are:
/// - Where all edges along an axis lie on a common raster of at most
///   kMaxRasterCells steps (even cells are the simplest case), the pixels
///   are these steps and every edge is exact.
/// - Else the pixels are kFinePixelMm wide, or 1 / kMaxFinePixels of the
///   image when it is longer than that. A pixel on an edge gets the average
///   of the cells it covers, so the edge keeps its place, and cells narrower
///   than a pixel are not lost.
/// - Slanted cells and those of a round panel use the fine pixels in both
///   directions; each takes the colour of the cell at its middle.

#include <cplotplot/colormap.hpp>
#include <cplotplot/sheet.hpp>

#include "color_mapper.hpp"
#include "figure_data.hpp"

#include <optional>
#include <vector>

namespace cplotplot::detail {

inline constexpr double kFinePixelMm = 0.04;    ///< About 600 dpi.
inline constexpr int kMaxFinePixels = 4096;     ///< Per side.
inline constexpr int kMaxRasterCells = 2048;    ///< Per side.
/// Largest shift of an edge that counts as exact [mm].
inline constexpr double kExactMm = 5e-4;

/// The outlines of the cells. Coordinates are values, or their base-10
/// logarithms on a logarithmic axis.
struct CellGrid {
    /// Edges of the columns, one more than there are; for slanted cells the
    /// corners row by row, one row and one column more than the cells have.
    std::vector<double> x;
    std::vector<double> y;  ///< Edges of the rows, or the corners.
    double left{0.0}, right{0.0};  ///< Smallest and largest x (a value).
    double bottom{0.0}, top{0.0};  ///< Smallest and largest y.
};

/// Work out the outlines of the cells.
/// @param image An image with x and y; its values are not looked at.
/// @param x     Scale of the x axis.
/// @param y     Scale of the y axis.
/// @return The outlines, or `figure.invalid`.
[[nodiscard]] Expected<CellGrid> make_mesh(const ImagePlot& image, Scale x,
                                       Scale y);

/// Draw the cells inside a panel.
/// @param image  The image.
/// @param mesh   Its outlines, with coordinates as fractions of the
///               panel's width and height.
/// @param mapper Values to colours.
/// @param panel  The panel [mm].
/// @return The pixels at their place, or none when no cell is visible.
[[nodiscard]] std::optional<ImageItem> draw_mesh(const ImagePlot& image,
                                                 const CellGrid& mesh,
                                                 const ColorMapper& mapper,
                                                 const Rect& panel);

/// Where the cells of a round panel go on the page.
struct Dial {
    Point centre;              ///< [mm]
    double radius{0.0};        ///< Of the outer circle [mm].
    double inner{0.0};         ///< Value at the centre.
    double edge{1.0};          ///< Value at the outer circle.
    double zero{0.0};          ///< Page angle of the angle 0 [rad].
    bool clockwise{false};     ///< Which way angles grow.
};

/// Work out the edges of the cells of a round panel.
/// @param image An image with radii as x and angles as y.
/// @return The edges, or `figure.invalid`.
[[nodiscard]] Expected<CellGrid> make_polar_mesh(const ImagePlot& image);

/// Draw the cells of a round panel.
/// @param image  The image.
/// @param mesh   Its edges.
/// @param mapper Values to colours.
/// @param dial   The panel.
/// @return The pixels at their place.
[[nodiscard]] ImageItem draw_polar_mesh(const ImagePlot& image,
                                        const CellGrid& mesh,
                                        const ColorMapper& mapper,
                                        const Dial& dial);

}  // namespace cplotplot::detail
