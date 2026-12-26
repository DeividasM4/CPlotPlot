#include "layout.hpp"

#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>

#include "bars.hpp"
#include "color_mapper.hpp"
#include "colorbar.hpp"
#include "curve.hpp"
#include "drawing.hpp"
#include "figure_data.hpp"
#include "limits.hpp"
#include "mesh.hpp"
#include "polar.hpp"
#include "space.hpp"
#include "ticks.hpp"
#include "wrap.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>

namespace cplotplot {

namespace {

using namespace detail;

/// Largest shift of a line by leaving out points [mm].
constexpr double kTolerance = 0.01;
/// Smallest side of a plotting area that is still drawn [mm].
constexpr double kMinPanel = 2.0;
/// Least width that further columns of a legend leave its panel [mm].
constexpr double kMinBesideLegend = 10.0;
/// From one line of a title or note to the next, relative to its size.
constexpr double kLineStep = 1.35;
/// Rows at the top of a panel for the texts of upright reference lines.
constexpr int kTextRows = 3;

Unexpected<Error> invalid(std::string message) {
    return unexpected(Error{code::kFigureInvalid, std::move(message)});
}

/// An axis with everything resolved.
struct Axis {
    double first{0.0}, last{1.0};
    Scale scale{Scale::Linear};
    detail::Ticks ticks;
    bool numbers{true};  ///< Tick numbers are drawn (not a shared axis).
    bool whole{false};   ///< Counts pixels: ticks at whole numbers only.
    /// Names of bars, at 0, 1, 2 and so on; null: numbers.
    const std::vector<std::string>* names{nullptr};
    /// Of names and own ticks below the panel: 0, 45 or 90 degrees.
    int angle{0};

    [[nodiscard]] double place(double v) const {
        if (scale == Scale::Log) {
            if (!(v > 0.0)) return std::numeric_limits<double>::quiet_NaN();
            return place_scaled(std::log10(v));
        }
        return place_scaled(v);
    }
    /// The same for a value whose logarithm is taken on a log axis.
    [[nodiscard]] double place_scaled(double v) const {
        if (scale == Scale::Log) {
            const double a = std::log10(first);
            return (v - a) / (std::log10(last) - a);
        }
        return (v - first) / (last - first);
    }
    /// Length of the axis in units (decades for a log scale).
    [[nodiscard]] double extent() const {
        return scale == Scale::Log
                   ? std::abs(std::log10(last) - std::log10(first))
                   : std::abs(last - first);
    }
};

struct Panel {
    std::vector<detail::ColorMapper> mappers;  ///< One per image.
    std::vector<std::optional<detail::CellGrid>> meshes;  ///< Likewise.
    std::optional<Bar> bar;
    std::vector<Color> colors;  ///< One per series, with its opacity.
    detail::BarPlan bars;
    std::vector<Rect> notes;  ///< Texts beside reference lines.
    std::vector<std::string> note_texts;  ///< As many as notes.
    Axis x, y;
    Margins margins;
    double legend_gap{0.0};   ///< Frame to a legend outside of it [mm].
    int legend_columns{1};    ///< Beside the panel, if not set by the user.
    bool tall_legend{false};  ///< It is higher than the panel.
    double x_note_drop{0.0};  ///< Extra distance of the x label [mm].
    Rect box;                 ///< The plotting area.
};

/// Does the work of FigureLayout::run(); holds what the steps share.
class Layout : public detail::Drawing {
public:
    using Drawing::Drawing;

    // ---- Axes ------------------------------------------------------------

    /// Ticks of an axis that is @p length mm long.
    void make_ticks(Axis& a, const AxisSettings& s, double length,
                    bool horizontal) const {
        const double low = std::min(a.first, a.last);
        const double high = std::max(a.first, a.last);
        const double em = theme_.tick_size_pt * kMmPerPt;
        if (s.ticks) {
            a.ticks = own_ticks(s, low, high);
            a.angle = 0;
            // Texts that would touch are turned, as names of bars are.
            if (horizontal && crowded(a, length, em, 0.25)) {
                turn_texts(a, length, em);
            }
            return;
        }
        if (a.names != nullptr) {
            name_ticks(a, length, em, horizontal);
            return;
        }
        // Numbers above each other need two line heights; beside each other
        // their own width and a gap, checked below.
        const int fit = static_cast<int>(length / (2.0 * em));
        for (int n = std::clamp(fit, 1, kMaxIntervals); n >= 1; --n) {
            a.ticks = a.scale == Scale::Log ? detail::log_ticks(low, high, n)
                                            : detail::linear_ticks(low, high,
                                                                   n);
            if (a.whole && std::ranges::any_of(a.ticks.at, [](double v) {
                    return v != std::floor(v);
                })) {
                continue;
            }
            if (!horizontal || !crowded(a, length, em)) break;
        }
        if (a.ticks.at.size() < 2 ||
            (horizontal && crowded(a, length, em))) {
            widen_ticks(a, length, em, horizontal);
        }
        // The only tick of a single row comes from a step of 0.5: "0.0".
        if (a.whole && a.ticks.at.size() == 1) {
            a.ticks = detail::ticks_at(std::vector<double>(a.ticks.at));
        }
    }

    /// Two or three ticks for an axis on which the usual steps leave one, or
    /// none that fit. One that stays alone is written as short as it can be.
    static void widen_ticks(Axis& a, double length, double em,
                            bool horizontal) {
        Axis trial = a;
        const auto ticks = wide_ticks(
            std::min(a.first, a.last), std::max(a.first, a.last),
            [&](const Ticks& t) {
                if (a.whole && std::ranges::any_of(t.at, [](double v) {
                        return v != std::floor(v);
                    })) {
                    return false;
                }
                trial.ticks = t;
                if (horizontal) return !crowded(trial, length, em);
                for (std::size_t i = 1; i < t.at.size(); ++i) {
                    if (std::abs(a.place(t.at[i]) - a.place(t.at[i - 1])) *
                            length < 2.0 * em) {
                        return false;
                    }
                }
                return true;
            });
        if (ticks) {
            a.ticks = *ticks;
        } else if (a.scale == Scale::Linear && a.ticks.at.size() == 1) {
            a.ticks = detail::ticks_at(std::vector<double>(a.ticks.at));
        }
    }

    /// A tick for every name of a bar. Names that do not fit beside each
    /// other are turned; when even that is too tight, some are left out.
    static void name_ticks(Axis& a, double length, double em,
                           bool horizontal) {
        const double low = std::min(a.first, a.last);
        const double high = std::max(a.first, a.last);
        a.ticks = {};
        a.angle = 0;
        for (std::size_t i = 0; i < a.names->size(); ++i) {
            const auto v = static_cast<double>(i);
            if (v < low || v > high) continue;
            a.ticks.at.push_back(v);
            a.ticks.labels.push_back((*a.names)[i]);
        }
        if (horizontal && !crowded(a, length, em)) return;
        const double line = 1.15 * em;  // from one line of text to the next
        const double step = length / (high - low);
        if (horizontal) a.angle = step * std::sqrt(0.5) >= line ? 45 : 90;
        const auto every = static_cast<std::size_t>(
            std::max(std::ceil(a.angle == 45 ? 1.0 : line / step), 1.0));
        for (std::size_t i = 0; i < a.ticks.at.size(); ++i) {
            if (i % every != 0) a.ticks.labels[i].clear();
        }
    }

    /// Turn the texts of ticks at any places. Those that do not fit beside
    /// the last one even then are left out.
    static void turn_texts(Axis& a, double length, double em) {
        const double line = 1.15 * em;  // from one line of text to the next
        const std::size_t n = a.ticks.at.size();
        std::vector<std::pair<double, std::size_t>> along;
        for (std::size_t i = 0; i < n; ++i) {
            along.emplace_back(a.place(a.ticks.at[i]) * length, i);
        }
        std::ranges::sort(along);
        double least = std::numeric_limits<double>::infinity();
        for (std::size_t i = 1; i < n; ++i) {
            least = std::min(least, along[i].first - along[i - 1].first);
        }
        a.angle = least * std::sqrt(0.5) >= line ? 45 : 90;
        if (a.angle == 45) return;
        double last = -std::numeric_limits<double>::infinity();
        for (const auto& [x, i] : along) {
            if (x - last < line) {
                a.ticks.labels[i].clear();
            } else {
                last = x;
            }
        }
    }

    /// Room that a number or name below the panel takes: down from its
    /// tick, and to the left and right of it.
    struct Hang {
        double down{0.0}, left{0.0}, right{0.0};
    };
    static Hang hang(const Axis& a, const std::string& t, double em) {
        const double w = width(t, em), cap = capital(em), low = kDescent * em;
        if (a.angle == 90) return {w, 0.5 * cap, 0.5 * cap + low};
        if (a.angle == 45) {
            const double c = std::sqrt(0.5);
            return {c * (w + cap + low), c * (w + 0.5 * cap),
                    c * (0.5 * cap + low)};
        }
        return {cap + low, 0.5 * w, 0.5 * w};
    }

    /// Height of the row of numbers or names below the panel.
    [[nodiscard]] double x_row(const Axis& a) const {
        double down = 0.0;
        for (const std::string& t : a.ticks.labels) {
            down = std::max(down,
                            hang(a, t, theme_.tick_size_pt * kMmPerPt).down);
        }
        return down;
    }

    /// Whether texts below the panel stand closer than @p gap times the
    /// font size.
    static bool crowded(const Axis& a, double length, double em,
                        double gap = 0.8) {
        double end = -std::numeric_limits<double>::infinity();
        const std::size_t n = a.ticks.at.size();
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t k = a.first < a.last ? i : n - 1 - i;
            const double x = a.place(a.ticks.at[k]) * length;
            const double w = 0.5 * width(a.ticks.labels[k], em);
            if (x - w < end + gap * em) return true;
            end = x + w;
        }
        return false;
    }

    /// Room outside the frame for ticks, numbers, labels and the title.
    void measure(Panel& p, const AxisSettings& sx, const AxisSettings& sy,
                 const std::string& title) const {
        const double tick = theme_.tick_length_pt * kMmPerPt;
        const double pad = theme_.tick_pad_pt * kMmPerPt;
        const double em = theme_.tick_size_pt * kMmPerPt;
        const double label = theme_.label_size_pt * kMmPerPt;
        const double label_pad = theme_.label_pad_pt * kMmPerPt;
        const double half_line = 0.5 * theme_.frame_width_pt * kMmPerPt;
        Margins m{half_line, half_line, half_line, half_line};

        if (!p.x.ticks.at.empty()) m.bottom = tick;
        if (!p.y.ticks.at.empty()) m.left = tick;
        if (p.x.numbers && !p.x.ticks.at.empty()) {
            m.bottom = tick + pad + x_row(p.x);
            for (std::size_t i = 0; i < p.x.ticks.at.size(); ++i) {
                const double t = p.x.place(p.x.ticks.at[i]);
                const Hang h = hang(p.x, p.x.ticks.labels[i], em);
                m.right = std::max(m.right, h.right - (1.0 - t) * p.box.width);
                m.left = std::max(m.left, h.left - t * p.box.width);
            }
        }
        p.x_note_drop = 0.0;
        if (p.x.numbers && !p.x.ticks.note.empty()) {
            // The note stands at the right end of the label's line, or on a
            // line of its own when the label is too long for that.
            const double note = width(p.x.ticks.note, em) + em;
            const double row = capital(em) + 0.5 * em + kDescent * em;
            if (sx.label.empty() ||
                0.5 * width(sx.label, label) + note > 0.5 * p.box.width) {
                p.x_note_drop = row;
                m.bottom += row;
            }
        }
        if (!sx.label.empty()) {
            m.bottom += label_pad + capital(label) + kDescent * label;
        }
        if (p.y.numbers && !p.y.ticks.at.empty()) {
            m.left = std::max(m.left, y_number_edge(p));
            const double over = 0.5 * capital(em);
            for (const double v : p.y.ticks.at) {
                const double t = p.y.place(v);
                m.top = std::max(m.top, over - (1.0 - t) * p.box.height);
                m.bottom = std::max(m.bottom, over - t * p.box.height);
            }
        }
        if (!sy.label.empty()) {
            m.left = std::max(m.left, y_number_edge(p) + label_pad +
                                          (capital(label) +
                                           kDescent * label));
        }
        if (p.y.numbers && !p.y.ticks.note.empty()) {
            m.top = std::max(m.top, kNoteRise + capital(em));
            m.left = std::max(m.left, width(p.y.ticks.note, em) + 0.5 * em);
        }
        if (!title.empty()) {
            const double size = theme_.title_size_pt * kMmPerPt;
            m.top = std::max(m.top, theme_.title_pad_pt * kMmPerPt +
                                        capital(size));
        }
        p.margins = m;
    }

