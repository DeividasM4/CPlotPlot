#include "layout.hpp"

#include <cplotplot/error.hpp>
#include <cplotplot/font.hpp>

#include "color_mapper.hpp"
#include "curve.hpp"
#include "figure_data.hpp"
#include "ticks.hpp"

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

constexpr double kMmPerPt = 25.4 / 72.0;
/// Depth of letters below the baseline, as a fraction of the font size.
constexpr double kDescent = 0.236;
/// Largest shift of a line by leaving out points [mm].
constexpr double kTolerance = 0.01;
/// Most intervals between ticks on an axis.
constexpr int kMaxIntervals = 9;
/// Smallest side of a plotting area that is still drawn [mm].
constexpr double kMinPanel = 2.0;

Unexpected<Error> invalid(std::string message) {
    return unexpected(Error{code::kFigureInvalid, std::move(message)});
}

double capital(double size_mm) {
    const FontMetrics& f = dejavu_sans();
    return size_mm * f.cap_height() / f.units_per_em();
}

/// Width of a text that has been checked.
double width(const std::string& text, double size_mm,
             FontWeight weight = FontWeight::Regular) {
    return text_width_mm(text, size_mm, weight).value_or(0.0);
}

/// An axis with everything resolved.
struct Axis {
    double first{0.0}, last{1.0};
    Scale scale{Scale::Linear};
    detail::Ticks ticks;
    bool numbers{true};  ///< Tick numbers are drawn (not a shared axis).
    bool whole{false};   ///< Counts pixels: ticks at whole numbers only.

