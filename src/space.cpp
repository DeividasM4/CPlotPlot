#include "space.hpp"

#include <cplotplot/error.hpp>

#include "limits.hpp"
#include "ticks.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace cplotplot::detail {

namespace {

/// Smallest width of the box that is still drawn [mm].
constexpr double kMinBox = 5.0;
/// Most steps between the numbers of an axis.
constexpr int kMostSteps = 5;
/// Width of the line around each cell in the cell's own colour [mm].
/// Without it, light lines show between cells.
constexpr double kSeam = 0.15;

Unexpected<Error> invalid(std::string message) {
    return unexpected(Error{code::kFigureInvalid, std::move(message)});
}

Rect around(Point at, double w, double h) {
    return {at.x - 0.5 * w, at.y - 0.5 * h, w, h};
}

/// The smallest rectangle around two.
Rect joined(const Rect& a, const Rect& b) {
    const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x,
            std::max(a.y + a.height, b.y + b.height) - y};
}

double along(Point p, Point way) { return p.x * way.x + p.y * way.y; }

Expected<void> check_surface(const SurfacePlot& s) {
    if (s.rows < 2 || s.columns < 2) {
        return invalid("at least 2 rows and 2 columns are needed");
    }
    const auto n = static_cast<std::uint64_t>(s.rows) *
                   static_cast<std::uint64_t>(s.columns);
    const std::string size =
        std::to_string(s.rows) + " rows of " + std::to_string(s.columns);
    auto count = [&](const std::vector<double>& v, const char* name)
        -> Expected<void> {
        if (v.size() == n) return {};
        return invalid(size + " need " + std::to_string(n) + " values of " +
                       name + ", there are " + std::to_string(v.size()));
    };
    if (Expected<void> ok = count(s.z, "z"); !ok) return ok;
    if (!s.options.color_values.empty()) {
        if (Expected<void> ok = count(s.options.color_values, "color_values");
            !ok) {
            return ok;
        }
    }
    if (s.grid) {
        for (const auto& [v, name] :
             {std::pair{&s.x, "x"}, std::pair{&s.y, "y"}}) {
            bool rising = true, falling = true;
            for (std::size_t i = 0; i < v->size(); ++i) {
                if (!std::isfinite((*v)[i])) rising = falling = false;
                if (i == 0) continue;
                rising = rising && (*v)[i] > (*v)[i - 1];
                falling = falling && (*v)[i] < (*v)[i - 1];
            }
            if (!rising && !falling) {
                return invalid(std::string(name) +
                               " must rise or fall from each value to the "
                               "next, with finite numbers");
            }
        }
    } else {
        if (Expected<void> ok = count(s.x, "x"); !ok) return ok;
        if (Expected<void> ok = count(s.y, "y"); !ok) return ok;
    }
    if (!(s.options.line_width_pt > 0.0) ||
        !std::isfinite(s.options.line_width_pt)) {
        return invalid("the line width must be > 0");
    }
    if (s.options.max_cells < 1) return invalid("max_cells must be >= 1");
    return {};
}

/// The coordinates of point (row i, column j).
Vec3 point(const SurfacePlot& s, std::size_t i, std::size_t j) {
    const std::size_t k = i * static_cast<std::size_t>(s.columns) + j;
    return {s.x[s.grid ? j : k], s.y[s.grid ? i : k], s.z[k]};
}

const std::vector<double>& color_values(const SurfacePlot& s) {
    return s.options.color_values.empty() ? s.z : s.options.color_values;
}

}  // namespace

SpaceLayout::SpaceLayout(const SpacePlot& plot, Drawing& drawing, Vec3 sides)
    : plot_(plot), drawing_(drawing), theme_(drawing.theme_),
      half_{0.5 * sides.x, 0.5 * sides.y, 0.5 * sides.z},
      camera_(plot.view, sides) {}

