#pragma once
/// @file
/// Layout of round panels. Not installed.

#include <cplotplot/expected.hpp>
#include <cplotplot/sheet.hpp>

#include "drawing.hpp"
#include "figure_data.hpp"
#include "mesh.hpp"
#include "ticks.hpp"

#include <optional>
#include <string>
#include <vector>

namespace cplotplot::detail {

/// A round panel on its way to the page: measure() and place() in turn
/// until the size is found, then draw().
class PolarLayout {
public:
    /// @param plot    The panel; must outlive this object.
    /// @param drawing Where it is drawn; likewise.
    PolarLayout(const PolarPlot& plot, Drawing& drawing);

    /// Check what is special to a round panel, and work out its cells.
    /// @return Success, or a message without the name of the panel.
    [[nodiscard]] Expected<void> check();
    /// Choose rings and labels for the size set by place().
    void make_ticks();
    /// Room outside the square around the circle [mm].
    [[nodiscard]] Margins measure();
    /// Put the largest circle in the middle of a rectangle.
    /// @param cell The rectangle [mm].
    /// @return False when it is too small.
    [[nodiscard]] bool place(const Rect& cell);
    void draw();

    /// Colours of the series.
    [[nodiscard]] const std::vector<Color>& colors() const { return colors_; }

    /// Columns of a legend beside the panel, if not set by the user.
    int legend_columns{1};
    /// The legend with its columns for the present size.
    [[nodiscard]] LegendBox legend_box() const;
    /// Where a legend beside or below the panel stands [mm].
    [[nodiscard]] Rect outside_legend(const LegendBox& box) const;
    /// Diameter of the outer circle [mm].
    [[nodiscard]] double size() const { return 2.0 * radius_; }

private:
    /// A label at the outer circle.
    struct AngleLabel {
        double angle{0.0};  ///< On the page [rad].
        std::string text;
    };

    [[nodiscard]] Point direction(double degrees) const;
    [[nodiscard]] double fraction(double r) const;
    [[nodiscard]] Point spot(double theta, double r) const;
    [[nodiscard]] Rect label_box(const AngleLabel& l) const;
    [[nodiscard]] Rect number_box(std::size_t ring, Point way) const;
    [[nodiscard]] std::vector<Rect> number_boxes(Point way) const;
    [[nodiscard]] bool fits(Point way) const;
    [[nodiscard]] bool numbers_fit() const;
    [[nodiscard]] double covered(const std::vector<Rect>& boxes) const;
    [[nodiscard]] std::vector<Point> number_ways() const;
    [[nodiscard]] Point number_way() const;
    void ring_ticks(int intervals);
    void angle_ticks();
    [[nodiscard]] Expected<void> make_cells();
    void draw_cells();
    void draw_numbers();
    void draw_series(const Series& s, Color color);

    const PolarPlot& plot_;
    Drawing& drawing_;
    const Theme& theme_;
    std::vector<Color> colors_;
    std::vector<ColorMapper> mappers_;  ///< One per image.
    std::vector<CellGrid> cells_;       ///< Likewise.
    double low_{0.0}, high_{1.0};    ///< Of the data.
    double inner_{0.0}, edge_{1.0};  ///< At the centre, at the circle.
    Ticks rings_;
    std::vector<double> spokes_;      ///< [degrees]
    std::vector<AngleLabel> labels_;
    Rect cell_;
    Point centre_;
    double radius_{0.0};
    Margins margins_;
    double legend_gap_{0.0};
};

}  // namespace cplotplot::detail
