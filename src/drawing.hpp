#pragma once
/// @file
/// What the layouts of all kinds of panels share: text sizes, markers,
/// legends, and the sheet that is being filled. Not installed.

#include <cplotplot/font.hpp>
#include <cplotplot/sheet.hpp>

#include "figure_data.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cplotplot::detail {

inline constexpr double kMmPerPt = 25.4 / 72.0;
/// Depth of letters below the baseline, as a fraction of the font size.
inline constexpr double kDescent = 0.236;
/// Tips of a star to its middle, relative to half the marker's width: it
/// then covers about as much as the other shapes.
inline constexpr double kStarSize = 1.4;
/// Inner to outer corners of a pentagram: sin 18° / sin 54°.
inline constexpr double kStarWaist = 0.38196601125010515;
inline double capital(double size_mm) {
    const FontMetrics& f = dejavu_sans();
    return size_mm * f.cap_height() / f.units_per_em();
}

/// Width of a text that has been checked.
inline double width(const std::string& text, double size_mm,
             FontWeight weight = FontWeight::Regular) {
    return text_width_mm(text, size_mm, weight).value_or(0.0);
}

/// One legend entry with everything resolved.
struct Entry {
    std::string label;
    Color color;
    double line_width_pt{1.5};
    Dash dash;
    Marker marker{Marker::None};
    double marker_size_pt{4.5};
    bool line{true};
    bool patch{false};  ///< A filled rectangle; no line, no marker.
    bool hollow{false};  ///< Only the outline of the marker.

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

/// Room a panel needs outside its frame [mm].
struct Margins {
    double left{0.0}, right{0.0}, top{0.0}, bottom{0.0};
};

inline Color with_opacity(Color c, double opacity) {
    c.a = static_cast<std::uint8_t>(std::floor(c.a * opacity + 0.5));
    return c;
}

inline PathItem rectangle(const Rect& r) {
    return polyline(std::vector<Point>{{r.x, r.y},
                                       {r.x + r.width, r.y},
                                       {r.x + r.width, r.y + r.height},
                                       {r.x, r.y + r.height}},
                    true, {}, "");
}

inline PathItem filled(PathItem p, Color c, std::string tag) {
    p.stroke.reset();
    p.fill = c;
    p.tag = std::move(tag);
    return p;
}

/// The shape of a marker of a given width.
/// @param line_width Of the strokes of a plus or cross.
inline PathItem marker_shape(Marker marker, double size, Color color,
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
    case Marker::Star: {
        // The sides of a pentagram lie on five straight lines.
        std::vector<Point> p;
        for (int k = 0; k < 10; ++k) {
            const double a = std::numbers::pi * (0.5 + 0.2 * k);
            const double d = kStarSize * r * (k % 2 == 0 ? 1.0 : kStarWaist);
            p.push_back({d * std::cos(a), d * std::sin(a)});
        }
        return closed(p);
    }
    case Marker::Circle:
    case Marker::None: break;
    }
    return circle({0.0, 0.0}, r, std::nullopt, color, "");
}

/// The outline of a marker, as large from edge to edge as the filled one.
/// A plus and a cross have no inside and stay as they are.
/// @param edge Width of the outline; less in shapes that it would fill.
inline PathItem hollow_marker(Marker marker, double size, Color color,
                              double line_width, double edge) {
    PathItem p = marker_shape(marker, size, color, line_width);
    const double r = 0.5 * size;
    // All sides of these shapes are equally far from one point: moving them
    // inwards by half the outline makes the shape smaller around it.
    Point middle{};
    double reach = r;  // from the point to each side
    switch (marker) {
    case Marker::None:
    case Marker::Plus:
    case Marker::Cross: return p;
    case Marker::Circle:
    case Marker::Square: break;
    case Marker::Triangle:
        // Base and height 2 r, sides sqrt(5) r: area / half the outline.
        reach = 2.0 * r / (1.0 + std::sqrt(5.0));
        middle.y = reach - r;
        break;
    case Marker::Diamond: reach = 1.25 * r * std::sqrt(0.5); break;
    case Marker::Star:
        reach = kStarSize * r * std::sin(0.1 * std::numbers::pi);
        break;
    }
    edge = std::min(edge, 0.6 * reach);
    const double k = 1.0 - 0.5 * edge / reach;
    auto inwards = [&](Point& q) {
        q = {middle.x + k * (q.x - middle.x), middle.y + k * (q.y - middle.y)};
    };
    inwards(p.start);
    for (Segment& s : p.segments) {
        inwards(s.c1);
        inwards(s.c2);
        inwards(s.to);
    }
    p.fill.reset();
    p.stroke = Stroke{.width_mm = edge, .color = color,
                      .join = LineJoin::Miter};
    return p;
}