Expected<SpaceLayout> SpaceLayout::make(const SpacePlot& plot,
                                        Drawing& drawing) {
    const View& v = plot.view;
    if (!(std::abs(v.elevation_deg) <= 90.0) ||
        !std::isfinite(v.azimuth_deg)) {
        return invalid("view: the elevation must be between -90 and 90 "
                       "degrees and the azimuth finite");
    }
    double most = 0.0, least = std::numeric_limits<double>::infinity();
    for (const double a : plot.aspect) {
        most = std::max(most, std::isfinite(a) ? a : -1.0);
        least = std::min(least, std::isfinite(a) ? a : -1.0);
    }
    if (!(least > 0.0) || !(least >= 1e-3 * most)) {
        return invalid("box aspect: the sides must be > 0, and none more "
                       "than 1000 times as long as another");
    }
    SpaceLayout out(plot, drawing,
                    {plot.aspect[0] / most, plot.aspect[1] / most,
                     plot.aspect[2] / most});
    std::array<Range, 3> data;
    for (std::size_t n = 0; n < plot.surfaces.size(); ++n) {
        const SurfacePlot& s = plot.surfaces[n];
        const std::string at = "surface " + std::to_string(n + 1) + ": ";
        if (Expected<void> ok = check_surface(s); !ok) {
            return invalid(at + ok.error().message);
        }
        auto mapper = ColorMapper::make(
            color_values(s), s.options.cmap.value_or(out.theme_.colormap),
            s.options.scale);
        if (!mapper) {
            return unexpected(
                Error{mapper.error().code, at + mapper.error().message});
        }
        out.mappers_.push_back(*mapper);
        for (std::size_t i = 0; i < static_cast<std::size_t>(s.rows); ++i) {
            for (std::size_t j = 0; j < static_cast<std::size_t>(s.columns);
                 ++j) {
                const Vec3 p = point(s, i, j);
                if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
                    !std::isfinite(p.z)) {
                    continue;
                }
                for (const std::size_t a : {0u, 1u, 2u}) {
                    data[a].add(p[a], Scale::Linear);
                }
            }
        }
    }
    for (std::size_t a = 0; a < 3; ++a) {
        out.limits_[a] = plot.axes[a].limits.value_or(automatic_limits(
            data[a], Scale::Linear, out.theme_.data_margin));
    }
    return out;
}

double SpaceLayout::top() const {
    const double half_line = 0.5 * theme_.frame_width_pt * kMmPerPt;
    if (plot_.title.empty()) return half_line;
    return theme_.title_pad_pt * kMmPerPt +
           capital(theme_.title_size_pt * kMmPerPt);
}

double SpaceLayout::TextBox::reach(Point to) const {
    return 0.5 * (w * std::abs(along(to, way)) +
                  h * std::abs(to.y * way.x - to.x * way.y));
}

bool SpaceLayout::TextBox::near(const TextBox& o, double gap) const {
    const Point d{o.at.x - at.x, o.at.y - at.y};
    // Two rectangles are apart if they are along a side of one of them.
    for (const Point side : {way, o.way}) {
        for (const Point to : {side, Point{-side.y, side.x}}) {
            if (std::abs(along(d, to)) >= reach(to) + o.reach(to) + gap) {
                return false;
            }
        }
    }
    return true;
}

// ---- The box -------------------------------------------------------------

/// A corner of the box; true: at the larger coordinate.
Vec3 SpaceLayout::corner(bool x, bool y, bool z) const {
    return {x ? half_.x : -half_.x, y ? half_.y : -half_.y,
            z ? half_.z : -half_.z};
}

/// Where a value lies along a side of the box.
double SpaceLayout::place_on(std::size_t axis, double value) const {
    const auto [first, last] = limits_[axis];
    return half_[axis] * (2.0 * ((value - first) / (last - first)) - 1.0);
}

Point SpaceLayout::on_page(Vec3 p, double scale) const {
    const Point q = camera_.on_page(p);
    return {scale * q.x, scale * q.y};
}