    /// Distance from the frame to the left edge of the y numbers.
    [[nodiscard]] double y_number_edge(const Panel& p) const {
        double edge = p.y.ticks.at.empty()
                          ? 0.0
                          : theme_.tick_length_pt * kMmPerPt;
        if (!p.y.numbers || p.y.ticks.at.empty()) return edge;
        double w = 0.0;
        for (const std::string& s : p.y.ticks.labels) {
            w = std::max(w, width(s, theme_.tick_size_pt * kMmPerPt));
        }
        return edge + theme_.tick_pad_pt * kMmPerPt + w;
    }

    // ---- Drawing ---------------------------------------------------------

    /// The part of an image inside the panel, in colours.
    void draw_image(const Panel& p, const ImagePlot& image,
                    const detail::ColorMapper& mapper) {
        const Extent e = image.extent();
        // Edges of the first and after the last column and row, as
        // fractions of the panel's width and height.
        const Way across = visible(p.x.place(e.left), p.x.place(e.right),
                                   image.columns);
        const bool upper = image.options.origin == Origin::Upper;
        const Way up = visible(p.y.place(upper ? e.top : e.bottom),
                               p.y.place(upper ? e.bottom : e.top),
                               image.rows);
        if (across.count < 1 || up.count < 1) return;
        ImageItem item;
        item.pixels.width = across.count;
        item.pixels.height = up.count;
        item.pixels.rgba.reserve(4 * static_cast<std::size_t>(across.count) *
                                 static_cast<std::size_t>(up.count));
        for (int j = up.count - 1; j >= 0; --j) {  // from the top
            const auto row = static_cast<std::size_t>(up.cell(j)) *
                             static_cast<std::size_t>(image.columns);
            for (int i = 0; i < across.count; ++i) {
                const Color c = with_opacity(
                    mapper.color(image.values[
                        row + static_cast<std::size_t>(across.cell(i))]),
                    image.options.opacity);
                item.pixels.rgba.insert(item.pixels.rgba.end(),
                                        {c.r, c.g, c.b, c.a});
            }
        }
        const Rect& b = p.box;
        item.box = {b.x + across.low * b.width, b.y + up.low * b.height,
                    (across.high - across.low) * b.width,
                    (up.high - up.low) * b.height};
        item.clip = b;
        item.tag = "image";
        sheet_.items.emplace_back(std::move(item));
    }

    /// The part of an image with cells of any size inside the panel.
    void draw_cells(const Panel& p, const ImagePlot& image,
                    const detail::CellGrid& mesh,
                    const detail::ColorMapper& mapper) {
        detail::CellGrid placed = mesh;
        for (double& v : placed.x) v = p.x.place_scaled(v);
        for (double& v : placed.y) v = p.y.place_scaled(v);
        if (auto item = detail::draw_mesh(image, placed, mapper, p.box)) {
            sheet_.items.emplace_back(std::move(*item));
        }
    }

    /// The visible cells of an image along one axis, counted from the left
    /// or from below.
    struct Way {
        int first{0};              ///< Number of the first in the data.
        int step{1};               ///< To the next: 1 or -1.
        int count{0};              ///< How many.
        double low{0.0}, high{0.0};  ///< Their edges.

        [[nodiscard]] int cell(int i) const { return first + step * i; }
    };

    /// @p a is the outer edge of cell 0, @p b that of the last cell.
    static Way visible(double a, double b, int cells) {
        const bool turned = a > b;
        const double low = std::min(a, b), size = std::abs(b - a) / cells;
        const double from = std::floor(std::max(-low / size, 0.0));
        const double to = std::ceil(std::min((1.0 - low) / size,
                                             static_cast<double>(cells)));
        Way w;
        if (!(size > 0.0) || !(from < to)) return w;
        w.count = static_cast<int>(to - from);
        const int k = static_cast<int>(from);
        w.first = turned ? cells - 1 - k : k;
        w.step = turned ? -1 : 1;
        w.low = low + from * size;
        w.high = low + to * size;
        return w;
    }

    /// Size of a read-out [mm].
    [[nodiscard]] PageSize readout_size(
        const std::vector<Readout>& values) const {
        const double name = theme_.readout_name_size_pt * kMmPerPt;
        const double value = theme_.readout_value_size_pt * kMmPerPt;
        double w = 0.0;
        for (const Readout& r : values) {
            w = std::max({w, width(r.name, name),
                          width(r.value, value, FontWeight::Bold)});
        }
        const auto n = static_cast<double>(values.size());
        return {0.5 * value + w, 0.3 * value + n * readout_step() -
                                     (1.2 - kDescent) * value};
    }

    /// From one name in a read-out to the next.
    [[nodiscard]] double readout_step() const {
        const double value = theme_.readout_value_size_pt * kMmPerPt;
        return 1.45 * theme_.readout_name_size_pt * kMmPerPt +
               capital(value) + 1.2 * value;
    }

    /// Draw a read-out from the top-left corner of its cell.
    void draw_readout(const std::vector<Readout>& values, Point corner) {
        const double value = theme_.readout_value_size_pt * kMmPerPt;
        const double x = corner.x + 0.5 * value;
        double y = corner.y - 0.3 * value;
        for (const Readout& r : values) {
            text({x, y}, theme_.readout_name_size_pt, r.name, theme_.muted,
                 HAlign::Left, VAlign::Top, "readout-name");
            text({x, y - 1.45 * theme_.readout_name_size_pt * kMmPerPt},
                 theme_.readout_value_size_pt, r.value, theme_.text,
                 HAlign::Left, VAlign::Top, "readout-value",
                 FontWeight::Bold);
            y -= readout_step();
        }
    }

    void draw_background(const Panel& p) {
        sheet_.items.emplace_back(
            filled(rectangle(p.box), theme_.panel, "panel"));
    }

    /// @param names Also at the names of bars.
    void draw_grid(const Panel& p, bool names) {
        const Rect& b = p.box;
        for (const double v : p.x.ticks.at) {
            if (p.x.names != nullptr && !names) break;
            const double x = b.x + p.x.place(v) * b.width;
            ruler({x, b.y}, {x, b.y + b.height}, theme_.grid_width_pt,
                  theme_.grid, "grid-x");
        }
        for (const double v : p.y.ticks.at) {
            if (p.y.names != nullptr && !names) break;
            const double y = b.y + p.y.place(v) * b.height;
            ruler({b.x, y}, {b.x + b.width, y}, theme_.grid_width_pt,
                  theme_.grid, "grid-y");
        }
    }

    /// Where a data point goes; not finite when it cannot be drawn.
    static Point spot(const Panel& p, double x, double y) {
        return {p.box.x + p.x.place(x) * p.box.width,
                p.box.y + p.y.place(y) * p.box.height};
    }

    static bool finite(Point q) {
        return std::isfinite(q.x) && std::isfinite(q.y);
    }

    void draw_series(const Panel& p, const Series& s, Color color) {
        const double line_pt = s.line_width_pt.value_or(theme_.line_width_pt);
        if (s.line) {
            const Stroke stroke = line_stroke(line_pt, color, s.dash);
            std::vector<Point> run;
            auto flush = [&] {
                draw_line(p, run, stroke);
                run.clear();
            };
            for (std::size_t i = 0; i < s.x.size(); ++i) {
                const Point q = spot(p, s.x[i], s.y[i]);
                if (finite(q)) {
                    run.push_back(q);
                } else if (!run.empty()) {
                    flush();
                }
            }
            if (!run.empty()) flush();
        }
        if (s.marker == Marker::None) return;
        const double size =
            s.marker_size_pt.value_or(theme_.marker_size_pt) * kMmPerPt;
        MarkerItem m;
        m.shape = marker(s.marker, size, color, line_pt * kMmPerPt,
                         s.hollow);
        m.clip = p.box;
        m.tag = "points";
        const Rect area = grown(p.box, size);
        for (std::size_t i = 0; i < s.x.size(); ++i) {
            const Point q = spot(p, s.x[i], s.y[i]);
            if (q.x >= area.x && q.x <= area.x + area.width &&
                q.y >= area.y && q.y <= area.y + area.height) {
                m.at.push_back(q);
            }
        }
        if (!m.at.empty()) sheet_.items.emplace_back(std::move(m));
    }

    /// Draw a connected line, cut to the panel.
    void draw_line(const Panel& p, const std::vector<Point>& points,
                   const Stroke& stroke) {
        double period = 0.0;
        for (const double d : stroke.dash_mm) period += d;
        // Far enough out that no line end or corner shows inside.
        const Rect area = grown(p.box, 5.0 * stroke.width_mm + 1.0);
        const std::vector<Point> line = simplify(points, kTolerance);
        if (line.size() == 1 && stroke.dash_mm.empty()) {
            emit_line({line[0], line[0]}, stroke, p.box, 0.0);
            return;
        }
        for (const Piece& piece : cut(line, area)) {
            const double offset = period > 0.0 && std::isfinite(piece.before)
                                      ? std::fmod(piece.before, period)
                                      : 0.0;
            emit_line(piece.points, stroke, p.box, offset);
        }
    }

    // ---- Bars and reference lines ----------------------------------------

    /// Fraction along an axis; what a log scale cannot show is at the end
    /// with the small values.
    static double reach(const Axis& a, double v) {
        const double t = a.place(v);
        return std::isfinite(t) ? t : (a.first < a.last ? 0.0 : 1.0);
    }

    /// Fraction along an axis of an end of a band; one that is infinite, or
    /// not above zero on a log axis, is at the edge of the panel.
    static double band_end(const Axis& a, double v) {
        if (std::isinf(v)) {
            return (v > 0.0) == (a.first < a.last) ? 1.0 : 0.0;
        }
        return std::clamp(reach(a, v), 0.0, 1.0);
    }

    void draw_band(const Panel& p, const Series& s, Color color) {
        const Axis& axis = s.horizontal ? p.y : p.x;
        const std::vector<double>& ends = s.horizontal ? s.y : s.x;
        double a = band_end(axis, ends[0]), b = band_end(axis, ends[1]);
        if (a > b) std::swap(a, b);
        if (!(a < b)) return;
        Rect r = p.box;
        if (s.horizontal) {
            r.y += a * p.box.height;
            r.height *= b - a;
        } else {
            r.x += a * p.box.width;
            r.width *= b - a;
        }
        sheet_.items.emplace_back(filled(rectangle(r), color, "band"));
    }

    /// The part of a bar inside the panel; no width or height: none.
    [[nodiscard]] Rect block_box(const Panel& p, const Series& s,
                                 const Block& b) const {
        const Axis& along = s.horizontal ? p.y : p.x;
        const Axis& value = s.horizontal ? p.x : p.y;
        const double length = s.horizontal ? p.box.height : p.box.width;
        double u0 = reach(along, b.low), u1 = reach(along, b.high);
        double v0 = reach(value, b.from), v1 = reach(value, b.to);
        if (!s.outline) {
            // A thin gap between neighbours, none between very thin bars.
            const double wide = std::abs(u1 - u0) * length;
            const double gap = wide < 2.0 * kMmPerPt
                                   ? 0.0
                                   : std::min(0.08 * wide, 0.7 * kMmPerPt);
            const double by = (u1 > u0 ? 0.5 : -0.5) * gap / length;
            if (b.gap_low) u0 += by;
            if (b.gap_high) u1 -= by;
        }
        for (double* t : {&u0, &u1, &v0, &v1}) *t = std::clamp(*t, 0.0, 1.0);
        if (u0 > u1) std::swap(u0, u1);
        if (v0 > v1) std::swap(v0, v1);
        if (s.horizontal) {
            std::swap(u0, v0);
            std::swap(u1, v1);
        }
        return {p.box.x + u0 * p.box.width, p.box.y + v0 * p.box.height,
                (u1 - u0) * p.box.width, (v1 - v0) * p.box.height};
    }