inline Stroke line_stroke(double width_pt, Color color, const Dash& dash) {
    Stroke s{.width_mm = width_pt * kMmPerPt, .color = color};
    for (const double d : dash.pattern) s.dash_mm.push_back(d * s.width_mm);
    if (dash.pattern.empty()) s.cap = LineCap::Round;
    return s;
}

/// The sheet of a figure while it is filled.
class Drawing {
public:
    explicit Drawing(const FigureOptions& options)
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

    /// The shape of a series' or legend entry's marker.
    [[nodiscard]] PathItem marker(Marker shape, double size_mm, Color color,
                                  double line_width_mm, bool hollow) const {
        if (!hollow) return marker_shape(shape, size_mm, color, line_width_mm);
        return hollow_marker(shape, size_mm, color, line_width_mm,
                             std::min(theme_.marker_edge_width_pt * kMmPerPt,
                                      0.2 * size_mm));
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
                w = std::max(w, ::cplotplot::detail::width(
                                    b.entries[k].label, b.em));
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
                               ::cplotplot::detail::width(title, b.em,
                                                  FontWeight::Bold) + b.em);
            b.height += b.title_drop;
        }
        return b;
    }

    /// The size of a legend inside a panel: as few columns as it needs not
    /// to be higher than the panel. When nothing fits, one column.
    LegendBox inside_legend(const std::vector<Entry>& entries, double width,
                            double height, const std::string& title) const {
        const LegendBox one = legend_box(entries, 1, title);
        for (int n = 2; one.height > height &&
                        n <= static_cast<int>(entries.size()); ++n) {
            LegendBox box = legend_box(entries, n, title);
            if (box.width > width) break;
            if (box.height <= height) return box;
        }
        return one;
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
            if (e.patch) {
                sheet_.items.emplace_back(filled(
                    rectangle({x, y - 0.35 * b.em, 2.0 * b.em, 0.7 * b.em}),
                    e.color, "legend-patch"));
            } else if (e.line) {
                sheet_.items.emplace_back(polyline(
                    std::vector<Point>{{x, y}, {x + 2.0 * b.em, y}}, false,
                    line_stroke(e.line_width_pt, e.color, e.dash),
                    "legend-line"));
            }
            if (e.marker != Marker::None && !e.patch) {
                sheet_.items.emplace_back(MarkerItem{
                    marker(e.marker, e.marker_size_pt * kMmPerPt, e.color,
                           e.line_width_pt * kMmPerPt, e.hollow),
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
                           e.line, e.patch, e.hollow});
        }
        return out;
    }

    void from_series(const std::vector<Series>& series,
                     const std::vector<Color>& colors,
                     double marker_scale,
                     std::vector<Entry>& out) const {
        for (std::size_t i = 0; i < series.size(); ++i) {
            const Series& s = series[i];
            if (s.label.empty()) continue;
            Entry e{s.label, colors[i],
                    s.line_width_pt.value_or(theme_.line_width_pt), s.dash,
                    s.marker,
                    marker_scale *
                        s.marker_size_pt.value_or(theme_.marker_size_pt),
                    s.line,
                    s.kind == SeriesKind::Bars ||
                        s.kind == SeriesKind::Band ||
                        (s.kind == SeriesKind::Histogram && !s.outline),
                    s.hollow};
            if (std::find(out.begin(), out.end(), e) == out.end()) {
                out.push_back(std::move(e));
            }
        }
    }

    // ---- Boxes -----------------------------------------------------------

    void frame_around(const Rect& b, std::string tag) {
        PathItem frame = rectangle(b);
        frame.stroke = Stroke{.width_mm = theme_.frame_width_pt * kMmPerPt,
                              .color = theme_.frame,
                              .join = LineJoin::Miter};
        frame.snap = true;
        frame.tag = std::move(tag);
        sheet_.items.emplace_back(std::move(frame));
    }

    static Rect grown(const Rect& r, double by) {
        return {r.x - by, r.y - by, r.width + 2.0 * by, r.height + 2.0 * by};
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
        case Loc::OutsideBelow:
        case Loc::UpperRight: break;
        }
        return {right, top};
    }
};

}  // namespace cplotplot::detail