/// The edge for an axis: between a wall behind the data and a side in front
/// of them, so that its labels have free space. The lowest one for x and y,
/// the rightmost for z.
std::optional<SpaceLayout::Edge> SpaceLayout::edge(std::size_t axis,
                                                   double scale) const {
    const std::size_t u = (axis + 1) % 3, v = (axis + 2) % 3;
    std::optional<Edge> best;
    double best_rank = 0.0;
    for (const bool at_u : {false, true}) {
        for (const bool at_v : {false, true}) {
            const bool wall_u = camera_.behind(u, at_u);
            if (wall_u == camera_.behind(v, at_v)) continue;
            Edge e;
            e.from[u] = at_u ? half_[u] : -half_[u];
            e.from[v] = at_v ? half_[v] : -half_[v];
            e.to = e.from;
            e.from[axis] = -half_[axis];
            e.to[axis] = half_[axis];
            // Ticks lie in the plane of the wall.
            const std::size_t way = wall_u ? v : u;
            e.out[way] = (wall_u ? at_v : at_u) ? 1.0 : -1.0;
            e.a = on_page(e.from, scale);
            e.b = on_page(e.to, scale);
            const Point mid{0.5 * (e.a.x + e.b.x), 0.5 * (e.a.y + e.b.y)};
            // Of two at the same height, the left one: z is at the right.
            const double rank = axis == 2 ? -mid.x : mid.y + 1e-3 * mid.x;
            if (best && rank >= best_rank) continue;
            const double length = std::hypot(e.b.x - e.a.x, e.b.y - e.a.y);
            if (!(length > 1e-9 * scale)) continue;
            e.normal = {(e.b.y - e.a.y) / length, (e.a.x - e.b.x) / length};
            if (along(mid, e.normal) < 0.0) {
                e.normal = {-e.normal.x, -e.normal.y};
            }
            best = e;
            best_rank = rank;
        }
    }
    return best;
}