    void draw_bars(const Panel& p, const std::vector<Series>& series) {
        const Series* chart = nullptr;
        for (std::size_t i = 0; i < series.size(); ++i) {
            const Series& s = series[i];
            const std::vector<Block>& blocks = p.bars.blocks[i];
            if (s.kind == SeriesKind::Bars) chart = &s;
            if (s.outline) {
                draw_steps(p, blocks, p.colors[i]);
                continue;
            }
            for (const Block& b : blocks) {
                const Rect r = block_box(p, s, b);
                if (!(r.width > 0.0 && r.height > 0.0)) continue;
                sheet_.items.emplace_back(
                    filled(rectangle(r), p.colors[i], "bar"));
            }
        }
        // The line where bars start, when they go both ways from it.
        if (chart == nullptr) return;
        const Axis& value = chart->horizontal ? p.x : p.y;
        const double t = value.place(0.0);
        if (!(t > 1e-9 && t < 1.0 - 1e-9)) return;
        const Rect& b = p.box;
        const double x = b.x + t * b.width, y = b.y + t * b.height;
        if (chart->horizontal) {
            ruler({x, b.y}, {x, b.y + b.height}, theme_.frame_width_pt,
                  theme_.frame, "zero");
        } else {
            ruler({b.x, y}, {b.x + b.width, y}, theme_.frame_width_pt,
                  theme_.frame, "zero");
        }
    }

    /// The outline of a histogram, from the base up and back to it. Empty
    /// bins have none.
    void draw_steps(const Panel& p, const std::vector<Block>& blocks,
                    Color color) {
        Stroke stroke = line_stroke(theme_.line_width_pt, color, {});
        stroke.join = LineJoin::Miter;
        std::vector<Point> line;
        auto add = [&](double x, double y) {
            const Point q{p.box.x + reach(p.x, x) * p.box.width,
                          p.box.y + reach(p.y, y) * p.box.height};
            if (line.empty() || !(line.back() == q)) line.push_back(q);
        };
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            const Block& b = blocks[i];
            if (b.to == b.from) continue;
            if (line.empty()) add(b.low, b.from);
            add(b.low, b.to);
            add(b.high, b.to);
            if (i + 1 == blocks.size() ||
                blocks[i + 1].to == blocks[i + 1].from) {
                add(b.high, b.from);
                draw_line(p, line, stroke);
                line.clear();
            }
        }
    }

    void draw_rule(const Panel& p, const Series& s, Color color) {
        const Rect& b = p.box;
        const Stroke stroke = line_stroke(
            s.line_width_pt.value_or(theme_.line_width_pt), color, s.dash);
        const double t = s.horizontal ? p.y.place(s.y[0]) : p.x.place(s.x[0]);
        if (!(t >= 0.0 && t <= 1.0)) return;
        const double x = b.x + t * b.width, y = b.y + t * b.height;
        // From where to where along the line; it stops at texts on it.
        const double from = s.horizontal ? b.x : b.y;
        const double to = from + (s.horizontal ? b.width : b.height);
        std::vector<std::pair<double, double>> gaps;
        for (const Rect& note : p.notes) {
            const Rect n = note_panel(note);
            if (s.horizontal && y > n.y && y < n.y + n.height) {
                gaps.emplace_back(n.x, n.x + n.width);
            } else if (!s.horizontal && x > n.x && x < n.x + n.width) {
                gaps.emplace_back(n.y, n.y + n.height);
            }
        }
        gaps.emplace_back(to, to);
        std::ranges::sort(gaps);
        double period = 0.0;
        for (const double d : stroke.dash_mm) period += d;
        // Upright lines start at the top, with their dashes.
        auto part = [&](double low, double high) {
            const double before = s.horizontal ? low - from : to - high;
            const double offset =
                period > 0.0 ? std::fmod(before, period) : 0.0;
            if (s.horizontal) {
                emit_line({{low, y}, {high, y}}, stroke, b, offset);
            } else {
                emit_line({{x, high}, {x, low}}, stroke, b, offset);
            }
        };
        double at = from;
        for (const auto& [low, high] : gaps) {
            if (low > at) part(at, low);
            at = std::max(at, high);
        }
    }

    /// The area behind a text beside a reference line.
    [[nodiscard]] Rect note_panel(const Rect& note) const {
        return grown(note, 0.1 * theme_.label_size_pt * kMmPerPt);
    }

    /// Find the places of the texts of the reference lines and draw what is
    /// behind them. The first calls choose first; a text without a free
    /// place is left out.
    void place_rule_texts(Panel& p, const std::vector<Series>& series) {
        for (const Series& s : series) {
            if (s.kind != SeriesKind::Rule || s.text.empty()) continue;
            const std::optional<Rect> r = rule_text_box(p, series, s);
            if (!r) continue;
            p.notes.push_back(*r);
            p.note_texts.push_back(s.text);
            sheet_.items.emplace_back(filled(rectangle(note_panel(*r)),
                                             theme_.legend_background,
                                             "rule-panel"));
        }
    }

    /// The texts themselves, above all data: they hide none of it.
    void draw_rule_texts(const Panel& p) {
        const double em = theme_.label_size_pt * kMmPerPt;
        for (std::size_t i = 0; i < p.notes.size(); ++i) {
            text({p.notes[i].x, p.notes[i].y + kDescent * em},
                 theme_.label_size_pt, p.note_texts[i], theme_.text,
                 HAlign::Left, VAlign::Baseline, "rule-text");
        }
    }

    /// Where the text of a reference line goes: beside the upper or right
    /// end of the line, inside the panel and apart from the texts before
    /// it. Upright lines have both sides in kTextRows rows from the top;
    /// the others both sides at the right end, or left of another text. Of
    /// these the one that covers least counts, then the one nearest to the
    /// end of the line. None: no such place.
    [[nodiscard]] std::optional<Rect> rule_text_box(
        const Panel& p, const std::vector<Series>& series,
        const Series& s) const {
        const Rect& b = p.box;
        const double t = s.horizontal ? p.y.place(s.y[0]) : p.x.place(s.x[0]);
        if (!(t >= 0.0 && t <= 1.0)) return std::nullopt;
        const double em = theme_.label_size_pt * kMmPerPt;
        const double w = width(s.text, em);
        const double row = capital(em) + kDescent * em, gap = 0.45 * em;
        const double apart = 0.25 * em;  // from other texts
        const double top = b.y + b.height, right = b.x + b.width;
        if (w > b.width || row > b.height) return std::nullopt;

        std::optional<Rect> best;
        double least = 0.0;
        // `away`: how far from the end of the line.
        auto consider = [&](double x, double y, double away) {
            const Rect r{x, y, w, row};
            constexpr double kTiny = 1e-9;
            if (x < b.x - kTiny || x + w > right + kTiny ||
                y < b.y - kTiny || y + row > top + kTiny) {
                return;
            }
            for (const Rect& n : p.notes) {
                if (x < n.x + n.width + apart && n.x < x + w + apart &&
                    y < n.y + n.height + apart && n.y < y + row + apart) {
                    return;
                }
            }
            const double cost = covered(p, series, note_panel(r)) +
                                0.25 * away;
            if (!best || cost < least - 1e-6) {
                best = r;
                least = cost;
            }
        };
        if (s.horizontal) {
            const double y = b.y + t * b.height;
            const double wide = s.line_width_pt.value_or(
                                    theme_.line_width_pt) * kMmPerPt;
            const double above = y + 0.5 * wide + 0.6 * gap;
            const double below = y - 0.5 * wide - 0.6 * gap - row;
            auto both = [&](double x) {
                consider(x, above, right - gap - w - x);
                // Above is the usual side.
                consider(x, below, right - gap - w - x + 0.1 * em);
            };
            both(std::max(right - gap - w, b.x));
            for (const Rect& n : p.notes) both(n.x - gap - w);
            return best;
        }
        const double x = b.x + t * b.width;
        const double first = std::max(top - gap - row, b.y);
        // Left of its line and right of another one, a text seems to belong
        // to the other: rather cross a line on the usual side.
        double unclear = 0.0;
        for (const Series& other : series) {
            if (other.kind != SeriesKind::Rule || other.horizontal) continue;
            const double away =
                x - b.x - p.x.place(other.x[0]) * b.width;
            if (away > 1e-6 && away < w + 2.0 * gap + 2.0 * em) {
                unclear = 6.0 * row;
            }
        }
        for (int k = 0; k < kTextRows; ++k) {
            const double down = k * (row + 0.3 * em);
            consider(x + gap, first - down, down);
            consider(x - gap - w, first - down, down + unclear);
        }
        // No side has room for it: on the line.
        const double on = std::clamp(x - 0.5 * w, b.x, right - w);
        for (int k = 0; k < kTextRows && !best; ++k) {
            const double down = k * (row + 0.3 * em);
            consider(on, first - down, down);
        }
        return best;
    }

    void emit_line(const std::vector<Point>& points,
                   const Stroke& stroke, const Rect& clip, double offset) {
        PathItem item = polyline(points, false, {}, "line");
        item.stroke = stroke;
        item.stroke->dash_offset_mm = offset;
        item.clip = clip;
        sheet_.items.emplace_back(std::move(item));
    }

    void draw_frame(const Panel& p, const AxisSettings& sx,
                    const AxisSettings& sy, const std::string& title) {
        const Rect& b = p.box;
        const double tick = theme_.tick_length_pt * kMmPerPt;
        const double minor = theme_.minor_tick_length_pt * kMmPerPt;
        const double pad = theme_.tick_pad_pt * kMmPerPt;
        const double em = theme_.tick_size_pt * kMmPerPt;
        const double label = theme_.label_size_pt * kMmPerPt;
        const double label_pad = theme_.label_pad_pt * kMmPerPt;
        const double w = theme_.frame_width_pt;

        auto x_tick = [&](double v, double length, const char* tag) {
            const double x = b.x + p.x.place(v) * b.width;
            ruler({x, b.y}, {x, b.y - length}, w, theme_.frame, tag);
            return x;
        };
        auto y_tick = [&](double v, double length, const char* tag) {
            const double y = b.y + p.y.place(v) * b.height;
            ruler({b.x, y}, {b.x - length, y}, w, theme_.frame, tag);
            return y;
        };
        for (const double v : p.x.ticks.minor) x_tick(v, minor, "minor-x");
        for (const double v : p.y.ticks.minor) y_tick(v, minor, "minor-y");
        for (std::size_t i = 0; i < p.x.ticks.at.size(); ++i) {
            const double x = x_tick(p.x.ticks.at[i], tick, "tick-x");
            if (!p.x.numbers) continue;
            // Turned names end at their tick.
            const double drop =
                p.x.angle == 45 ? 0.5 * capital(em) * std::sqrt(0.5) : 0.0;
            text({x, b.y - tick - pad - drop}, theme_.tick_size_pt,
                 p.x.ticks.labels[i], theme_.tick_text,
                 p.x.angle == 0 ? HAlign::Center : HAlign::Right,
                 p.x.angle == 0 ? VAlign::Top : VAlign::Middle, "number-x",
                 FontWeight::Regular, p.x.angle);
        }
        for (std::size_t i = 0; i < p.y.ticks.at.size(); ++i) {
            const double y = y_tick(p.y.ticks.at[i], tick, "tick-y");
            if (!p.y.numbers) continue;
            text({b.x - tick - pad, y}, theme_.tick_size_pt,
                 p.y.ticks.labels[i], theme_.tick_text, HAlign::Right,
                 VAlign::Middle, "number-y");
        }
        frame_around(b, "frame");

        // Lower edge of what stands under the frame so far.
        double under = b.y - (p.x.ticks.at.empty() ? 0.0 : tick);
        if (p.x.numbers && !p.x.ticks.at.empty()) {
            under -= pad + x_row(p.x);
            const double note_top = p.x_note_drop > 0.0
                                        ? under - 0.5 * em
                                        : under - label_pad;
            text({b.x + b.width, note_top}, theme_.tick_size_pt,
                 p.x.ticks.note, theme_.tick_text, HAlign::Right,
                 VAlign::Top, "note-x");
        }
        text({b.x + 0.5 * b.width, under - p.x_note_drop - label_pad},
             theme_.label_size_pt, sx.label, theme_.text, HAlign::Center,
             VAlign::Top, "label-x");
        text({b.x - y_number_edge(p) - label_pad - kDescent * label,
              b.y + 0.5 * b.height},
             theme_.label_size_pt, sy.label, theme_.text, HAlign::Center,
             VAlign::Baseline, "label-y", FontWeight::Regular, 90.0);
        if (p.y.numbers) {
            text({b.x - 0.5 * em, b.y + b.height + kNoteRise},
                 theme_.tick_size_pt,
                 p.y.ticks.note, theme_.tick_text, HAlign::Right,
                 VAlign::Baseline, "note-y");
        }
        // A title wider than its panel starts further left, if it can.
        double title_x = b.x;
        if (p.y.ticks.note.empty() || !p.y.numbers) {
            const double over = width(title, theme_.title_size_pt * kMmPerPt,
                                      FontWeight::Bold) - b.width;
            title_x -= std::clamp(over, 0.0, p.margins.left);
        }
        text({title_x, b.y + b.height + theme_.title_pad_pt * kMmPerPt},
             theme_.title_size_pt, title, theme_.text, HAlign::Left,
             VAlign::Baseline, "title", FontWeight::Bold);
    }

