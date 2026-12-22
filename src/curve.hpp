#pragma once
/// @file
/// Lines on their way to the page: leave out points that cannot be seen and
/// cut away what lies outside. Not installed.

#include <cplotplot/sheet.hpp>

#include <vector>

namespace cplotplot::detail {

/// Drop points as long as the line moves by at most @p tolerance.
/// @param points    The line [mm].
/// @param tolerance Largest shift [mm], > 0.
/// @return A subset of the points in order, first and last included.
[[nodiscard]] std::vector<Point> simplify(const std::vector<Point>& points,
                                          double tolerance);

/// Of neighbouring points that share a stretch of x, keep the first, the
/// lowest, the highest and the last. This is what makes noise with many
/// points per pixel small.
/// @param points The line.
/// @param width  Width of a stretch, in the unit of the points.
/// @return A subset of the points in order.
[[nodiscard]] std::vector<Point> thin_columns(const std::vector<Point>& points,
                                              double width);

/// A piece of a line inside a rectangle.
struct Piece {
    std::vector<Point> points;
    double before{0.0};  ///< Length of the line up to this piece [mm].
};

/// Cut a line to a rectangle.
/// @param points The line [mm].
/// @param area   The rectangle.
/// @return The pieces inside, in order.
[[nodiscard]] std::vector<Piece> cut(const std::vector<Point>& points,
                                     const Rect& area);

/// Cut a line to a circle.
/// @param points The line [mm].
/// @param centre Centre of the circle.
/// @param radius Its radius [mm].
/// @return The pieces inside, in order.
[[nodiscard]] std::vector<Piece> cut_circle(const std::vector<Point>& points,
                                            Point centre, double radius);

/// Length of a segment inside a rectangle.
/// @param a    Start [mm].
/// @param b    End [mm].
/// @param area The rectangle.
/// @return The length [mm].
[[nodiscard]] double length_inside(Point a, Point b, const Rect& area);

}  // namespace cplotplot::detail