/// Add an axis with its ticks and numbers.
/// @param taken Boxes of the texts so far.
/// @return Its label, for add_captions().
std::optional<SpaceLayout::Caption> SpaceLayout::add_axis(
    Frame& f, std::vector<TextBox>& taken, std::size_t axis) const {
    static constexpr const char* kAxis[] = {"axis-x", "axis-y", "axis-z"};
    static constexpr const char* kTick[] = {"tick-x", "tick-y", "tick-z"};
    static constexpr const char* kNumber[] = {"number-x", "number-y",
                                              "number-z"};
    static constexpr const char* kLabel[] = {"label-x", "label-y",
                                             "label-z"};
    const std::optional<Edge> found = edge(axis, f.scale);
    if (!found) return {};
    const Edge& e = *found;
    f.lines.push_back({e.a, e.b, kAxis[axis]});
    const AxisSettings& s = plot_.axes[axis];
    const double em = theme_.tick_size_pt * kMmPerPt;
    const double length = std::hypot(e.b.x - e.a.x, e.b.y - e.a.y);
    const auto [first, last] = limits_[axis];
    const double low = std::min(first, last), high = std::max(first, last);
    // An axis that points at the viewer.
    if (length < 1.5 * em) return {};

    struct Mark {
        Point from, to;
        TextBox box;
    };
    auto mark = [&](double value, const std::string& t) {
        Vec3 p = e.from;
        p[axis] = place_on(axis, value);
        Mark m;
        m.from = on_page(p, f.scale);
        Vec3 beyond = p;
        for (const std::size_t a : {0u, 1u, 2u}) {
            beyond[a] += 0.01 * e.out[a];
        }
        const Point q = on_page(beyond, f.scale);
        Point way{q.x - m.from.x, q.y - m.from.y};
        const double n = std::hypot(way.x, way.y);
        // Ticks go on in the direction of the grid, unless that runs along
        // the axis or at the viewer.
        if (n > 1e-4 * f.scale && along(way, e.normal) > 0.35 * n) {
            way = {way.x / n, way.y / n};
        } else {
            way = e.normal;
        }
        const double tick = theme_.tick_length_pt * kMmPerPt;
        m.to = {m.from.x + tick * way.x, m.from.y + tick * way.y};
        m.box.w = width(t, em);
        m.box.h = capital(em);
        const double d =
            theme_.tick_pad_pt * kMmPerPt + m.box.reach(e.normal);
        m.box.at = {m.to.x + d * e.normal.x, m.to.y + d * e.normal.y};
        return m;
    };
    auto clear = [&](const TextBox& b) {
        return std::ranges::none_of(taken, [&](const TextBox& o) {
            return b.near(o, 0.3 * em);
        });
    };

    // As many ticks as leave space between their numbers.
    Ticks ticks;
    std::vector<Mark> marks;
    auto fits = [&] {
        marks.clear();
        std::vector<TextBox> own;
        for (std::size_t i = 0; i < ticks.at.size(); ++i) {
            marks.push_back(mark(ticks.at[i], ticks.labels[i]));
            if (!ticks.labels[i].empty()) own.push_back(marks[i].box);
        }
        for (std::size_t i = 0; i + 1 < own.size(); ++i) {
            if (own[i].near(own[i + 1], 0.6 * em)) return false;
        }
        return true;
    };
    if (s.ticks) {
        ticks = own_ticks(s, low, high);
        (void)fits();
    } else {
        for (int n = kMostSteps; n >= 1; --n) {
            ticks = linear_ticks(low, high, n);
            // The only tick may come from a step of 0.5: "0.0".
            if (ticks.at.size() == 1) {
                ticks = ticks_at(std::array{ticks.at[0]});
            }
            if (fits()) break;
        }
    }
    // Leave out single numbers that are still too close to others, such as
    // those of another axis at a corner, but keep their ticks.
    f.ticks[axis] = ticks.at;
    double far = 0.0;  // from the edge to the outermost number
    for (std::size_t i = 0; i < marks.size(); ++i) {
        const Mark& m = marks[i];
        f.lines.push_back({m.from, m.to, kTick[axis]});
        far = std::max(far, along({m.to.x - e.a.x, m.to.y - e.a.y},
                                  e.normal));
        if (ticks.labels[i].empty() || !clear(m.box)) continue;
        taken.push_back(m.box);
        far = std::max(far, along({m.box.at.x - e.a.x, m.box.at.y - e.a.y},
                                  e.normal) + m.box.reach(e.normal));
        f.labels.push_back({m.box.at, theme_.tick_size_pt, ticks.labels[i],
                            theme_.tick_text, 0.0, kNumber[axis]});
    }

    // A power of ten that the numbers leave out follows the label.
    std::string text = s.label;
    if (!ticks.note.empty()) {
        text += (text.empty() ? "" : "  ") + ticks.note;
    }
    if (text.empty()) return {};
    const double size = theme_.label_size_pt * kMmPerPt;
    TextBox box;
    box.w = width(text, size);
    // Capital height and the depth of letters on both sides of the middle.
    box.h = capital(size) + 2.0 * kDescent * size;
    Label l{{}, theme_.label_size_pt, text, theme_.text, 0.0, kLabel[axis]};
    // Along the axis; short names of x and y stay upright.
    if (axis == 2 || box.w > 1.5 * size) {
        box.way = {(e.b.x - e.a.x) / length, (e.b.y - e.a.y) / length};
        l.angle = std::atan2(box.way.y, box.way.x) * 180.0 / std::numbers::pi;
        // Upwards when it is steep, never upside down.
        if (l.angle > 100.0) l.angle -= 180.0;
        if (l.angle <= -80.0) l.angle += 180.0;
    }
    const Point mid{0.5 * (e.a.x + e.b.x), 0.5 * (e.a.y + e.b.y)};
    const double d = far + theme_.label_pad_pt * kMmPerPt -
                     kDescent * size + box.reach(e.normal);
    box.at = {mid.x + d * e.normal.x, mid.y + d * e.normal.y};
    const double step = std::max(length, box.w) / (8.0 * length);
    return Caption{std::move(l), box,
                   {step * (e.b.x - e.a.x), step * (e.b.y - e.a.y)},
                   {0.25 * size * e.normal.x, 0.25 * size * e.normal.y}};
}