    /// How much data a rectangle covers: line length plus marker widths.
    [[nodiscard]] double covered(const Panel& p,
                                 const std::vector<Series>& series,
                                 const Rect& r) const {
        double sum = 0.0;
        auto shared = [&r](const Rect& b) {  // area in common
            const double w = std::min(r.x + r.width, b.x + b.width) -
                             std::max(r.x, b.x);
            const double h = std::min(r.y + r.height, b.y + b.height) -
                             std::max(r.y, b.y);
            return std::max(w, 0.0) * std::max(h, 0.0);
        };
        for (const Rect& n : p.notes) sum += 5.0 * shared(n);
        for (std::size_t k = 0; k < series.size(); ++k) {
            const Series& s = series[k];
            for (const Block& b : p.bars.blocks[k]) {
                sum += shared(block_box(p, s, b));
            }
            if (s.kind == SeriesKind::Rule) {
                const Rect& b = p.box;
                const double x = b.x + p.x.place(s.x.empty() ? 0.0 : s.x[0]) *
                                           b.width;
                const double y = b.y + p.y.place(s.y.empty() ? 0.0 : s.y[0]) *
                                           b.height;
                if (s.horizontal ? y >= r.y && y <= r.y + r.height
                                 : x >= r.x && x <= r.x + r.width) {
                    sum += s.horizontal ? r.width : r.height;
                }
            }
            if (s.kind != SeriesKind::Curve) continue;
            const double size =
                s.marker == Marker::None
                    ? 0.0
                    : s.marker_size_pt.value_or(theme_.marker_size_pt) *
                          kMmPerPt;
            const Rect near = grown(r, 0.5 * size);
            Point last{};
            bool have = false;
            for (std::size_t i = 0; i < s.x.size(); ++i) {
                const Point q = spot(p, s.x[i], s.y[i]);
                const bool ok = finite(q);
                if (ok && s.line && have) {
                    sum += detail::length_inside(last, q, r);
                }
                if (ok && size > 0.0 && q.x >= near.x && q.y >= near.y &&
                    q.x <= near.x + near.width &&
                    q.y <= near.y + near.height) {
                    sum += size;
                }
                last = q;
                have = ok;
            }
        }
        return sum;
    }

    LegendBox panel_legend(const Panel& p, const std::vector<Series>& series,
                           const LegendOptions& o) const {
        std::vector<Entry> entries = by_hand(o.entries, o.marker_scale);
        if (entries.empty()) {
            from_series(series, p.colors, o.marker_scale, entries);
        }
        if (o.columns > 0) {
            return legend_box(std::move(entries), o.columns, o.title);
        }
        if (o.loc == Loc::OutsideRight) {
            return legend_box(std::move(entries), p.legend_columns, o.title);
        }
        if (o.loc != Loc::OutsideBelow) {
            return inside_legend(entries, p.box.width, p.box.height, o.title);
        }
        for (int n = static_cast<int>(entries.size());; --n) {
            LegendBox box = legend_box(entries, n, o.title);
            if (n <= 1 || box.width <= p.box.width) return box;
        }
    }

    /// Room for a legend beside or below the panel, outside of everything
    /// else.
    void measure_legend(Panel& p, const std::vector<Series>& series,
                        const LegendOptions& o) const {
        const LegendBox box = panel_legend(p, series, o);
        if (box.entries.empty()) return;
        if (o.loc == Loc::OutsideBelow) {
            p.legend_gap = p.margins.bottom + 0.5 * box.em;
            p.margins.bottom = p.legend_gap + box.height;
            const double over = 0.5 * (box.width - p.box.width);
            p.margins.left = std::max(p.margins.left, over);
            p.margins.right = std::max(p.margins.right, over);
            return;
        }
        p.legend_gap = p.margins.right + theme_.panel_gap_pt * kMmPerPt;
        p.margins.right = p.legend_gap + box.width;
        p.tall_legend =
            p.margins.bottom < box.height - p.box.height;
        p.margins.bottom =
            std::max(p.margins.bottom, box.height - p.box.height);
    }

    /// Where a legend beside or below the panel stands.
    [[nodiscard]] static Rect outside_legend(const Panel& p,
                                             const LegendBox& box, Loc loc) {
        if (loc == Loc::OutsideRight) {
            return {p.box.x + p.box.width + p.legend_gap,
                    p.box.y + p.box.height - box.height, box.width,
                    box.height};
        }
        return {p.box.x + 0.5 * (p.box.width - box.width),
                p.box.y - p.legend_gap - box.height, box.width, box.height};
    }

    /// Whether a rectangle in the panel is free of data: lines with their
    /// width, points, bars and texts.
    [[nodiscard]] bool is_free(const Panel& p,
                               const std::vector<Series>& series,
                               const Rect& r) const {
        auto apart = [&r](const Rect& b) {
            return b.x >= r.x + r.width || r.x >= b.x + b.width ||
                   b.y >= r.y + r.height || r.y >= b.y + b.height;
        };
        if (!std::ranges::all_of(p.notes, apart)) return false;
        for (std::size_t k = 0; k < series.size(); ++k) {
            const Series& s = series[k];
            for (const Block& b : p.bars.blocks[k]) {
                const Rect bar = block_box(p, s, b);
                if (bar.width > 0.0 && bar.height > 0.0 && !apart(bar)) {
                    return false;
                }
            }
            const double wide = s.line_width_pt.value_or(
                                    theme_.line_width_pt) * kMmPerPt;
            if (s.kind == SeriesKind::Rule) {
                const Rect q = grown(r, 0.5 * wide);
                const double x = s.horizontal ? q.x : spot(p, s.x[0], 0.0).x;
                const double y = s.horizontal ? spot(p, 0.0, s.y[0]).y : q.y;
                if (x >= q.x && x <= q.x + q.width && y >= q.y &&
                    y <= q.y + q.height) {
                    return false;
                }
            }
            if (s.kind != SeriesKind::Curve) continue;
            const double size = s.marker == Marker::None
                                    ? 0.0
                                    : s.marker_size_pt.value_or(
                                          theme_.marker_size_pt) * kMmPerPt;
            const Rect line = grown(r, 0.5 * wide);
            const Rect near = grown(r, 0.5 * size);
            Point last{};
            bool have = false;
            for (std::size_t i = 0; i < s.x.size(); ++i) {
                const Point q = spot(p, s.x[i], s.y[i]);
                const bool ok = finite(q);
                if (ok && s.line && have &&
                    detail::length_inside(last, q, line) > 0.0) {
                    return false;
                }
                if (ok && size > 0.0 && q.x >= near.x && q.y >= near.y &&
                    q.x <= near.x + near.width &&
                    q.y <= near.y + near.height) {
                    return false;
                }
                last = q;
                have = ok;
            }
        }
        return true;
    }

    /// The peaks and dips of the lines on the page, for the choice between
    /// places that all cover something.
    struct Peak {
        std::vector<Point> at;  ///< The points of one line close to its end.
        double weight;          ///< 1 for the end further from the middle.
    };
    [[nodiscard]] std::vector<Peak> peaks(
        const Panel& p, const std::vector<Series>& series) const {
        std::vector<Peak> out;
        for (const Series& s : series) {
            if (s.kind != SeriesKind::Curve || !s.line) continue;
            std::vector<Point> all;
            std::vector<double> y;
            for (std::size_t i = 0; i < s.x.size(); ++i) {
                const Point q = spot(p, s.x[i], s.y[i]);
                if (!finite(q) || q.x < p.box.x ||
                    q.x > p.box.x + p.box.width) {
                    continue;
                }
                all.push_back(q);
                y.push_back(q.y);
            }
            if (all.size() < 3) continue;
            const auto half = y.begin() +
                              static_cast<std::ptrdiff_t>(y.size() / 2);
            std::ranges::nth_element(y, half);
            const double middle = *half;
            const auto [low, high] = std::ranges::minmax(y);
            const double most = std::max(high - middle, middle - low);
            if (!(high - low > 0.05 * p.box.height)) continue;  // flat
            for (const double end : {high, low}) {
                Peak peak{{}, std::abs(end - middle) / most};
                if (peak.weight < 0.5) continue;
                for (const Point q : all) {
                    if (std::abs(q.y - end) <= 0.02 * (high - low)) {
                        peak.at.push_back(q);
                    }
                }
                out.push_back(std::move(peak));
            }
        }
        return out;
    }

