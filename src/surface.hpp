#pragma once
/// @file
/// Private: 3D views, and the cells of surfaces in the order in which they
/// are painted. Not installed.
///
/// Everything is in "box coordinates": the box of a 3D panel has its middle
/// at 0 and its longest side is 1.

#include <cplotplot/sheet.hpp>

#include "figure_data.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace cplotplot::detail {

/// A point or direction in space.
struct Vec3 {
    double x{0.0}, y{0.0}, z{0.0};

    /// One coordinate. @param axis 0, 1 or 2. @return It.
    [[nodiscard]] double operator[](std::size_t axis) const {
        return axis == 0 ? x : axis == 1 ? y : z;
    }
    [[nodiscard]] double& operator[](std::size_t axis) {
        return axis == 0 ? x : axis == 1 ? y : z;
    }
};

/// Projects the box onto the page.
class Camera {
public:
    /// @param view  Direction and projection; the elevation is between -90
    ///              and 90.
    /// @param sides Lengths of the box's sides.
    Camera(const View& view, Vec3 sides);

    /// Where a point appears, with the middle of the box at (0, 0). In the
    /// plane through the middle, 1 is as long as the longest side.
    [[nodiscard]] Point on_page(Vec3 p) const;
    /// Whether a side of the box shows its inner face, as the walls behind
    /// the data do.
    /// @param axis  0, 1 or 2.
    /// @param upper The side with the larger coordinate.
    [[nodiscard]] bool behind(std::size_t axis, bool upper) const;
    /// Grows with the distance from the viewer.
    [[nodiscard]] double depth(Vec3 p) const;
    /// The same for the distance measured along the floor.
    [[nodiscard]] double floor_depth(Vec3 p) const;
    /// The viewer's coordinate on an axis, infinite without perspective.
    [[nodiscard]] double eye(std::size_t axis) const;

private:
    bool far_{false};  ///< No perspective.
    Vec3 half_;        ///< Half the sides.
    Vec3 to_eye_, right_, up_;
    double distance_{1.0};
};

/// A cell of a surface: a flat piece of one colour.
struct Patch {
    /// Four corners, up to six more where the limits cut it.
    std::array<Vec3, 10> corners{};
    std::size_t count{0};
    double value{0.0};       ///< Mean of its corners, for the colour.
    std::size_t surface{0};  ///< Which one it belongs to.
};

/// A surface in box coordinates.
struct Mesh {
    std::size_t rows{0}, columns{0};
    std::vector<Vec3> points;    ///< Row by row; not finite: a hole.
    std::vector<double> values;  ///< For the colours; likewise.
    bool grid{false};            ///< x per column, y per row.
    double turn{0.0};  ///< Above 0: values repeat after this (phase).
};

/// The cells of surfaces, from the back to the front.
///
/// A cell with one missing corner is a triangle, with more it is left out.
/// The order is exact for one surface over a rectangular grid. One with a
/// single height over each point is ordered by the distance along the
/// floor, all others by the distance in space.
/// @param meshes The surfaces.
/// @param camera The view.
/// @param half   Half the sides of the box; cells are cut there.
/// @return The cells.
[[nodiscard]] std::vector<Patch> patches(std::span<const Mesh> meshes,
                                         const Camera& camera, Vec3 half);

/// The rows or columns to draw: all, or every second, third and so on, and
/// always the last.
/// @param count How many there are, >= 2.
/// @param most  Most cells between them, >= 1.
/// @return Their numbers.
[[nodiscard]] std::vector<std::size_t> thinned(std::size_t count,
                                               std::size_t most);

}  // namespace cplotplot::detail