/// Add labels so that none is close to another text.
/// @param captions One or two of them.
/// @param beside   When two meet at a corner, move them apart along their
///                 axes; else the second goes below the first.
void SpaceLayout::add_captions(Frame& f, std::vector<TextBox>& taken,
                               std::vector<Caption> captions,
                               bool beside) const {
    if (captions.empty()) return;
    const double gap = 0.1 * theme_.tick_size_pt * kMmPerPt;
    auto moved = [](const Caption& c, int along_axis, int out) {
        TextBox b = c.box;
        b.at.x += along_axis * c.side.x + out * c.outward.x;
        b.at.y += along_axis * c.side.y + out * c.outward.y;
        return b;
    };
    auto clear = [&](const TextBox& b, double space) {
        return std::ranges::none_of(taken, [&](const TextBox& o) {
            return b.near(o, space);
        });
    };
    constexpr int kFarthest = 100;
    std::vector<TextBox> places;
    for (const Caption& c : captions) {
        int out = 0;
        while (out < kFarthest && !clear(moved(c, 0, out), gap)) ++out;
        places.push_back(moved(c, 0, out));
    }
    if (places.size() == 2 && places[0].near(places[1], 4.0 * gap)) {
        // The smallest move of both.
        constexpr int kMost = 6;
        int least = 2 * kMost * kMost + 1;
        for (int a = -kMost; a <= kMost && beside; ++a) {
            const TextBox first = moved(captions[0], a, 0);
            if (!clear(first, gap)) continue;
            for (int b = -kMost; b <= kMost; ++b) {
                const TextBox second = moved(captions[1], b, 0);
                if (a * a + b * b >= least || !clear(second, gap) ||
                    first.near(second, 4.0 * gap)) {
                    continue;
                }
                least = a * a + b * b;
                places = {first, second};
            }
        }
        for (int out = 0; out < kFarthest; ++out) {
            if (!places[0].near(places[1], 4.0 * gap)) break;
            const TextBox second = moved(captions[1], 0, out);
            if (clear(second, gap)) places[1] = second;
        }
    }
    for (std::size_t i = 0; i < captions.size(); ++i) {
        captions[i].label.at = places[i].at;
        taken.push_back(places[i]);
        f.labels.push_back(std::move(captions[i].label));
    }
}

/// Lay out everything around a box of this size.
/// @param beside See add_captions().
SpaceLayout::Frame SpaceLayout::arrange(double scale, bool beside) const {
    Frame f;
    f.scale = scale;
    double x0 = 0.0, x1 = 0.0, y0 = 0.0, y1 = 0.0;
    for (int i = 0; i < 8; ++i) {
        const Point p =
            on_page(corner((i & 1) != 0, (i & 2) != 0, (i & 4) != 0), scale);
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
    }
    f.outline = {x0, y0, x1 - x0, y1 - y0};
    const double line = 0.5 * theme_.frame_width_pt * kMmPerPt;
    f.content = Drawing::grown(f.outline, line);
    std::vector<TextBox> taken;
    std::array<std::optional<Caption>, 3> labels;
    // The height axis first: it has the fewest places.
    for (const std::size_t a : {2u, 0u, 1u}) labels[a] = add_axis(f, taken, a);
    std::vector<Caption> height, others;
    if (labels[2]) height.push_back(std::move(*labels[2]));
    for (const std::size_t a : {0u, 1u}) {
        if (labels[a]) others.push_back(std::move(*labels[a]));
    }
    add_captions(f, taken, std::move(height), beside);
    add_captions(f, taken, std::move(others), beside);
    const double em = theme_.tick_size_pt * kMmPerPt;
    std::vector<Rect> boxes;
    for (const TextBox& b : taken) {
        // Letters below the baseline, also in names used as ticks.
        const double h = b.reach({0.0, 1.0}) + kDescent * em;
        const Rect r = around(b.at, 2.0 * b.reach({1.0, 0.0}), 2.0 * h);
        boxes.push_back(r);
        f.content = joined(f.content, r);
    }
    for (const Line& l : f.lines) {
        for (const Point p : {l.a, l.b}) {
            f.content = joined(f.content, around(p, 2.0 * line, 2.0 * line));
        }
    }
    f.all = f.content;
    if (plot_.colorbar && !plot_.surfaces.empty()) {
        const SurfaceOptions& o = plot_.surfaces.back().options;
        f.bar.emplace(Bar{mappers_.back(), o.cmap.value_or(theme_.colormap),
                          o.scale, 1.0});
        make_bar_ticks(*f.bar, *plot_.colorbar, theme_, f.outline.height);
        const Margins m = bar_margins(*f.bar, *plot_.colorbar, theme_,
                                      f.outline.height);
        // Texts below the box may reach under the bar.
        Rect bar{f.outline.x + f.outline.width + line,
                 f.outline.y - m.bottom, m.right,
                 f.outline.height + m.bottom + m.top};
        for (const Rect& r : boxes) {
            if (r.y < bar.y + bar.height && bar.y < r.y + r.height) {
                bar.x = std::max(bar.x, r.x + r.width);
            }
        }
        f.bar_from = bar.x;
        f.all = joined(f.all, bar);
    }
    return f;
}