    /// Place for a legend: one of nine at the sides and in the middle, or
    /// any other, that covers no data. When there is none, the one of the
    /// nine that hides least; hiding a peak counts like a line around half
    /// the legend.
    [[nodiscard]] Point best_place(const Panel& p,
                                   const std::vector<Series>& series,
                                   const LegendBox& box) const {
        auto area = [&](Point at) {
            return Rect{at.x, at.y - box.height, box.width, box.height};
        };
        std::vector<Point> usual;
        for (const Loc loc :
             {Loc::UpperRight, Loc::UpperLeft, Loc::LowerLeft,
              Loc::LowerRight, Loc::CenterRight, Loc::CenterLeft,
              Loc::UpperCenter, Loc::LowerCenter, Loc::Center}) {
            usual.push_back(corner(p.box, box, loc));
        }
        for (const Point at : usual) {
            if (is_free(p, series, area(at))) return at;
        }
        // Between them, the closest to one of the nine first.
        const Point low = usual[2], high = usual[0];
        std::vector<std::pair<double, Point>> others;
        constexpr int kSteps = 16;
        for (int j = kSteps; j >= 0; --j) {
            for (int i = kSteps; i >= 0; --i) {
                const Point at{low.x + (high.x - low.x) * i / kSteps,
                               low.y + (high.y - low.y) * j / kSteps};
                double near = std::numeric_limits<double>::infinity();
                for (const Point q : usual) {
                    const double dx = at.x - q.x, dy = at.y - q.y;
                    near = std::min(near, dx * dx + dy * dy);
                }
                others.emplace_back(near, at);
            }
        }
        std::ranges::stable_sort(others, [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        for (const auto& [distance, at] : others) {
            if (is_free(p, series, area(at))) return at;
        }
        const std::vector<Peak> all = peaks(p, series);
        double least = std::numeric_limits<double>::infinity();
        Point best = usual[0];
        for (const Point at : usual) {
            const Rect r = area(at);
            double cost = covered(p, series, r);
            for (const Peak& peak : all) {
                const auto hidden = std::ranges::count_if(
                    peak.at, [&r](Point q) {
                        return q.x >= r.x && q.x <= r.x + r.width &&
                               q.y >= r.y && q.y <= r.y + r.height;
                    });
                cost += peak.weight * (r.width + r.height) *
                        static_cast<double>(hidden) /
                        static_cast<double>(peak.at.size());
            }
            if (cost < least - 1e-6) {
                least = cost;
                best = at;
            }
        }
        return best;
    }

    void draw_panel_legend(const Panel& p, const std::vector<Series>& series,
                           const LegendOptions& o) {
        const LegendBox box = panel_legend(p, series, o);
        if (box.entries.empty()) return;
        if (o.loc == Loc::OutsideRight) {
            const Rect r = outside_legend(p, box, o.loc);
            draw_legend(box, {r.x, p.box.y + p.box.height});
            return;
        }
        if (o.loc == Loc::OutsideBelow) {
            const Rect r = outside_legend(p, box, o.loc);
            draw_legend(box, {r.x, p.box.y - p.legend_gap});
            return;
        }
        auto area = [&](Point at) {
            return Rect{at.x, at.y - box.height, box.width, box.height};
        };
        Point at = corner(p.box, box, o.loc);
        if (o.loc == Loc::Best) at = best_place(p, series, box);
        sheet_.items.emplace_back(filled(rectangle(area(at)),
                                         theme_.legend_background,
                                         "legend"));
        draw_legend(box, at);
    }
};

/// Limits around images, bars and data. Nothing is added at an edge that
/// belongs to an image or to the base of bars.
std::pair<double, double> firm_limits(const Range& firm, const Range& data,
                                      Scale scale, double margin) {
    if (scale == Scale::Log) {
        const double a = std::min(firm.low, data.low);
        const double b = std::max(firm.high, data.high);
        const double more = std::pow(b / a, margin);
        return {a < firm.low ? std::max(a / more, 1e-307) : a,
                b > firm.high ? std::min(b * more, 1e308) : b};
    }
    const double limit = 0.4 * std::numeric_limits<double>::max();
    const double low = std::max(std::min(firm.low, data.low), -limit);
    const double high = std::min(std::max(firm.high, data.high), limit);
    if (low == high) return {low, low + 1.0};  // bars without a length
    const double extra = margin * (high - low);
    return {low < firm.low ? low - extra : low,
            high > firm.high ? high + extra : high};
}

/// Whether two runs of rows or columns have one in common.
bool overlap(int first, int count, int other, int other_count) {
    return first < other + other_count && other < first + count;
}

/// The columns or rows of the grid along the page [mm]. "Before" is left or
/// above.
struct Tracks {
    std::vector<double> size, before, after;
    double start{0.0};  ///< Where the first margin begins.
    double gap{0.0};

    explicit Tracks(std::size_t n) : size(n), before(n), after(n) {}

    /// Start of the plotting area of a track.
    [[nodiscard]] double at(std::size_t k) const {
        double x = start + before[k];
        for (std::size_t i = 0; i < k; ++i) {
            x += before[i] + size[i] + after[i] + gap;
        }
        return x;
    }
    /// Length from the start of one track to the end of another.
    [[nodiscard]] double length(int first, int count) const {
        const auto a = static_cast<std::size_t>(first);
        const std::size_t b = a + static_cast<std::size_t>(count) - 1;
        return at(b) + size[b] - at(a);
    }
    void need_before(int first, double room) {
        double& b = before[static_cast<std::size_t>(first)];
        b = std::max(b, room);
    }
    void need_after(int first, int count, double room) {
        double& a = after[static_cast<std::size_t>(first + count) - 1];
        a = std::max(a, room);
    }
    /// Share @p total among margins, gaps and, by ratio, the tracks.
    /// False when nothing is left for them.
    bool distribute(double total, const std::vector<double>& ratios) {
        double rest = total - gap * static_cast<double>(size.size() - 1);
        double sum = 0.0;
        for (std::size_t i = 0; i < size.size(); ++i) {
            rest -= before[i] + after[i];
            sum += ratios.empty() ? 1.0 : ratios[i];
        }
        for (std::size_t i = 0; i < size.size(); ++i) {
            size[i] = rest * (ratios.empty() ? 1.0 : ratios[i]) / sum;
        }
        return rest > 0.0;
    }
    /// Make tracks narrower so that together they have this length.
    void shrink(int first, int count, double to) {
        const auto a = static_cast<std::size_t>(first);
        const std::size_t end = a + static_cast<std::size_t>(count);
        const double less = length(first, count) - to;
        double sum = 0.0;
        for (std::size_t i = a; i < end; ++i) sum += size[i];
        if (!(sum > less)) return;
        for (std::size_t i = a; i < end; ++i) size[i] *= (sum - less) / sum;
    }
};

Expected<void> check_text(const std::string& s, FontWeight weight,
                          const std::string& where) {
    const auto r = decode_text(s, builtin_font(weight));
    if (r) return {};
    return unexpected(Error{r.error().code, where + ": " + r.error().message});
}

std::string series_name(const Series& s, std::size_t index,
                        const std::string& panel) {
    std::string name = panel + ", series " + std::to_string(index + 1);
    if (!s.label.empty()) name += " (\"" + s.label + "\")";
    return name;
}

/// What is the same for all kinds of series.
Expected<void> check_series(const Series& s, std::size_t index,
                            const std::string& panel) {
    if (Expected<void> ok = check_text(
            s.label, FontWeight::Regular,
            panel + ", series " + std::to_string(index + 1)); !ok) {
        return ok;
    }
    const std::string at = series_name(s, index, panel);
    if (Expected<void> ok = check_text(s.text, FontWeight::Regular,
                                       at); !ok) {
        return ok;
    }
    for (const std::string& name : s.names) {
        if (Expected<void> ok = check_text(name, FontWeight::Regular,
                                           at); !ok) {
            return ok;
        }
    }
    if (s.kind == SeriesKind::Curve && s.x.size() != s.y.size()) {
        return invalid(at + ": x has " + std::to_string(s.x.size()) +
                       " values, y has " +
                       std::to_string(s.y.size()));
    }
    if (!(s.opacity >= 0.0 && s.opacity <= 1.0)) {
        return invalid(at + ": opacity must be between 0 and 1");
    }
    const double w = s.line_width_pt.value_or(1.0);
    const double m = s.marker_size_pt.value_or(1.0);
    if (!(w > 0.0) || !(m > 0.0) || !std::isfinite(w + m)) {
        return invalid(at + ": line width and marker size must be "
                            "> 0");
    }
    double sum = 0.0;
    bool bad = s.dash.pattern.size() % 2 != 0;
    for (const double d : s.dash.pattern) {
        bad = bad || !(d >= 0.0) || !std::isfinite(d);
        sum += d;
    }
    if (bad || (!s.dash.pattern.empty() && !(sum > 0.0))) {
        return invalid(at + ": a dash needs pairs of lengths >= 0");
    }
    return {};
}

/// The number of values and the opacity of an image.
Expected<void> check_values(const ImagePlot& im, const std::string& at) {
    if (im.rows < 1 || im.columns < 1 || im.rows > kMaxImageSide ||
        im.columns > kMaxImageSide ||
        std::int64_t{im.rows} * im.columns > kMaxImagePixels) {
        return invalid(at + ": rows and columns must be between 1 "
                            "and " + std::to_string(kMaxImageSide) +
                       ", with at most 2^28 values");
    }
    if (im.values.size() != static_cast<std::size_t>(im.rows) *
                                static_cast<std::size_t>(im.columns)) {
        return invalid(at + ": " + std::to_string(im.rows) +
                       " rows of " + std::to_string(im.columns) +
                       " need " +
                       std::to_string(std::int64_t{im.rows} *
                                      im.columns) +
                       " values, there are " +
                       std::to_string(im.values.size()));
    }
    if (!(im.options.opacity >= 0.0 && im.options.opacity <= 1.0)) {
        return invalid(at + ": opacity must be between 0 and 1");
    }
    return {};
}

/// The sizes of the lists of pcolormesh().
Expected<void> check_mesh(const ImagePlot& im, const std::string& at) {
    const auto rows = static_cast<std::size_t>(im.rows);
    const auto columns = static_cast<std::size_t>(im.columns);
    if (im.slanted) {
        if (rows < 2 || columns < 2) {
            return invalid(at + ": at least 2 rows and 2 columns are needed");
        }
        if (im.x.size() != rows * columns || im.y.size() != rows * columns) {
            return invalid(at + ": as many x and y as values are needed");
        }
        return {};
    }
    const bool centres = im.x.size() == columns && im.y.size() == rows;
    const bool edges = im.x.size() == columns + 1 && im.y.size() == rows + 1;
    if (!centres && !edges) {
        return invalid(at + ": x and y must be the centres of all columns "
                            "and rows, or their edges, one more of each");
    }
    return {};
}

Expected<void> check_axis(const AxisSettings& axis, const std::string& at) {
    if (Expected<void> ok =
            check_text(axis.label, FontWeight::Regular, at); !ok) {
        return ok;
    }
    for (const std::string& s : axis.tick_labels) {
        if (Expected<void> ok =
                check_text(s, FontWeight::Regular, at); !ok) {
            return ok;
        }
    }
    if (axis.limits) {
        const auto [u, v] = *axis.limits;
        if (!std::isfinite(u) || !std::isfinite(v) || u == v ||
            !std::isfinite(v - u)) {
            return invalid(at + ": limits must be two different "
                                "finite numbers");
        }
        if (std::abs(v - u) <=
            1e-12 * std::max(std::abs(u), std::abs(v))) {
            return invalid(at + ": limits are too close together");
        }
        if (axis.scale == Scale::Log && !(u > 0.0 && v > 0.0)) {
            return invalid(at + ": limits of a log axis must be > 0");
        }
    }
    if (axis.ticks) {
        if (!axis.tick_labels.empty() &&
            axis.tick_labels.size() != axis.ticks->size()) {
            return invalid(at + ": as many tick labels as ticks are "
                                "needed");
        }
        for (const double v : *axis.ticks) {
            if (!std::isfinite(v)) {
                return invalid(at + ": a tick is not a finite number");
            }
        }
    }
    return {};
}

Expected<void> check_colorbar(const ColorbarOptions& c,
                              const std::string& at) {
    if (Expected<void> ok = check_text(c.label, FontWeight::Regular,
                                       at); !ok) {
        return ok;
    }
    for (const std::string& s : c.tick_labels) {
        if (Expected<void> ok = check_text(s, FontWeight::Regular,
                                           at); !ok) {
            return ok;
        }
    }
    const std::vector<double> ticks =
        c.ticks.value_or(std::vector<double>{});
    if (!c.tick_labels.empty() &&
        c.tick_labels.size() != ticks.size()) {
        return invalid(at + ": as many tick labels as ticks are "
                            "needed");
    }
    for (const double v : ticks) {
        if (!std::isfinite(v)) {
            return invalid(at + ": a tick is not a finite number");
        }
    }
    return {};
}

}  // namespace

Expected<Sheet> FigureLayout::run(const Figure& figure) {
    const Figure::Data& f = *figure.data_;
    const FigureOptions& o = f.options;
    const Theme& theme = o.theme;
    if (!(o.width_mm > 0.0) || !(o.height_mm > 0.0) ||
        o.width_mm > 10000.0 || o.height_mm > 10000.0) {
        return invalid("the figure size must be between 0 and 10000 mm");
    }
    if (f.bad_grid) {
        return invalid("all panels of a figure must use the same grid of "
                       "rows and columns, and an index inside it");
    }
    for (const auto& [ratios, count, name] :
         {std::tuple{&f.share.width_ratios, f.columns, "width_ratios"},
          std::tuple{&f.share.height_ratios, f.rows, "height_ratios"}}) {
        if (ratios->empty()) continue;
        if (ratios->size() != static_cast<std::size_t>(count)) {
            return invalid(std::string(name) + ": " + std::to_string(count) +
                           " values are needed, there are " +
                           std::to_string(ratios->size()));
        }
        for (const double v : *ratios) {
            if (!(v > 0.0) || !std::isfinite(v)) {
                return invalid(std::string(name) + " must be > 0");
            }
        }
    }
    std::vector<Cell> cells;
    for (const auto& a : f.axes) cells.push_back(a->data_->cell);
    for (const auto& a : f.polar) cells.push_back(a->plot_->cell);
    for (const auto& a : f.space) cells.push_back(a->plot_->cell);
    for (const auto& [cell, values] : f.readouts) cells.push_back(cell);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const Cell& c = cells[i];
        const std::string name = "the cell in row " + std::to_string(c.row) +
                                 ", column " + std::to_string(c.column);
        if (c.row < 0 || c.column < 0 || c.row_span < 1 ||
            c.column_span < 1 || c.row >= f.rows || c.column >= f.columns ||
            c.row_span > f.rows - c.row ||
            c.column_span > f.columns - c.column) {
            return invalid(name + " is not inside the grid of " +
                           std::to_string(f.rows) + " rows and " +
                           std::to_string(f.columns) +
                           " columns (see gridspec())");
        }
        for (std::size_t k = 0; k < i; ++k) {
            if (overlap(c.row, c.row_span, cells[k].row, cells[k].row_span) &&
                overlap(c.column, c.column_span, cells[k].column,
                        cells[k].column_span)) {
                return invalid(name + " is used twice");
            }
        }
    }
    for (const auto& [cell, values] : f.readouts) {
        for (const Readout& r : values) {
            for (const auto& [text, weight] :
                 {std::pair{&r.name, FontWeight::Regular},
                  std::pair{&r.value, FontWeight::Bold}}) {
                if (Expected<void> ok = check_text(*text, weight, "read-out");
                    !ok) {
                    return unexpected(ok.error());
                }
            }
        }
    }
    if (theme.cycle.empty()) return invalid("the theme has no colours");
    for (const double v :
         {theme.title_size_pt, theme.suptitle_size_pt, theme.note_size_pt,
          theme.marker_edge_width_pt, theme.label_size_pt, theme.tick_size_pt,
          theme.legend_size_pt, theme.readout_name_size_pt,
          theme.readout_value_size_pt, theme.line_width_pt, theme.marker_size_pt,
          theme.frame_width_pt, theme.grid_width_pt}) {
        if (!std::isfinite(v) || !(v > 0.0)) {
            return invalid("font sizes and widths of the theme must be > 0");
        }
    }

