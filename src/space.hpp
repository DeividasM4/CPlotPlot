#pragma once
/// @file
/// Private: layout of 3D panels. Not installed.

#include <cplotplot/expected.hpp>
#include <cplotplot/sheet.hpp>

#include "color_mapper.hpp"
#include "colorbar.hpp"
#include "drawing.hpp"
#include "figure_data.hpp"
#include "surface.hpp"

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cplotplot::detail {

/// A 3D panel on its way to the page: make(), place(), draw().
class SpaceLayout {
public:
    /// Check the surfaces, and choose limits and colours.
    /// @param plot    The panel; must outlive this object.
    /// @param drawing Where it is drawn; likewise.
    /// @return The layout, or a message without the name of the panel.
    [[nodiscard]] static Expected<SpaceLayout> make(const SpacePlot& plot,
                                                    Drawing& drawing);

    /// Room for the title above the panel [mm].
    [[nodiscard]] double top() const;
    /// Find the largest box that fits with its labels and colour bar.
    /// @param cell The space for them [mm].
    /// @return False when there is none.
    [[nodiscard]] bool place(const Rect& cell);
    void draw();

private:
    /// A straight line on the page.
    struct Line {
        Point a, b;
        const char* tag{""};
    };
    /// A text on the page. All are centred on their point.
    struct Label {
        Point at;
        double size_pt{0.0};
        std::string text;
        Color color;
        double angle{0.0};
        const char* tag{""};
    };
    /// The place of a text: a rectangle at an angle.
    struct TextBox {
        Point at;                ///< Its middle.
        double w{0.0}, h{0.0};
        Point way{1.0, 0.0};     ///< Along the text, of length 1.

        /// How far it reaches from its middle in a direction.
        [[nodiscard]] double reach(Point to) const;
        /// Whether another one is closer than @p gap.
        [[nodiscard]] bool near(const TextBox& o, double gap) const;
    };
    /// The label of an axis before its place is final.
    struct Caption {
        Label label;
        TextBox box;    ///< Beside the middle of the axis.
        Point side;     ///< A small step along the axis.
        Point outward;  ///< A small step away from the box.
    };
    /// An edge of the box that carries an axis.
    struct Edge {
        Vec3 from, to;     ///< In box coordinates.
        Point a, b;        ///< On the page, relative to the box's middle.
        Vec3 out;          ///< The way its ticks point.
        Point normal;      ///< Away from the box, of length 1.
    };
    /// Everything around the box for one size, relative to its middle.
    struct Frame {
        double scale{0.0};              ///< Page [mm] per box unit.
        std::vector<Line> lines;        ///< Axes and ticks.
        std::vector<Label> labels;
        std::array<std::vector<double>, 3> ticks;  ///< For the grid.
        Rect outline;                   ///< Around the box.
        Rect content;                   ///< Around the box and its labels.
        double bar_from{0.0};           ///< Right end of what is beside the
                                        ///< colour bar.
        std::optional<Bar> bar;
        Rect all;                       ///< And the colour bar.
    };

    SpaceLayout(const SpacePlot& plot, Drawing& drawing, Vec3 sides);

    [[nodiscard]] Vec3 corner(bool x, bool y, bool z) const;
    [[nodiscard]] double place_on(std::size_t axis, double value) const;
    [[nodiscard]] Point on_page(Vec3 p, double scale) const;
    [[nodiscard]] std::optional<Edge> edge(std::size_t axis,
                                           double scale) const;
    [[nodiscard]] std::optional<Caption> add_axis(
        Frame& f, std::vector<TextBox>& taken, std::size_t axis) const;
    void add_captions(Frame& f, std::vector<TextBox>& taken,
                      std::vector<Caption> captions, bool beside) const;
    [[nodiscard]] Frame arrange(double scale, bool beside) const;
    [[nodiscard]] double largest(bool beside) const;
    void draw_walls();
    void draw_surfaces();

    const SpacePlot& plot_;
    Drawing& drawing_;
    const Theme& theme_;
    Vec3 half_;  ///< Half the sides of the box.
    Camera camera_;
    std::array<std::pair<double, double>, 3> limits_;
    std::vector<ColorMapper> mappers_;  ///< One per surface.
    Frame frame_;
    Rect cell_;
    Point middle_;  ///< Of the box, on the page.
};

}  // namespace cplotplot::detail