    [[nodiscard]] double place(double v) const {
        if (scale == Scale::Log) {
            if (!(v > 0.0)) return std::numeric_limits<double>::quiet_NaN();
            const double a = std::log10(first);
            return (std::log10(v) - a) / (std::log10(last) - a);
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

/// Room a panel needs outside its frame [mm].
struct Margins {
    double left{0.0}, right{0.0}, top{0.0}, bottom{0.0};
};

/// One legend entry with everything resolved.
struct Entry {
    std::string label;
    Color color;
    double line_width_pt{1.5};
    Dash dash;
    Marker marker{Marker::None};
    double marker_size_pt{4.5};
    bool line{true};

    friend bool operator==(const Entry&, const Entry&) = default;
};

/// Column layout of a legend, in mm from its top-left corner.
struct LegendBox {
    std::vector<Entry> entries;
    std::vector<double> column_x;
    std::size_t rows{0};
    std::string title;
    double title_drop{0.0};  ///< Height of the title's line.
    double em{0.0};
    double width{0.0}, height{0.0};
};

/// The colour bar of a panel.
struct Bar {
    detail::ColorMapper mapper;
    detail::Ticks ticks;
    double number_width{0.0};  ///< Of the widest number [mm].
};

struct Panel {
    std::vector<detail::ColorMapper> mappers;  ///< One per image.
    std::optional<Bar> bar;
    std::vector<Color> colors;  ///< One per series.
    Axis x, y;
    Margins margins;
    double legend_gap{0.0};   ///< Frame to a legend beside the panel [mm].
    double x_note_drop{0.0};  ///< Extra distance of the x label [mm].
    Rect box;                 ///< The plotting area.
};

Color with_opacity(Color c, double opacity) {
    c.a = static_cast<std::uint8_t>(std::floor(c.a * opacity + 0.5));
    return c;
}

PathItem rectangle(const Rect& r) {
    return polyline(std::vector<Point>{{r.x, r.y},
                                       {r.x + r.width, r.y},
                                       {r.x + r.width, r.y + r.height},
                                       {r.x, r.y + r.height}},
                    true, {}, "");
}

PathItem filled(PathItem p, Color c, std::string tag) {
    p.stroke.reset();
    p.fill = c;
    p.tag = std::move(tag);
    return p;
}

/// The shape of a marker of a given width.
PathItem marker_shape(Marker marker, double size, Color color,
                      double line_width) {
    const double r = 0.5 * size;
    auto closed = [&](std::vector<Point> p) {
        return filled(polyline(p, true, {}, ""), color, "");
    };
    // Two strokes as one outline: a plus of the line width.
    auto plus = [&](double c, double s) {
        const double w = 0.5 * line_width;
        std::vector<Point> p{{r, -w}, {r, w},   {w, w},   {w, r},
                             {-w, r}, {-w, w},  {-r, w},  {-r, -w},
                             {-w, -w}, {-w, -r}, {w, -r}, {w, -w}};
        for (Point& q : p) q = {c * q.x - s * q.y, s * q.x + c * q.y};
        return closed(p);
    };
    switch (marker) {
    case Marker::Square: return closed({{-r, -r}, {r, -r}, {r, r}, {-r, r}});
    case Marker::Triangle: return closed({{-r, -r}, {r, -r}, {0.0, r}});
    case Marker::Diamond: {
        const double d = 1.25 * r;
        return closed({{0.0, -d}, {d, 0.0}, {0.0, d}, {-d, 0.0}});
    }
    case Marker::Plus: return plus(1.0, 0.0);
    case Marker::Cross: return plus(std::sqrt(0.5), std::sqrt(0.5));
    case Marker::Circle:
    case Marker::None: break;
    }
    return circle({0.0, 0.0}, r, std::nullopt, color, "");
}

Stroke line_stroke(double width_pt, Color color, const Dash& dash) {
    Stroke s{.width_mm = width_pt * kMmPerPt, .color = color};
    for (const double d : dash.pattern) s.dash_mm.push_back(d * s.width_mm);
    if (dash.pattern.empty()) s.cap = LineCap::Round;
    return s;
}

/// Does the work of FigureLayout::run(); holds what the steps share.
class Layout {
public:

    explicit Layout(const FigureOptions& options)
        : options_(options), theme_(options.theme) {}

    const FigureOptions& options_;
    const Theme& theme_;
    Sheet sheet_;

    void text(Point at, double size_pt, std::string s, Color color,
              HAlign h, VAlign v, std::string tag,
              FontWeight weight = FontWeight::Regular, double angle = 0.0) {
        if (s.empty()) return;
        TextItem t;
        t.at = at;
        t.size_mm = size_pt * kMmPerPt;
        t.text = std::move(s);
        t.h_align = h;
        t.v_align = v;
        t.angle_deg = angle;
        t.weight = weight;
        t.color = color;
        t.tag = std::move(tag);
        sheet_.items.emplace_back(std::move(t));
    }

    void ruler(Point a, Point b, double width_pt, Color color,
               std::string tag) {
        PathItem p = polyline(std::vector<Point>{a, b}, false,
                              Stroke{.width_mm = width_pt * kMmPerPt,
                                     .color = color},
                              std::move(tag));
        p.snap = true;
        sheet_.items.emplace_back(std::move(p));
    }

    // ---- Legends ---------------------------------------------------------

    /// Sizes of a legend. All distances are multiples of the font size.
    LegendBox legend_box(std::vector<Entry> entries, int columns,
                         const std::string& title) const {
        LegendBox b;
        b.em = theme_.legend_size_pt * kMmPerPt;
        b.entries = std::move(entries);
        const std::size_t n = b.entries.size();
        const std::size_t cols = std::clamp<std::size_t>(
            static_cast<std::size_t>(std::max(columns, 1)), 1,
            std::max<std::size_t>(n, 1));
        b.rows = (n + cols - 1) / cols;
        double x = 0.5 * b.em;
        for (std::size_t i = 0; i < n; i += b.rows) {
            double w = 0.0;
            for (std::size_t k = i; k < std::min(i + b.rows, n); ++k) {
                w = std::max(w, ::cplotplot::width(b.entries[k].label, b.em));
            }
            b.column_x.push_back(x);
            x += 2.8 * b.em + w + 2.0 * b.em;
        }
        b.width = x - 1.5 * b.em;
        b.height = (1.5 * static_cast<double>(b.rows) + 0.5) * b.em;
        if (!title.empty()) {
            b.title = title;
            b.title_drop = 1.6 * b.em;
            b.width = std::max(b.width,
                               ::cplotplot::width(title, b.em,
                                                  FontWeight::Bold) + b.em);
            b.height += b.title_drop;
        }
        return b;
    }

    /// Draw a legend with its top-left corner at @p at.
    void draw_legend(const LegendBox& b, Point at) {
        text({at.x + 0.5 * b.em, at.y - b.em}, theme_.legend_size_pt,
             b.title, theme_.text, HAlign::Left, VAlign::Middle,
             "legend-title", FontWeight::Bold);
        at.y -= b.title_drop;
        for (std::size_t i = 0; i < b.entries.size(); ++i) {
            const Entry& e = b.entries[i];
            const double x = at.x + b.column_x[i / b.rows];
            const double y =
                at.y - (1.0 + 1.5 * static_cast<double>(i % b.rows)) * b.em;
            if (e.line) {
                sheet_.items.emplace_back(polyline(
                    std::vector<Point>{{x, y}, {x + 2.0 * b.em, y}}, false,
                    line_stroke(e.line_width_pt, e.color, e.dash),
                    "legend-line"));
            }
            if (e.marker != Marker::None) {
                sheet_.items.emplace_back(MarkerItem{
                    marker_shape(e.marker, e.marker_size_pt * kMmPerPt,
                                 e.color, e.line_width_pt * kMmPerPt),
                    {{x + b.em, y}}, {}, "legend-marker"});
            }
            text({x + 2.8 * b.em, y}, theme_.legend_size_pt, e.label,
                 theme_.text, HAlign::Left, VAlign::Middle, "legend-label");
        }
    }

    std::vector<Entry> by_hand(const std::vector<LegendEntry>& list,
                               double marker_scale) const {
        std::vector<Entry> out;
        for (const LegendEntry& e : list) {
            out.push_back({e.label, e.color.value_or(theme_.muted),
                           e.line_width_pt.value_or(theme_.line_width_pt),
                           e.dash, e.marker,
                           marker_scale *
                               e.marker_size_pt.value_or(
                                   theme_.marker_size_pt),
                           e.line});
        }
        return out;
    }

    void from_series(const std::vector<Series>& series,
                     const std::vector<Color>& colors, double marker_scale,
                     std::vector<Entry>& out) const {
        for (std::size_t i = 0; i < series.size(); ++i) {
            const Series& s = series[i];
            if (s.label.empty()) continue;
            Entry e{s.label, with_opacity(colors[i], s.opacity),
                    s.line_width_pt.value_or(theme_.line_width_pt), s.dash,
                    s.marker,
                    marker_scale *
                        s.marker_size_pt.value_or(theme_.marker_size_pt),
                    s.line};
            if (std::find(out.begin(), out.end(), e) == out.end()) {
                out.push_back(std::move(e));
            }
        }
    }

    // ---- Axes ------------------------------------------------------------

    /// Ticks of an axis that is @p length mm long.
    void make_ticks(Axis& a, const AxisSettings& s, double length,
                    bool horizontal) const {
        const double low = std::min(a.first, a.last);
        const double high = std::max(a.first, a.last);
        if (s.ticks) {
            detail::Ticks all = detail::ticks_at(*s.ticks);
            if (!s.tick_labels.empty()) {
                all.labels = s.tick_labels;
                all.note.clear();
            }
            a.ticks = {};
            a.ticks.note = all.note;
            const double slack = 1e-9 * high - 1e-9 * low;
            for (std::size_t i = 0; i < all.at.size(); ++i) {
                if (all.at[i] < low - slack || all.at[i] > high + slack) {
                    continue;
                }
                a.ticks.at.push_back(all.at[i]);
                a.ticks.labels.push_back(all.labels[i]);
            }
            return;
        }
        const double em = theme_.tick_size_pt * kMmPerPt;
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
        // The only tick of a single row comes from a step of 0.5: "0.0".
        if (a.whole && a.ticks.at.size() == 1) {
            a.ticks = detail::ticks_at(std::vector<double>(a.ticks.at));
        }
    }

    /// Ticks of a colour bar that is @p length mm long.
    void make_bar_ticks(Bar& b, const ColorbarOptions& s,
                        const ImagePlot& image, double length) const {
        const double low = b.mapper.lower(), high = b.mapper.upper();
        const double em = theme_.tick_size_pt * kMmPerPt;
        const bool turn =
            image.options.cmap.value_or(theme_.colormap) == Colormap::RomaO &&
            !image.options.scale.vmin && !image.options.scale.vmax &&
            image.options.scale.scaling != Scaling::Log;
        if (s.ticks) {
            const detail::Ticks all = detail::ticks_at(*s.ticks);
            b.ticks = {};
            if (s.tick_labels.empty()) b.ticks.note = all.note;
            const double slack = 1e-9 * high - 1e-9 * low;
            for (std::size_t i = 0; i < all.at.size(); ++i) {
                if (all.at[i] < low - slack || all.at[i] > high + slack) {
                    continue;
                }
                b.ticks.at.push_back(all.at[i]);
                b.ticks.labels.push_back(s.tick_labels.empty()
                                             ? all.labels[i]
                                             : s.tick_labels[i]);
            }
        } else if (turn) {
            // Phase over a full turn.
            constexpr double kPi = std::numbers::pi;
            b.ticks = {{-kPi, -0.5 * kPi, 0.0, 0.5 * kPi, kPi},
                       {"−π", "−π/2", "0", "π/2", "π"}, {}, {}};
        } else {
            // Data that start just above 0 still get the 0: the shift is a
            // thousandth of the bar.
            const double slack = 1e-3 * high - 1e-3 * low;
            const int fit = static_cast<int>(length / (2.0 * em));
            for (int n = std::clamp(fit, 1, kMaxIntervals); n >= 1; --n) {
                b.ticks = image.options.scale.scaling == Scaling::Log
                              ? detail::log_ticks(low, high, n)
                              : detail::linear_ticks(low - slack,
                                                     high + slack, n);
                bool tight = false;
                for (std::size_t i = 1; i < b.ticks.at.size(); ++i) {
                    tight = tight ||
                            (b.mapper.bar_position(b.ticks.at[i]) -
                             b.mapper.bar_position(b.ticks.at[i - 1])) *
                                    length < 1.3 * em;
                }
                if (!tight) break;
            }
        }
        b.number_width = 0.0;
        for (const std::string& t : b.ticks.labels) {
            b.number_width = std::max(b.number_width, width(t, em));
        }
    }

    /// Distance from the frame to the right edge of the bar's numbers.
    [[nodiscard]] double bar_number_edge(const Bar& b) const {
        double edge = theme_.colorbar_gap_pt + theme_.colorbar_width_pt;
        if (!b.ticks.at.empty()) {
            edge += theme_.tick_length_pt + theme_.tick_pad_pt;
        }
        return edge * kMmPerPt + b.number_width;
    }

    /// Room that the colour bar needs outside the frame.
    void measure_bar(Panel& p, const ColorbarOptions& s) const {
        const double em = theme_.tick_size_pt * kMmPerPt;
        const double label = theme_.label_size_pt * kMmPerPt;
        Margins& m = p.margins;
        const double half_line = 0.5 * theme_.frame_width_pt * kMmPerPt;
        double right = bar_number_edge(*p.bar) + half_line;
        if (!s.label.empty()) {
            right += theme_.label_pad_pt * kMmPerPt + capital(label) +
                     kDescent * label;
        }
        if (!p.bar->ticks.note.empty()) {
            m.top = std::max(m.top, note_rise() + capital(em));
            right = std::max(right, theme_.colorbar_gap_pt * kMmPerPt +
                                        width(p.bar->ticks.note, em));
        }
        m.right = std::max(m.right, right);
        for (const double v : p.bar->ticks.at) {
            const double t = p.bar->mapper.bar_position(v);
            const double over = 0.5 * capital(em);
            m.top = std::max(m.top, over - (1.0 - t) * p.box.height);
            m.bottom = std::max(m.bottom, over - t * p.box.height);
        }
    }

    static bool crowded(const Axis& a, double length, double em) {
        double end = -std::numeric_limits<double>::infinity();
        const std::size_t n = a.ticks.at.size();
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t k = a.first < a.last ? i : n - 1 - i;
            const double x = a.place(a.ticks.at[k]) * length;
            const double w = 0.5 * width(a.ticks.labels[k], em);
            if (x - w < end + 0.8 * em) return true;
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
            m.bottom = tick + pad + capital(em) + kDescent * em;
            for (std::size_t i = 0; i < p.x.ticks.at.size(); ++i) {
                const double t = p.x.place(p.x.ticks.at[i]);
                const double w = 0.5 * width(p.x.ticks.labels[i], em);
                m.right = std::max(m.right, w - (1.0 - t) * p.box.width);
                m.left = std::max(m.left, w - t * p.box.width);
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
            m.top = std::max(m.top, note_rise() + capital(em));
            m.left = std::max(m.left, width(p.y.ticks.note, em) + 0.5 * em);
        }
        if (!title.empty()) {
            const double size = theme_.title_size_pt * kMmPerPt;
            m.top = std::max(m.top, theme_.title_pad_pt * kMmPerPt +
                                        capital(size));
        }
        p.margins = m;
    }

    /// Distance of the note above the y axis from the frame.
    [[nodiscard]] double note_rise() const {
        return 5.0 * kMmPerPt;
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

    void draw_bar(const Panel& p, const ColorbarOptions& s,
                  const ImagePlot& image) {
        const Colormap map = image.options.cmap.value_or(theme_.colormap);
        const Bar& bar = *p.bar;
        const Rect b{p.box.x + p.box.width +
                         theme_.colorbar_gap_pt * kMmPerPt,
                     p.box.y, theme_.colorbar_width_pt * kMmPerPt,
                     p.box.height};
        ImageItem item;
        item.pixels.width = 1;
        item.pixels.height = 256;
        for (int i = 255; i >= 0; --i) {
            const Color c = with_opacity(sample(map, (i + 0.5) / 256.0),
                                         image.options.opacity);
            item.pixels.rgba.insert(item.pixels.rgba.end(),
                                    {c.r, c.g, c.b, c.a});
        }
        item.box = b;
        item.tag = "colorbar";
        if (image.options.opacity < 1.0) {
            sheet_.items.emplace_back(
                filled(rectangle(b), theme_.panel, "bar-panel"));
        }
        sheet_.items.emplace_back(std::move(item));

        const double right = b.x + b.width;
        auto tick = [&](double v, double length_pt, const char* tag) {
            const double y = b.y + bar.mapper.bar_position(v) * b.height;
            ruler({right, y}, {right + length_pt * kMmPerPt, y},
                  theme_.frame_width_pt, theme_.frame, tag);
            return y;
        };
        for (const double v : bar.ticks.minor) {
            tick(v, theme_.minor_tick_length_pt, "bar-minor");
        }
        for (std::size_t i = 0; i < bar.ticks.at.size(); ++i) {
            const double y = tick(bar.ticks.at[i], theme_.tick_length_pt,
                                  "bar-tick");
            text({right + (theme_.tick_length_pt + theme_.tick_pad_pt) *
                              kMmPerPt, y},
                 theme_.tick_size_pt, bar.ticks.labels[i], theme_.tick_text,
                 HAlign::Left, VAlign::Middle, "bar-number");
        }
        frame_around(b, "bar-frame");
        text({b.x, b.y + b.height + note_rise()}, theme_.tick_size_pt,
             bar.ticks.note, theme_.tick_text, HAlign::Left,
             VAlign::Baseline, "bar-note");
        const double label = theme_.label_size_pt * kMmPerPt;
        text({p.box.x + p.box.width + bar_number_edge(bar) +
                  theme_.label_pad_pt * kMmPerPt + capital(label),
              b.y + 0.5 * b.height},
             theme_.label_size_pt, s.label, theme_.text, HAlign::Center,
             VAlign::Baseline, "bar-label", FontWeight::Regular, 90.0);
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

    void frame_around(const Rect& b, std::string tag) {
        PathItem frame = rectangle(b);
        frame.stroke = Stroke{.width_mm = theme_.frame_width_pt * kMmPerPt,
                              .color = theme_.frame,
                              .join = LineJoin::Miter};
        frame.snap = true;
        frame.tag = std::move(tag);
        sheet_.items.emplace_back(std::move(frame));
    }

    void draw_background(const Panel& p) {
        sheet_.items.emplace_back(
            filled(rectangle(p.box), theme_.panel, "panel"));
    }

    void draw_grid(const Panel& p) {
        const Rect& b = p.box;
        for (const double v : p.x.ticks.at) {
            const double x = b.x + p.x.place(v) * b.width;
            ruler({x, b.y}, {x, b.y + b.height}, theme_.grid_width_pt,
                  theme_.grid, "grid-x");
        }
        for (const double v : p.y.ticks.at) {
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

    static Rect grown(const Rect& r, double by) {
        return {r.x - by, r.y - by, r.width + 2.0 * by, r.height + 2.0 * by};
    }

    void draw_series(const Panel& p, const Series& s, Color base) {
        const Color color = with_opacity(base, s.opacity);
        const double line_pt = s.line_width_pt.value_or(theme_.line_width_pt);
        if (s.line) {
            const Stroke stroke = line_stroke(line_pt, color, s.dash);
            double period = 0.0;
            for (const double d : stroke.dash_mm) period += d;
            // Far enough out that no line end or corner shows inside.
            const Rect area = grown(p.box, 5.0 * stroke.width_mm + 1.0);
            std::vector<Point> run;
            auto flush = [&] {
                const std::vector<Point> line =
                    detail::simplify(run, kTolerance);
                run.clear();
                if (line.size() == 1 && stroke.dash_mm.empty()) {
                    emit_line({line[0], line[0]}, stroke, p.box, 0.0);
                    return;
                }
                for (const detail::Piece& piece : detail::cut(line, area)) {
                    const double offset =
                        period > 0.0 && std::isfinite(piece.before)
                            ? std::fmod(piece.before, period)
                            : 0.0;
                    emit_line(piece.points, stroke, p.box, offset);
                }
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
        m.shape = marker_shape(s.marker, size, color, line_pt * kMmPerPt);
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
            text({x, b.y - tick - pad}, theme_.tick_size_pt,
                 p.x.ticks.labels[i], theme_.tick_text, HAlign::Center,
                 VAlign::Top, "number-x");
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
            under -= pad + capital(em) + kDescent * em;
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
            text({b.x - 0.5 * em, b.y + b.height + note_rise()},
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

    /// Top-left corner of a legend of this size at a place in the axes.
    [[nodiscard]] Point corner(const Rect& b, const LegendBox& l,
                               Loc loc) const {
        const double pad = 0.5 * l.em;
        const double left = b.x + pad;
        const double right = b.x + b.width - pad - l.width;
        const double middle = b.x + 0.5 * (b.width - l.width);
        const double top = b.y + b.height - pad;
        const double bottom = b.y + pad + l.height;
        const double centre = b.y + 0.5 * (b.height + l.height);
        switch (loc) {
        case Loc::UpperLeft: return {left, top};
        case Loc::LowerLeft: return {left, bottom};
        case Loc::LowerRight: return {right, bottom};
        case Loc::CenterRight: return {right, centre};
        case Loc::CenterLeft: return {left, centre};
        case Loc::UpperCenter: return {middle, top};
        case Loc::LowerCenter: return {middle, bottom};
        case Loc::Center: return {middle, centre};
        case Loc::Best:
        case Loc::OutsideRight:
        case Loc::UpperRight: break;
        }
        return {right, top};
    }

    /// How much data a rectangle covers: line length plus marker widths.
    [[nodiscard]] double covered(const Panel& p,
                                 const std::vector<Series>& series,
                                 const Rect& r) const {
        double sum = 0.0;
        for (const Series& s : series) {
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
        return legend_box(std::move(entries), o.columns, o.title);
    }

    /// Room for a legend beside the panel, right of everything else.
    void measure_legend(Panel& p, const std::vector<Series>& series,
                        const LegendOptions& o) const {
        const LegendBox box = panel_legend(p, series, o);
        if (box.entries.empty()) return;
        p.legend_gap = p.margins.right + theme_.panel_gap_pt * kMmPerPt;
        p.margins.right = p.legend_gap + box.width;
        p.margins.bottom =
            std::max(p.margins.bottom, box.height - p.box.height);
    }

    void draw_panel_legend(const Panel& p, const std::vector<Series>& series,
                           const LegendOptions& o) {
        const LegendBox box = panel_legend(p, series, o);
        if (box.entries.empty()) return;
        if (o.loc == Loc::OutsideRight) {
            draw_legend(box, {p.box.x + p.box.width + p.legend_gap,
                              p.box.y + p.box.height});
            return;
        }
        auto area = [&](Point at) {
            return Rect{at.x, at.y - box.height, box.width, box.height};
        };
        Point at = corner(p.box, box, o.loc);
        if (o.loc == Loc::Best) {
            double least = std::numeric_limits<double>::infinity();
            for (const Loc loc :
                 {Loc::UpperRight, Loc::UpperLeft, Loc::LowerLeft,
                  Loc::LowerRight, Loc::CenterRight, Loc::CenterLeft,
                  Loc::UpperCenter, Loc::LowerCenter, Loc::Center}) {
                const Point c = corner(p.box, box, loc);
                const double cost = covered(p, series, area(c));
                if (cost < least - 1e-6) {
                    least = cost;
                    at = c;
                }
            }
        }
        sheet_.items.emplace_back(filled(rectangle(area(at)),
                                         theme_.legend_background,
                                         "legend"));
        draw_legend(box, at);
    }
};

/// Smallest and largest usable value of one coordinate.
struct Range {
    double low{std::numeric_limits<double>::infinity()};
    double high{-std::numeric_limits<double>::infinity()};

    void add(double v, Scale scale) {
        if (!std::isfinite(v) || (scale == Scale::Log && !(v > 0.0))) return;
        low = std::min(low, v);
        high = std::max(high, v);
    }
    [[nodiscard]] bool empty() const { return low > high; }
};

/// Limits around images and data. Nothing is added at an edge that belongs
/// to an image.
std::pair<double, double> image_limits(const Range& image, const Range& data,
                                       double margin) {
    const double low = std::min(image.low, data.low);
    const double high = std::max(image.high, data.high);
    const double extra = margin * (high - low);
    return {low < image.low ? low - extra : low,
            high > image.high ? high + extra : high};
}

/// Limits around the data, with a margin and never of zero length.
std::pair<double, double> automatic_limits(const Range& r, Scale scale,
                                           double margin) {
    if (scale == Scale::Log) {
        if (r.empty()) return {1.0, 10.0};
        double a = std::log10(r.low), b = std::log10(r.high);
        if (b - a < 1e-9) {
            a -= 0.5;
            b += 0.5;
        } else {
            const double m = margin * (b - a);
            a -= m;
            b += m;
        }
        return {std::pow(10.0, std::max(a, -307.0)),
                std::pow(10.0, std::min(b, 308.0))};
    }
    if (r.empty()) return {0.0, 1.0};
    const double top = std::max(std::abs(r.low), std::abs(r.high));
    double extra = margin * (r.high - r.low);
    // One value, or values that differ only by rounding.
    if (r.high - r.low <= 1e-12 * top) extra = top > 0.0 ? 0.05 * top : 0.5;
    const double limit = 0.4 * std::numeric_limits<double>::max();
    return {std::max(r.low - extra, -limit), std::min(r.high + extra, limit)};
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
         {theme.title_size_pt, theme.label_size_pt, theme.tick_size_pt,
          theme.legend_size_pt, theme.readout_name_size_pt,
          theme.readout_value_size_pt, theme.line_width_pt, theme.marker_size_pt,
          theme.frame_width_pt, theme.grid_width_pt}) {
        if (!std::isfinite(v) || !(v > 0.0)) {
            return invalid("font sizes and widths of the theme must be > 0");
        }
    }

    // 1. Check the input.
    auto number = [&](const Axes::Data& a) {
        return std::to_string(a.cell.row * f.columns + a.cell.column + 1);
    };
    auto panel_name = [&](const Axes::Data& a) {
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
            const std::string at = where + ", " + name;
            if (Expected<void> ok =
                    check_text(axis->label, FontWeight::Regular, at); !ok) {
                return unexpected(ok.error());
            }
            for (const std::string& s : axis->tick_labels) {
                if (Expected<void> ok =
                        check_text(s, FontWeight::Regular, at); !ok) {
                    return unexpected(ok.error());
                }
            }
            if (axis->limits) {
                const auto [u, v] = *axis->limits;
                if (!std::isfinite(u) || !std::isfinite(v) || u == v ||
                    !std::isfinite(v - u)) {
                    return invalid(at + ": limits must be two different "
                                        "finite numbers");
                }
                if (std::abs(v - u) <=
                    1e-12 * std::max(std::abs(u), std::abs(v))) {
                    return invalid(at + ": limits are too close together");
                }
                if (axis->scale == Scale::Log && !(u > 0.0 && v > 0.0)) {
                    return invalid(at + ": limits of a log axis must be > 0");
                }
            }
            if (axis->ticks) {
                if (!axis->tick_labels.empty() &&
                    axis->tick_labels.size() != axis->ticks->size()) {
                    return invalid(at + ": as many tick labels as ticks are "
                                        "needed");
                }
                for (const double v : *axis->ticks) {
                    if (!std::isfinite(v)) {
                        return invalid(at + ": a tick is not a finite number");
                    }
                }
            }
        }
        for (std::size_t i = 0; i < a.series.size(); ++i) {
            const Series& s = a.series[i];
            std::string at = where + ", series " + std::to_string(i + 1);
            if (Expected<void> ok = check_text(s.label, FontWeight::Regular,
                                               at); !ok) {
                return unexpected(ok.error());
            }
            if (!s.label.empty()) at += " (\"" + s.label + "\")";
            if (s.x.size() != s.y.size()) {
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
        }
        for (std::size_t i = 0; i < a.images.size(); ++i) {
            const ImagePlot& im = a.images[i];
            const std::string at = where + ", image " + std::to_string(i + 1);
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
            const Extent e = im.extent();
            for (const double d : {e.right - e.left, e.top - e.bottom}) {
                if (!std::isfinite(d) || d == 0.0) {
                    return invalid(at + ": the extent needs finite edges "
                                        "that differ");
                }
            }
            if (!(im.options.opacity >= 0.0 && im.options.opacity <= 1.0)) {
                return invalid(at + ": opacity must be between 0 and 1");
            }
            if (a.x.scale == Scale::Log || a.y.scale == Scale::Log) {
                return invalid(at + ": images need linear axes; for colours "
                                    "on a log scale use Scaling::Log");
            }
        }
        if (a.colorbar) {
            const ColorbarOptions& c = *a.colorbar;
            const std::string at = where + ", colour bar";
            if (a.images.empty()) {
                return invalid(at + ": the panel has no image");
            }
            if (Expected<void> ok = check_text(c.label, FontWeight::Regular,
                                               at); !ok) {
                return unexpected(ok.error());
            }
            for (const std::string& s : c.tick_labels) {
                if (Expected<void> ok = check_text(s, FontWeight::Regular,
                                                   at); !ok) {
                    return unexpected(ok.error());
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

    Layout lay(o);
    lay.sheet_.width_mm = o.width_mm;
    lay.sheet_.height_mm = o.height_mm;
    lay.sheet_.items.emplace_back(
        filled(rectangle({0.0, 0.0, o.width_mm, o.height_mm}),
               theme.background, "background"));

    // 2. Colours and limits.
    const std::size_t n = f.axes.size();
    std::vector<Panel> panels(n);
    for (std::size_t i = 0; i < n; ++i) {
        const Axes::Data& a = *f.axes[i]->data_;
        std::size_t next = 0;
        for (const Series& s : a.series) {
            panels[i].colors.push_back(
                s.color ? *s.color : theme.cycle[next++ % theme.cycle.size()]);
        }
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
        }
        if (a.colorbar) {
            panels[i].bar.emplace(Bar{panels[i].mappers.back(), {}, 0.0});
        }
        panels[i].x.whole = panels[i].y.whole =
            !a.images.empty() &&
            std::ranges::none_of(a.images, [](const ImagePlot& im) {
                return im.options.extent.has_value();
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
            Range data, images;
            bool turned = false, whole = false;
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
                for (const ImagePlot& im : f.axes[i]->data_->images) {
                    const Extent e = im.extent();
                    const double a = horizontal ? e.left : e.bottom;
                    const double b = horizontal ? e.right : e.top;
                    if (images.empty()) turned = a > b;
                    images.add(a, Scale::Linear);
                    images.add(b, Scale::Linear);
                }
                for (const Series& s : f.axes[i]->data_->series) {
                    const auto& v = horizontal ? s.x : s.y;
                    const auto& other = horizontal ? s.y : s.x;
                    for (std::size_t k = 0; k < v.size(); ++k) {
                        if (std::isfinite(other[k])) data.add(v[k], mine.scale);
                    }
                }
            }
            if (!images.empty() && settings(g).scale == Scale::Log) {
                return invalid("an axis shared with an image must be linear");
            }
            auto limits =
                images.empty()
                    ? automatic_limits(data, settings(g).scale,
                                       theme.data_margin)
                    : image_limits(images, data, theme.data_margin);
            if (turned) std::swap(limits.first, limits.second);
            if (set) limits = *set;
            for (std::size_t i = g; i < n; ++i) {
                if (group[i] != g) continue;
                Axis& axis = horizontal ? panels[i].x : panels[i].y;
                axis.first = limits.first;
                axis.last = limits.second;
                axis.whole = whole;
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

    // 3. The legend below the panels takes its height from the page.
    const double edge = theme.edge_pad_pt * kMmPerPt;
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
            lowest = edge + below.height;
        }
    }

    // 4. Panel sizes: the room for numbers and labels depends on the ticks,
    // and those depend on the size, so repeat. The last round only
    // measures: labels always have the room they need.
    Tracks columns(static_cast<std::size_t>(std::max(f.columns, 1)));
    Tracks rows(static_cast<std::size_t>(std::max(f.rows, 1)));
    columns.gap = rows.gap = theme.panel_gap_pt * kMmPerPt;
    (void)columns.distribute(0.8 * o.width_mm, f.share.width_ratios);
    (void)rows.distribute(0.8 * o.height_mm, f.share.height_ratios);
    auto cell_box = [&](const Cell& c) {
        const double w = columns.length(c.column, c.column_span);
        const double h = rows.length(c.row, c.row_span);
        return Rect{columns.at(static_cast<std::size_t>(c.column)),
                    o.height_mm - rows.at(static_cast<std::size_t>(c.row)) - h,
                    w, h};
    };
    // Size of an equally scaled panel inside its cell.
    auto fitted = [](const Panel& p, const Rect& b) {
        const double unit =
            std::min(b.width / p.x.extent(), b.height / p.y.extent());
        return PageSize{unit * p.x.extent(), unit * p.y.extent()};
    };
    for (std::size_t i = 0; i < n; ++i) {
        panels[i].box = cell_box(f.axes[i]->data_->cell);
    }
    std::vector<Rect> readout_boxes;
    for (const auto& [cell, values] : f.readouts) {
        readout_boxes.push_back(cell_box(cell));
    }
    const bool empty = n == 0 && f.readouts.empty();
    for (int round = 0; round < 5 && !empty; ++round) {
        for (Tracks* t : {&columns, &rows}) {
            std::ranges::fill(t->before, 0.0);
            std::ranges::fill(t->after, 0.0);
            t->start = edge;
        }
        for (std::size_t i = 0; i < n; ++i) {
            const Axes::Data& a = *f.axes[i]->data_;
            Panel& p = panels[i];
            if (round < 4) {
                lay.make_ticks(p.x, *tick_settings[0][i], p.box.width, true);
                lay.make_ticks(p.y, *tick_settings[1][i], p.box.height,
                               false);
                if (p.bar) {
                    lay.make_bar_ticks(*p.bar, *a.colorbar, a.images.back(),
                                       p.box.height);
                }
            }
            lay.measure(p, a.x, a.y, a.title);
            if (p.bar) lay.measure_bar(p, *a.colorbar);
            if (a.legend && a.legend->loc == Loc::OutsideRight) {
                lay.measure_legend(p, a.series, *a.legend);
            }
            columns.need_before(a.cell.column, p.margins.left);
            columns.need_after(a.cell.column, a.cell.column_span,
                               p.margins.right);
            rows.need_before(a.cell.row, p.margins.top);
            rows.need_after(a.cell.row, a.cell.row_span, p.margins.bottom);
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
        const double height = o.height_mm - edge - lowest;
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
            const std::vector<std::size_t>& group = groups[horizontal ? 0 : 1];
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
                w = std::max(w, horizontal ? size.width_mm : size.height_mm);
            }
            for (const auto& [where, size] : wanted) {
                tracks.shrink(where.first, where.second, size);
            }
            // Keep the panels in the middle of the page.
            const int all = static_cast<int>(tracks.size.size());
            const double used = tracks.before.front() +
                                tracks.length(0, all) + tracks.after.back();
            tracks.start =
                edge + 0.5 * ((horizontal ? width : height) - used);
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
        for (std::size_t i = 0; i < f.readouts.size(); ++i) {
            readout_boxes[i] = cell_box(f.readouts[i].first);
        }
    }

    // 5. Draw, from the back to the front.
    for (std::size_t i = 0; i < n; ++i) {
        const Axes::Data& a = *f.axes[i]->data_;
        const Panel& p = panels[i];
        lay.draw_background(p);
        for (std::size_t k = 0; k < a.images.size(); ++k) {
            lay.draw_image(p, a.images[k], p.mappers[k]);
        }
        if (a.grid_shown()) lay.draw_grid(p);
        for (std::size_t k = 0; k < a.series.size(); ++k) {
            lay.draw_series(p, a.series[k], p.colors[k]);
        }
        lay.draw_frame(p, a.x, a.y, a.title);
        if (p.bar) {
            lay.draw_bar(p, *a.colorbar, a.images.back());
        }
        if (a.legend) lay.draw_panel_legend(p, a.series, *a.legend);
    }
    for (std::size_t i = 0; i < f.readouts.size(); ++i) {
        const Rect& b = readout_boxes[i];
        lay.draw_readout(f.readouts[i].second, {b.x, b.y + b.height});
    }
    if (!below.entries.empty()) {
        lay.draw_legend(below, {0.5 * (o.width_mm - below.width), lowest});
    }
    return std::move(lay.sheet_);
}

}  // namespace cplotplot