    // 1. Check the input.
    auto number = [&](const auto& a) {
        return std::to_string(a.cell.row * f.columns + a.cell.column + 1);
    };
    auto panel_name = [&](const auto& a) {
        std::string s = "panel " + number(a);
        if (!a.title.empty()) s += " (\"" + a.title + "\")";
        return s;
    };
    auto check_entries = [&](const std::vector<LegendEntry>& entries,
                             const std::string& where) -> Expected<void> {
        for (const LegendEntry& e : entries) {
            const double w = e.line_width_pt.value_or(1.0);
            const double m = e.marker_size_pt.value_or(1.0);
            if (!(w > 0.0) || !(m > 0.0) || !std::isfinite(w + m)) {
                return invalid(where + ": legend sizes must be > 0");
            }
            if (Expected<void> ok = check_text(e.label, FontWeight::Regular,
                                               where + ", legend"); !ok) {
                return ok;
            }
        }
        return {};
    };
    for (const auto& axes : f.axes) {
        const Axes::Data& a = *axes->data_;
        const std::string where = panel_name(a);
        if (Expected<void> ok = check_text(a.title, FontWeight::Bold,
                                           "panel " + number(a) +
                                               ", title");
            !ok) {
            return unexpected(ok.error());
        }
        for (const auto& [axis, name] :
             {std::pair{&a.x, "x axis"}, std::pair{&a.y, "y axis"}}) {
            if (Expected<void> ok = check_axis(*axis, where + ", " + name);
                !ok) {
                return unexpected(ok.error());
            }
        }
        for (std::size_t i = 0; i < a.series.size(); ++i) {
            const Series& s = a.series[i];
            if (Expected<void> ok = check_series(s, i, where); !ok) {
                return unexpected(ok.error());
            }
            const std::string at = series_name(s, i, where);
            if (s.kind == SeriesKind::Rule &&
                !std::isfinite(s.horizontal ? s.y[0] : s.x[0])) {
                return invalid(at + ": the place of the line is not a finite "
                                    "number");
            }
            if (s.kind == SeriesKind::Band) {
                const std::vector<double>& ends = s.horizontal ? s.y : s.x;
                if (std::isnan(ends[0]) || std::isnan(ends[1]) ||
                    (std::isinf(ends[0]) && ends[0] == ends[1])) {
                    return invalid(at + ": the ends of a band must be two "
                                        "numbers, or infinite on opposite "
                                        "sides");
                }
            }
            if (s.kind == SeriesKind::Bars) {
                if ((s.horizontal ? a.y : a.x).scale == Scale::Log) {
                    return invalid(at + ": bars need a linear axis along "
                                        "their positions");
                }
                if (s.stacked && (s.horizontal ? a.x : a.y).scale ==
                                     Scale::Log) {
                    return invalid(at + ": stacked bars need a linear axis");
                }
            }
        }
        for (std::size_t i = 0; i < a.images.size(); ++i) {
            const ImagePlot& im = a.images[i];
            const std::string at = where + ", image " + std::to_string(i + 1);
            if (Expected<void> ok = check_values(im, at); !ok) {
                return unexpected(ok.error());
            }
            if (im.mesh) {
                if (Expected<void> ok = check_mesh(im, at); !ok) {
                    return unexpected(ok.error());
                }
                continue;
            }
            const Extent e = im.extent();
            for (const double d : {e.right - e.left, e.top - e.bottom}) {
                if (!std::isfinite(d) || d == 0.0) {
                    return invalid(at + ": the extent needs finite edges "
                                        "that differ");
                }
            }
            if (a.x.scale == Scale::Log || a.y.scale == Scale::Log) {
                return invalid(at + ": imshow() needs linear axes; use "
                                    "pcolormesh(), or for colours on a log "
                                    "scale Scaling::Log");
            }
        }
        if (a.colorbar) {
            const ColorbarOptions& c = *a.colorbar;
            const std::string at = where + ", colour bar";
            if (a.images.empty()) {
                return invalid(at + ": the panel has no image");
            }
            if (Expected<void> ok = check_colorbar(c, at); !ok) {
                return unexpected(ok.error());
            }
        }
        if (a.legend) {
            if (Expected<void> ok = check_entries(a.legend->entries, where);
                !ok) {
                return unexpected(ok.error());
            }
            if (Expected<void> ok =
                    check_text(a.legend->title, FontWeight::Bold,
                               where + ", legend title"); !ok) {
                return unexpected(ok.error());
            }
        }
    }
    for (const auto& axes : f.polar) {
        const PolarPlot& a = *axes->plot_;
        const std::string where = panel_name(a);
        std::vector<std::tuple<const std::string*, FontWeight, const char*>>
            all{{&a.title, FontWeight::Bold, ", title"}};
        for (const std::string& t : a.r.tick_labels) {
            all.emplace_back(&t, FontWeight::Regular, ", radius");
        }
        for (const std::string& t : a.angle_labels) {
            all.emplace_back(&t, FontWeight::Regular, ", angle");
        }
        if (a.legend) {
            all.emplace_back(&a.legend->title, FontWeight::Bold,
                             ", legend title");
        }
        for (const auto& [text, weight, name] : all) {
            if (Expected<void> ok = check_text(
                    *text, weight, "panel " + number(a) + name); !ok) {
                return unexpected(ok.error());
            }
        }
        for (std::size_t i = 0; i < a.series.size(); ++i) {
            if (Expected<void> ok = check_series(a.series[i], i, where);
                !ok) {
                return unexpected(ok.error());
            }
        }
        for (std::size_t i = 0; i < a.images.size(); ++i) {
            const ImagePlot& im = a.images[i];
            const std::string at = where + ", image " + std::to_string(i + 1);
            if (Expected<void> ok = check_values(im, at); !ok) {
                return unexpected(ok.error());
            }
        }
        if (a.legend) {
            if (Expected<void> ok = check_entries(a.legend->entries, where);
                !ok) {
                return unexpected(ok.error());
            }
        }
    }
    for (const auto& axes : f.space) {
        const SpacePlot& a = *axes->plot_;
        const std::string where = panel_name(a);
        if (Expected<void> ok = check_text(a.title, FontWeight::Bold,
                                           "panel " + number(a) + ", title");
            !ok) {
            return unexpected(ok.error());
        }
        for (std::size_t i = 0; i < 3; ++i) {
            const std::string at =
                where + ", " + static_cast<char>('x' + i) + " axis";
            if (Expected<void> ok = check_axis(a.axes[i], at); !ok) {
                return unexpected(ok.error());
            }
        }
        if (a.colorbar) {
            const std::string at = where + ", colour bar";
            if (a.surfaces.empty()) {
                return invalid(at + ": the panel has no surface");
            }
            if (Expected<void> ok = check_colorbar(*a.colorbar, at); !ok) {
                return unexpected(ok.error());
            }
        }
    }
    if (f.legend) {
        if (Expected<void> ok = check_entries(f.legend->entries, "figure");
            !ok) {
            return unexpected(ok.error());
        }
        if (Expected<void> ok = check_text(f.legend->title, FontWeight::Bold,
                                           "figure, legend title"); !ok) {
            return unexpected(ok.error());
        }
    }

    // The title and the note, broken into lines as wide as the page.
    const double edge = theme.edge_pad_pt * kMmPerPt;
    const double title_size = theme.suptitle_size_pt * kMmPerPt;
    const double note_size = theme.note_size_pt * kMmPerPt;
    std::vector<std::string> title = split_lines(f.suptitle);
    std::vector<std::string> note = split_lines(f.note);
    for (const std::string& s : title) {
        if (Expected<void> ok = check_text(s, FontWeight::Bold,
                                           "figure title"); !ok) {
            return unexpected(ok.error());
        }
    }
    for (const std::string& s : note) {
        if (Expected<void> ok = check_text(s, FontWeight::Regular, "note");
            !ok) {
            return unexpected(ok.error());
        }
    }
    title = wrap_lines(title, title_size, FontWeight::Bold,
                       o.width_mm - 2.0 * edge);
    note = wrap_lines(note, note_size, FontWeight::Regular,
                      o.width_mm - 2.0 * edge);
    // The title takes its height from the panels; the note makes the page
    // higher.
    const double head =
        title.empty() ? 0.0
                      : capital(title_size) +
                            kLineStep * title_size *
                                static_cast<double>(title.size() - 1) +
                            theme.suptitle_pad_pt * kMmPerPt;
    const double foot =
        note.empty() ? 0.0
                     : theme.note_pad_pt * kMmPerPt + capital(note_size) +
                           kLineStep * note_size *
                               static_cast<double>(note.size() - 1) +
                           kDescent * note_size;
    const double page_height = o.height_mm + foot;

    Layout lay(o);
    lay.sheet_.width_mm = o.width_mm;
    lay.sheet_.height_mm = page_height;
    lay.sheet_.items.emplace_back(
        filled(rectangle({0.0, 0.0, o.width_mm, page_height}),
               theme.background, "background"));