/// The largest size that fits into the cell, or one below kMinBox.
double SpaceLayout::largest(bool beside) const {
    const Rect unit = arrange(1.0, beside).outline;
    auto fits = [&](double scale) {
        const Rect all = arrange(scale, beside).all;
        return all.width <= cell_.width && all.height <= cell_.height;
    };
    // The room for labels does not simply grow with the box, because they
    // give way to each other: go down from the largest size.
    double low = std::min(cell_.width / unit.width,
                          cell_.height / unit.height);
    double high = low;
    while (low * unit.width >= kMinBox && !fits(low)) {
        high = low;
        low *= 0.95;
    }
    for (int i = 0; i < 12 && low < high; ++i) {
        const double scale = 0.5 * (low + high);
        (fits(scale) ? low : high) = scale;
    }
    return low;
}

bool SpaceLayout::place(const Rect& cell) {
    cell_ = cell;
    const double beside = largest(true), below = largest(false);
    // Labels side by side look better, unless they cost much room.
    const bool wide = beside >= 0.9 * below;
    frame_ = arrange(wide ? beside : below, wide);
    if (!(frame_.outline.width >= kMinBox)) return false;
    middle_ = {cell.x + 0.5 * (cell.width - frame_.all.width) - frame_.all.x,
               cell.y + 0.5 * (cell.height - frame_.all.height) -
                   frame_.all.y};
    return true;
}

// ---- Drawing -------------------------------------------------------------

void SpaceLayout::draw_walls() {
    std::vector<Item>& items = drawing_.sheet_.items;
    auto spot = [&](Vec3 p) {
        const Point q = on_page(p, frame_.scale);
        return Point{middle_.x + q.x, middle_.y + q.y};
    };
    const Stroke thin{.width_mm = theme_.grid_width_pt * kMmPerPt,
                      .color = theme_.grid};
    for (const bool lines : {false, true}) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            for (const bool upper : {false, true}) {
                if (!camera_.behind(axis, upper)) continue;
                const std::size_t u = (axis + 1) % 3, v = (axis + 2) % 3;
                Vec3 p;
                p[axis] = upper ? half_[axis] : -half_[axis];
                if (!lines) {
                    std::vector<Point> q;
                    for (const auto& [a, b] :
                         {std::pair{-1.0, -1.0}, std::pair{1.0, -1.0},
                          std::pair{1.0, 1.0}, std::pair{-1.0, 1.0}}) {
                        p[u] = a * half_[u];
                        p[v] = b * half_[v];
                        q.push_back(spot(p));
                    }
                    PathItem wall = polyline(q, true, thin, "wall");
                    wall.fill = theme_.panel;
                    items.emplace_back(std::move(wall));
                    continue;
                }
                if (!plot_.grid) continue;
                for (const auto& [across, over] :
                     {std::pair{u, v}, std::pair{v, u}}) {
                    for (const double value : frame_.ticks[across]) {
                        p[across] = place_on(across, value);
                        p[over] = -half_[over];
                        const Point a = spot(p);
                        p[over] = half_[over];
                        const Point b = spot(p);
                        items.emplace_back(polyline(
                            std::vector<Point>{a, b}, false, thin, "grid"));
                    }
                }
            }
        }
    }
}