    // 2. Colours and limits.
    const std::size_t n = f.axes.size();
    std::vector<Panel> panels(n);
    for (std::size_t i = 0; i < n; ++i) {
        const Axes::Data& a = *f.axes[i]->data_;
        std::size_t next = 0;
        for (const Series& s : a.series) {
            const bool filled_too =
                std::ranges::count_if(a.series, [](const Series& other) {
                    return other.kind == SeriesKind::Histogram &&
                           !other.outline;
                }) > 1;
            const double opacity =
                !s.own_opacity && !s.outline && filled_too ? 0.6 : s.opacity;
            Color c = theme.muted;
            if (s.color) {
                c = *s.color;
            } else if (s.kind != SeriesKind::Rule &&
                       s.kind != SeriesKind::Band) {
                c = theme.cycle[next++ % theme.cycle.size()];
            }
            panels[i].colors.push_back(with_opacity(c, opacity));
        }
        auto bars = place_bars(a.series);
        if (!bars) {
            return invalid(panel_name(a) + ", " + bars.error().message);
        }
        panels[i].bars = std::move(*bars);
        for (std::size_t k = 0; k < a.images.size(); ++k) {
            const ImagePlot& im = a.images[k];
            auto mapper = detail::ColorMapper::make(
                im.values, im.options.cmap.value_or(theme.colormap),
                im.options.scale);
            if (!mapper) {
                return unexpected(Error{mapper.error().code,
                                        panel_name(a) + ", image " +
                                            std::to_string(k + 1) + ": " +
                                            mapper.error().message});
            }
            panels[i].mappers.push_back(*mapper);
            panels[i].meshes.emplace_back();
            if (!im.mesh) continue;
            auto mesh = detail::make_mesh(im, a.x.scale, a.y.scale);
            if (!mesh) {
                return invalid(panel_name(a) + ", image " +
                               std::to_string(k + 1) + ": " +
                               mesh.error().message);
            }
            panels[i].meshes.back() = std::move(*mesh);
        }
        if (a.colorbar) {
            const ImageOptions& im = a.images.back().options;
            panels[i].bar.emplace(Bar{panels[i].mappers.back(),
                                      im.cmap.value_or(theme.colormap),
                                      im.scale, im.opacity});
        }
        panels[i].x.whole = panels[i].y.whole =
            !a.images.empty() &&
            std::ranges::none_of(a.images, [](const ImagePlot& im) {
                return im.mesh || im.options.extent.has_value();
            });
        panels[i].x.scale = a.x.scale;
        panels[i].y.scale = a.y.scale;
    }
    // Panels that share an axis form a group; `group[i]` is its first one.
    std::array<std::vector<std::size_t>, 2> groups;
    // Where the ticks set by the user come from.
    std::array<std::vector<const AxisSettings*>, 2> tick_settings;
    for (const bool horizontal : {true, false}) {
        std::vector<std::size_t>& group = groups[horizontal ? 0 : 1];
        auto settings = [&](std::size_t i) -> const AxisSettings& {
            const Axes::Data& a = *f.axes[i]->data_;
            return horizontal ? a.x : a.y;
        };
        for (std::size_t i = 0; i < n; ++i) group.push_back(i);
        auto join = [&group](std::size_t i, std::size_t k) {
            const std::size_t a = std::min(group[i], group[k]);
            const std::size_t b = std::max(group[i], group[k]);
            std::replace(group.begin(), group.end(), b, a);
        };
        for (std::size_t i = 0; i < n; ++i) {
            const Axes::Data& a = *f.axes[i]->data_;
            if (horizontal ? f.share.share_x : f.share.share_y) join(0, i);
            const Axes* with = horizontal ? a.share_x : a.share_y;
            if (with == nullptr) continue;
            const auto it = std::ranges::find_if(
                f.axes, [with](const auto& p) { return p.get() == with; });
            if (it == f.axes.end()) {
                return invalid(panel_name(a) + ": it shares an axis with a "
                                               "panel of another figure");
            }
            join(i, static_cast<std::size_t>(it - f.axes.begin()));
        }

        for (std::size_t g = 0; g < n; ++g) {
            if (group[g] != g) continue;
            // `firm`: no space is added at its ends.
            Range data, images, firm;
            bool turned = false, whole = false, linear = false;
            const std::vector<std::string>* names = nullptr;
            const AxisSettings* ticks = nullptr;
            std::optional<std::pair<double, double>> set;
            for (std::size_t i = g; i < n; ++i) {
                if (group[i] != g) continue;
                const AxisSettings& mine = settings(i);
                if (mine.scale != settings(g).scale) {
                    return invalid("panels that share an axis need the same "
                                   "scale on it");
                }
                if (mine.limits) set = mine.limits;
                if (mine.ticks && ticks == nullptr) ticks = &mine;
                whole = whole || (horizontal ? panels[i].x : panels[i].y).whole;
                const std::vector<ImagePlot>& all = f.axes[i]->data_->images;
                for (std::size_t k = 0; k < all.size(); ++k) {
                    Extent e;
                    if (const auto& mesh = panels[i].meshes[k]) {
                        e = {mesh->left, mesh->right, mesh->bottom, mesh->top};
                    } else {
                        e = all[k].extent();
                        linear = true;
                    }
                    const double a = horizontal ? e.left : e.bottom;
                    const double b = horizontal ? e.right : e.top;
                    if (images.empty()) turned = a > b;
                    images.add(a, Scale::Linear);
                    images.add(b, Scale::Linear);
                }
                const BarPlan& bars = panels[i].bars;
                for (std::size_t k = 0; k < bars.blocks.size(); ++k) {
                    const Series& s = f.axes[i]->data_->series[k];
                    const bool along = s.horizontal != horizontal;
                    if (s.kind == SeriesKind::Rule && along) {
                        data.add(horizontal ? s.x[0] : s.y[0], mine.scale);
                    }
                    if (s.kind == SeriesKind::Band && along) {
                        // An open end leaves the limits alone.
                        const auto& ends = horizontal ? s.x : s.y;
                        Range both;
                        both.add(ends[0], mine.scale);
                        if (both.empty()) continue;
                        both = {};
                        both.add(ends[1], mine.scale);
                        if (both.empty()) continue;
                        data.add(ends[0], mine.scale);
                        data.add(ends[1], mine.scale);
                    }
                    if (s.kind == SeriesKind::Bars && along &&
                        !s.names.empty()) {
                        if (names != nullptr && *names != s.names) {
                            return invalid("panels that share an axis need "
                                           "the same names of bars on it");
                        }
                        names = &s.names;
                        turned = s.horizontal;
                    }
                    if (s.kind != SeriesKind::Bars &&
                        s.kind != SeriesKind::Histogram) {
                        continue;
                    }
                    if (along && s.kind == SeriesKind::Bars) {
                        firm.add(bars.low, Scale::Linear);
                        firm.add(bars.high, Scale::Linear);
                        continue;
                    }
                    if (!along && mine.scale == Scale::Linear) {
                        firm.add(0.0, Scale::Linear);
                    }
                    for (const Block& b : bars.blocks[k]) {
                        data.add(along ? b.low : b.from, mine.scale);
                        data.add(along ? b.high : b.to, mine.scale);
                        // The shortest bar on a log axis has a length too.
                        if (!along && mine.scale == Scale::Log) {
                            data.add(0.5 * b.to, mine.scale);
                        }
                    }
                }
                for (const Series& s : f.axes[i]->data_->series) {
                    if (s.kind != SeriesKind::Curve) continue;
                    const auto& v = horizontal ? s.x : s.y;
                    const auto& other = horizontal ? s.y : s.x;
                    for (std::size_t k = 0; k < v.size(); ++k) {
                        if (std::isfinite(other[k])) data.add(v[k], mine.scale);
                    }
                }
            }
            if (linear && settings(g).scale == Scale::Log) {
                return invalid("an axis shared with imshow() must be linear");
            }
            if (!images.empty()) {
                firm.add(images.low, Scale::Linear);
                firm.add(images.high, Scale::Linear);
            }
            auto limits =
                firm.empty()
                    ? automatic_limits(data, settings(g).scale,
                                       theme.data_margin)
                    : firm_limits(firm, data, settings(g).scale,
                                  theme.data_margin);
            if (turned) std::swap(limits.first, limits.second);
            if (set) limits = *set;
            for (std::size_t i = g; i < n; ++i) {
                if (group[i] != g) continue;
                Axis& axis = horizontal ? panels[i].x : panels[i].y;
                axis.first = limits.first;
                axis.last = limits.second;
                axis.whole = whole;
                axis.names = names;
            }
            for (std::size_t i = g; i < n; ++i) {
                if (group[i] != g) continue;
                // Numbers only where no other panel of the group is below
                // or, for y, at the left.
                const Cell& c = f.axes[i]->data_->cell;
                for (std::size_t k = g; k < n; ++k) {
                    if (group[k] != g || k == i) continue;
                    const Cell& d = f.axes[k]->data_->cell;
                    if (horizontal ? d.row > c.row &&
                                         overlap(c.column, c.column_span,
                                                 d.column, d.column_span)
                                   : d.column < c.column &&
                                         overlap(c.row, c.row_span, d.row,
                                                 d.row_span)) {
                        (horizontal ? panels[i].x : panels[i].y).numbers =
                            false;
                    }
                }
            }
            tick_settings[horizontal ? 0 : 1].resize(n);
            for (std::size_t i = g; i < n; ++i) {
                if (group[i] != g) continue;
                tick_settings[horizontal ? 0 : 1][i] =
                    settings(i).ticks || ticks == nullptr ? &settings(i)
                                                          : ticks;
            }
        }
    }

    std::vector<PolarLayout> polar;
    for (const auto& axes : f.polar) {
        polar.emplace_back(*axes->plot_, lay);
        if (Expected<void> ok = polar.back().check(); !ok) {
            return invalid(panel_name(*axes->plot_) + ": " +
                           ok.error().message);
        }
    }

    std::vector<SpaceLayout> space;
    for (const auto& axes : f.space) {
        auto made = SpaceLayout::make(*axes->plot_, lay);
        if (!made) {
            return unexpected(Error{made.error().code,
                                    panel_name(*axes->plot_) + ", " +
                                        made.error().message});
        }
        space.push_back(std::move(*made));
    }

    // 3. The legend below the panels takes its height from the page.
    LegendBox below;
    double lowest = edge;
    if (f.legend) {
        std::vector<Entry> entries =
            lay.by_hand(f.legend->entries, f.legend->marker_scale);
        if (entries.empty()) {
            for (std::size_t i = 0; i < n; ++i) {
                lay.from_series(f.axes[i]->data_->series, panels[i].colors,
                                f.legend->marker_scale, entries);
            }
            for (std::size_t i = 0; i < polar.size(); ++i) {
                lay.from_series(f.polar[i]->plot_->series, polar[i].colors(),
                                f.legend->marker_scale, entries);
            }
        }
        if (!entries.empty()) {
            int columns = f.legend->columns;
            if (columns <= 0) {
                columns = static_cast<int>(entries.size());
                while (columns > 1 && lay.legend_box(entries, columns, "").width >
                                          o.width_mm - 2.0 * edge) {
                    --columns;
                }
            }
            below = lay.legend_box(std::move(entries), columns,
                                   f.legend->title);
            if (below.width > o.width_mm) {
                return invalid("the legend of the figure is wider than the "
                               "page; make the page wider, the labels "
                               "shorter or the columns fewer");
            }
            lowest = edge + below.height;
        }
    }