void SpaceLayout::draw_surfaces() {
    std::vector<Mesh> meshes;
    for (std::size_t n = 0; n < plot_.surfaces.size(); ++n) {
        const SurfacePlot& s = plot_.surfaces[n];
        const auto most = static_cast<std::size_t>(s.options.max_cells);
        const std::vector<std::size_t> rows =
            thinned(static_cast<std::size_t>(s.rows), most);
        const std::vector<std::size_t> columns =
            thinned(static_cast<std::size_t>(s.columns), most);
        Mesh m;
        m.rows = rows.size();
        m.columns = columns.size();
        m.grid = s.grid;
        if (s.options.cmap.value_or(theme_.colormap) == Colormap::RomaO &&
            s.options.scale.scaling != Scaling::Log) {
            m.turn = mappers_[n].upper() - mappers_[n].lower();
        }
        for (const std::size_t i : rows) {
            for (const std::size_t j : columns) {
                const Vec3 p = point(s, i, j);
                m.points.push_back({place_on(0, p.x), place_on(1, p.y),
                                    place_on(2, p.z)});
                m.values.push_back(color_values(
                    s)[i * static_cast<std::size_t>(s.columns) + j]);
            }
        }
        meshes.push_back(std::move(m));
    }
    std::vector<Point> q;
    for (const Patch& p : patches(meshes, camera_, half_)) {
        const SurfaceOptions& o = plot_.surfaces[p.surface].options;
        const Color c = mappers_[p.surface].color(p.value);
        q.clear();
        for (std::size_t i = 0; i < p.count; ++i) {
            const Point a = on_page(p.corners[i], frame_.scale);
            q.push_back({middle_.x + a.x, middle_.y + a.y});
        }
        Stroke edge{.width_mm = kSeam, .color = c};
        if (o.line_color) {
            edge = {.width_mm = o.line_width_pt * kMmPerPt,
                    .color = *o.line_color};
        }
        PathItem item = polyline(q, true, std::move(edge), "cell");
        item.fill = c;
        drawing_.sheet_.items.emplace_back(std::move(item));
    }
}

void SpaceLayout::draw() {
    draw_walls();
    draw_surfaces();
    for (const Line& l : frame_.lines) {
        const Point a{middle_.x + l.a.x, middle_.y + l.a.y};
        const Point b{middle_.x + l.b.x, middle_.y + l.b.y};
        drawing_.ruler(a, b, theme_.frame_width_pt, theme_.frame, l.tag);
        if (a.x != b.x && a.y != b.y) {  // not to whole pixels
            std::get<PathItem>(drawing_.sheet_.items.back()).snap = false;
        }
    }
    for (const Label& l : frame_.labels) {
        drawing_.text({middle_.x + l.at.x, middle_.y + l.at.y}, l.size_pt,
                      l.text, l.color, HAlign::Center, VAlign::Middle, l.tag,
                      FontWeight::Regular, l.angle);
    }
    if (frame_.bar) {
        const Rect panel{middle_.x + frame_.content.x,
                         middle_.y + frame_.outline.y,
                         frame_.bar_from - frame_.content.x,
                         frame_.outline.height};
        draw_bar(drawing_, panel, *frame_.bar, *plot_.colorbar);
    }
    drawing_.text({cell_.x, cell_.y + cell_.height +
                                theme_.title_pad_pt * kMmPerPt},
                  theme_.title_size_pt, plot_.title, theme_.text,
                  HAlign::Left, VAlign::Baseline, "title", FontWeight::Bold);
}

}  // namespace cplotplot::detail