    // 4. Panel sizes: the room for numbers and labels depends on the ticks,
    // and those depend on the size, so repeat. The last round only
    // measures: labels always have the room they need.
    Tracks columns(static_cast<std::size_t>(std::max(f.columns, 1)));
    Tracks rows(static_cast<std::size_t>(std::max(f.rows, 1)));
    columns.gap = rows.gap = theme.panel_gap_pt * kMmPerPt;
    auto cell_box = [&](const Cell& c) {
        const double w = columns.length(c.column, c.column_span);
        const double h = rows.length(c.row, c.row_span);
        return Rect{columns.at(static_cast<std::size_t>(c.column)),
                    page_height - rows.at(static_cast<std::size_t>(c.row)) - h,
                    w, h};
    };
    // Size of an equally scaled panel inside its cell.
    auto fitted = [](const Panel& p, const Rect& b) {
        const double unit =
            std::min(b.width / p.x.extent(), b.height / p.y.extent());
        return PageSize{unit * p.x.extent(), unit * p.y.extent()};
    };
    std::vector<Rect> readout_boxes(f.readouts.size());
    const bool empty =
        n == 0 && polar.empty() && space.empty() && f.readouts.empty();
    // The sizes for the present number of columns in the legends.
    auto size_panels = [&]() -> Expected<void> {
        for (Tracks* t : {&columns, &rows}) {
            std::ranges::fill(t->before, 0.0);
            std::ranges::fill(t->after, 0.0);
            t->start = 0.0;
        }
        (void)columns.distribute(0.8 * o.width_mm, f.share.width_ratios);
        (void)rows.distribute(0.8 * o.height_mm, f.share.height_ratios);
        for (std::size_t i = 0; i < n; ++i) {
            panels[i].box = cell_box(f.axes[i]->data_->cell);
        }
        for (std::size_t i = 0; i < polar.size(); ++i) {
            (void)polar[i].place(cell_box(f.polar[i]->plot_->cell));
        }
        for (std::size_t i = 0; i < f.readouts.size(); ++i) {
            readout_boxes[i] = cell_box(f.readouts[i].first);
        }
        int rounds = 5;
        for (int round = 0; round < rounds && !empty; ++round) {
            for (Tracks* t : {&columns, &rows}) {
                std::ranges::fill(t->before, 0.0);
                std::ranges::fill(t->after, 0.0);
                t->start = edge;
            }
            rows.start = edge + head;
            for (std::size_t i = 0; i < n; ++i) {
                const Axes::Data& a = *f.axes[i]->data_;
                Panel& p = panels[i];
                if (round + 1 < rounds) {
                    lay.make_ticks(p.x, *tick_settings[0][i], p.box.width,
                                   true);
                    lay.make_ticks(p.y, *tick_settings[1][i], p.box.height,
                                   false);
                    if (p.bar) {
                        make_bar_ticks(*p.bar, *a.colorbar, theme,
                                       p.box.height);
                    }
                }
                lay.measure(p, a.x, a.y, a.title);
                if (p.bar) {
                    const Margins m = bar_margins(*p.bar, *a.colorbar, theme,
                                                  p.box.height);
                    p.margins.right = std::max(p.margins.right, m.right);
                    p.margins.top = std::max(p.margins.top, m.top);
                    p.margins.bottom = std::max(p.margins.bottom, m.bottom);
                }
                if (a.legend && (a.legend->loc == Loc::OutsideRight ||
                                 a.legend->loc == Loc::OutsideBelow)) {
                    lay.measure_legend(p, a.series, *a.legend);
                    // Such a legend pushes the rows apart step by step.
                    if (a.legend->loc == Loc::OutsideRight && p.tall_legend) {
                        rounds = 20;
                    }
                }
                columns.need_before(a.cell.column, p.margins.left);
                columns.need_after(a.cell.column, a.cell.column_span,
                                   p.margins.right);
                rows.need_before(a.cell.row, p.margins.top);
                rows.need_after(a.cell.row, a.cell.row_span, p.margins.bottom);
            }
            for (std::size_t i = 0; i < polar.size(); ++i) {
                if (round + 1 < rounds) polar[i].make_ticks();
                const Margins m = polar[i].measure();
                const Cell& c = f.polar[i]->plot_->cell;
                columns.need_before(c.column, m.left);
                columns.need_after(c.column, c.column_span, m.right);
                rows.need_before(c.row, m.top);
                rows.need_after(c.row, c.row_span, m.bottom);
            }
            for (std::size_t i = 0; i < space.size(); ++i) {
                rows.need_before(f.space[i]->plot_->cell.row, space[i].top());
            }
            for (std::size_t i = 0; i < f.readouts.size(); ++i) {
                const auto& [cell, values] = f.readouts[i];
                const PageSize size = lay.readout_size(values);
                columns.need_after(cell.column, cell.column_span,
                                   size.width_mm - readout_boxes[i].width);
                rows.need_after(cell.row, cell.row_span,
                                size.height_mm - readout_boxes[i].height);
            }
            const double width = o.width_mm - 2.0 * edge;
            const double height = o.height_mm - edge - head - lowest;
            const Unexpected<Error> too_small =
                invalid("the figure is too small for its labels; make it "
                        "larger or the text smaller");
            if (!columns.distribute(width, f.share.width_ratios) ||
                !rows.distribute(height, f.share.height_ratios)) {
                return too_small;
            }
            // Where another panel follows the width or height of an equally
            // scaled one, the whole column or row gets that size.
            for (const bool horizontal : {true, false}) {
                Tracks& tracks = horizontal ? columns : rows;
                const std::vector<std::size_t>& group =
                    groups[horizontal ? 0 : 1];
                auto run = [&](std::size_t i) {
                    const Cell& c = f.axes[i]->data_->cell;
                    return horizontal ? std::pair{c.column, c.column_span}
                                      : std::pair{c.row, c.row_span};
                };
                std::map<std::pair<int, int>, double> wanted;
                for (std::size_t i = 0; i < n; ++i) {
                    if (!f.axes[i]->data_->equal()) continue;
                    bool followed = false;
                    for (std::size_t k = 0; k < n; ++k) {
                        followed = followed ||
                                   (k != i && group[k] == group[i] &&
                                    run(k) == run(i) &&
                                    !f.axes[k]->data_->equal());
                    }
                    if (!followed) continue;
                    const PageSize size =
                        fitted(panels[i], cell_box(f.axes[i]->data_->cell));
                    double& w = wanted[run(i)];
                    w = std::max(w, horizontal ? size.width_mm
                                               : size.height_mm);
                }
                for (const auto& [where, size] : wanted) {
                    tracks.shrink(where.first, where.second, size);
                }
                // Keep the panels in the middle of the page.
                const int all = static_cast<int>(tracks.size.size());
                const double used = tracks.before.front() +
                                    tracks.length(0, all) + tracks.after.back();
                tracks.start =
                    edge + (horizontal ? 0.0 : head) +
                    0.5 * ((horizontal ? width : height) - used);
            }
            for (std::size_t i = 0; i < n; ++i) {
                Panel& p = panels[i];
                const Axes::Data& a = *f.axes[i]->data_;
                Rect b = cell_box(a.cell);
                if (!(b.width >= kMinPanel) || !(b.height >= kMinPanel)) {
                    return too_small;
                }
                if (a.equal()) {
                    const PageSize s = fitted(p, b);
                    b = {b.x + 0.5 * (b.width - s.width_mm),
                         b.y + 0.5 * (b.height - s.height_mm), s.width_mm,
                         s.height_mm};
                    if (!(b.width >= kMinPanel) || !(b.height >= kMinPanel)) {
                        return invalid(panel_name(a) +
                                       ": equal scaling leaves less than 2 mm; "
                                       "the ranges of x and y differ too much. "
                                       "Use Aspect::Auto to fill the panel");
                    }
                }
                p.box = b;
            }
            for (std::size_t i = 0; i < polar.size(); ++i) {
                if (!polar[i].place(cell_box(f.polar[i]->plot_->cell))) {
                    return too_small;
                }
            }
            for (std::size_t i = 0; i < f.readouts.size(); ++i) {
                readout_boxes[i] = cell_box(f.readouts[i].first);
            }
        }
        return {};
    };

    // Legends must stay on the page. Those beside a panel get more columns
    // when they are too high for it.
    const double tolerance = 0.5 * edge;
    const double page_room = o.height_mm - edge - head - lowest;
    // Room from a panel to the page's edges and to the row below it.
    auto too_far = [&](const Rect& r, const Cell& c) {
        const Rect cell = cell_box(c);
        const int last = c.row + c.row_span;
        const double under =
            last == f.rows
                ? foot + lowest - tolerance
                : cell.y - rows.after[static_cast<std::size_t>(last) - 1] -
                      rows.gap;
        return r.x < tolerance ||
               r.x + r.width > o.width_mm - tolerance || r.y < under;
    };
    auto legend_error = [](const std::string& panel, const char* problem) {
        return invalid(panel + ": the legend " + problem +
                       "; make the figure larger, the text smaller or the "
                       "labels shorter, or choose other columns or another "
                       "place");
    };
    std::string crowded;  // the first panel with a legend that is too high
    for (;;) {
        const Expected<void> sized = size_panels();
        bool again = false;
        // One legend beside a panel; it gets one more column.
        auto look = [&](const std::string& name, bool cut, double width,
                        int& legend_columns, bool own,
                        std::size_t entries) -> bool {
            const bool narrow =
                legend_columns > 1 && width < kMinBesideLegend;
            if (sized && !cut && !narrow) return true;
            if (crowded.empty() && (cut || narrow)) crowded = name;
            if (own || narrow ||
                static_cast<std::size_t>(legend_columns) >= entries) {
                return false;
            }
            ++legend_columns;
            again = true;
            return true;
        };
        bool good = true;
        for (std::size_t i = 0; i < n; ++i) {
            const Axes::Data& a = *f.axes[i]->data_;
            if (!a.legend || a.legend->loc != Loc::OutsideRight) continue;
            Panel& p = panels[i];
            const LegendBox box = lay.panel_legend(p, a.series, *a.legend);
            if (box.entries.empty()) continue;
            const bool cut =
                sized ? too_far(Layout::outside_legend(p, box, a.legend->loc),
                                a.cell)
                      : box.height > page_room - p.margins.top;
            good = look(panel_name(a), cut, p.box.width, p.legend_columns,
                        a.legend->columns > 0, box.entries.size()) && good;
        }
        for (std::size_t i = 0; i < polar.size(); ++i) {
            const PolarPlot& a = *f.polar[i]->plot_;
            if (!a.legend || a.legend->loc != Loc::OutsideRight) continue;
            const LegendBox box = polar[i].legend_box();
            if (box.entries.empty()) continue;
            const bool cut = sized
                                 ? too_far(polar[i].outside_legend(box), a.cell)
                                 : box.height > page_room;
            good = look(panel_name(a), cut, polar[i].size(),
                        polar[i].legend_columns, a.legend->columns > 0,
                        box.entries.size()) && good;
        }
        if (again && good) continue;
        if (!crowded.empty() && (!good || !sized)) {
            return legend_error(crowded, "beside it is too high");
        }
        if (!sized) return unexpected(sized.error());
        break;
    }
    for (std::size_t i = 0; i < n; ++i) {
        const Axes::Data& a = *f.axes[i]->data_;
        if (!a.legend || a.legend->loc == Loc::OutsideRight) continue;
        const Panel& p = panels[i];
        const LegendBox box = lay.panel_legend(p, a.series, *a.legend);
        if (box.entries.empty()) continue;
        if (a.legend->loc == Loc::OutsideBelow) {
            if (too_far(Layout::outside_legend(p, box, a.legend->loc),
                        a.cell)) {
                return legend_error(panel_name(a),
                                    "below it is larger than the page");
            }
        } else if (box.width > p.box.width || box.height > p.box.height) {
            return legend_error(panel_name(a),
                                "is larger than the panel it stands in");
        }
    }
    for (std::size_t i = 0; i < polar.size(); ++i) {
        const PolarPlot& a = *f.polar[i]->plot_;
        if (!a.legend || a.legend->loc == Loc::OutsideRight) continue;
        const LegendBox box = polar[i].legend_box();
        if (box.entries.empty()) continue;
        if (a.legend->loc == Loc::Best ||
            a.legend->loc == Loc::OutsideBelow) {
            if (too_far(polar[i].outside_legend(box), a.cell)) {
                return legend_error(panel_name(a),
                                    "below it is larger than the page");
            }
        } else if (std::max(box.width, box.height) > polar[i].size()) {
            return legend_error(panel_name(a),
                                "is larger than the panel it stands in");
        }
    }

    for (std::size_t i = 0; i < space.size(); ++i) {
        if (!space[i].place(cell_box(f.space[i]->plot_->cell))) {
            return invalid(panel_name(*f.space[i]->plot_) +
                           ": the panel is too small for its labels; make "
                           "the figure larger or the text smaller");
        }
    }

    // 5. Draw, from the back to the front.
    for (std::size_t i = 0; i < n; ++i) {
        const Axes::Data& a = *f.axes[i]->data_;
        const Panel& p = panels[i];
        lay.draw_background(p);
        for (std::size_t k = 0; k < a.images.size(); ++k) {
            if (p.meshes[k]) {
                lay.draw_cells(p, a.images[k], *p.meshes[k], p.mappers[k]);
            } else {
                lay.draw_image(p, a.images[k], p.mappers[k]);
            }
        }
        for (std::size_t k = 0; k < a.series.size(); ++k) {
            if (a.series[k].kind == SeriesKind::Band) {
                lay.draw_band(p, a.series[k], p.colors[k]);
            }
        }
        if (a.grid_shown()) lay.draw_grid(p, a.grid.value_or(false));
        lay.draw_bars(p, a.series);
        lay.place_rule_texts(panels[i], a.series);
        for (std::size_t k = 0; k < a.series.size(); ++k) {
            const Series& s = a.series[k];
            if (s.kind == SeriesKind::Curve) {
                lay.draw_series(p, s, p.colors[k]);
            } else if (s.kind == SeriesKind::Rule) {
                lay.draw_rule(p, s, p.colors[k]);
            }
        }
        lay.draw_rule_texts(p);
        lay.draw_frame(p, a.x, a.y, a.title);
        if (p.bar) draw_bar(lay, p.box, *p.bar, *a.colorbar);
        if (a.legend) lay.draw_panel_legend(p, a.series, *a.legend);
    }
    for (PolarLayout& p : polar) p.draw();
    for (SpaceLayout& p : space) p.draw();
    for (std::size_t i = 0; i < f.readouts.size(); ++i) {
        const Rect& b = readout_boxes[i];
        lay.draw_readout(f.readouts[i].second, {b.x, b.y + b.height});
    }
    if (!below.entries.empty()) {
        lay.draw_legend(below, {0.5 * (o.width_mm - below.width),
                                foot + lowest});
    }
    if (!title.empty()) {
        // In line with the leftmost panel and its title, as far as the
        // title has room there.
        double x = empty ? edge : o.width_mm;
        for (const Panel& p : panels) x = std::min(x, p.box.x);
        for (const auto& a : f.polar) {
            x = std::min(x, cell_box(a->plot_->cell).x);
        }
        for (const auto& a : f.space) {
            x = std::min(x, cell_box(a->plot_->cell).x);
        }
        for (const Rect& r : readout_boxes) x = std::min(x, r.x);
        for (const Item& item : lay.sheet_.items) {
            const auto* t = std::get_if<TextItem>(&item);
            if (t != nullptr && t->tag == "title") x = std::min(x, t->at.x);
        }
        for (const std::string& s : title) {
            x = std::min(x, o.width_mm - edge -
                                width(s, title_size, FontWeight::Bold));
        }
        x = std::max(x, edge);
        double y = page_height - edge - capital(title_size);
        for (std::string& s : title) {
            lay.text({x, y}, theme.suptitle_size_pt, std::move(s), theme.text,
                     HAlign::Left, VAlign::Baseline, "suptitle",
                     FontWeight::Bold);
            y -= kLineStep * title_size;
        }
    }
    double y = edge + foot - theme.note_pad_pt * kMmPerPt -
               capital(note_size);
    for (std::string& s : note) {
        lay.text({edge, y}, theme.note_size_pt, std::move(s), theme.muted,
                 HAlign::Left, VAlign::Baseline, "note");
        y -= kLineStep * note_size;
    }
    return std::move(lay.sheet_);
}

}  // namespace cplotplot
