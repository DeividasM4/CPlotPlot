#include "polar.hpp"

#include <cplotplot/error.hpp>

#include "curve.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace cplotplot::detail {

namespace {

/// Smallest radius that is still drawn [mm].
constexpr double kMinRadius = 2.0;
/// Most rings with a number.
constexpr int kMaxRings = 4;
constexpr double kDegree = std::numbers::pi / 180.0;

Unexpected<Error> invalid(std::string message) {
    return unexpected(Error{code::kFigureInvalid, std::move(message)});
}

bool overlap(const Rect& a, const Rect& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width &&
           a.y < b.y + b.height && b.y < a.y + a.height;
}

/// A rectangle with its middle at @p at.
Rect around(Point at, double w, double h) {
    return {at.x - 0.5 * w, at.y - 0.5 * h, w, h};
}

/// The distance t from the origin along @p way at which a rectangle is
/// @p wanted away, where @p distance grows with t.
template <class Distance>
double solve(double wanted, double most, Distance distance) {
    double low = 0.0, high = most;
    for (int i = 0; i < 40; ++i) {
        const double t = 0.5 * (low + high);
        (distance(t) < wanted ? low : high) = t;
    }
    return high;
}

/// An angle within one turn, 0 included.
double turn(double degrees) {
    const double t = std::fmod(degrees, 360.0);
    return t < 0.0 ? t + 360.0 : t;
}

}  // namespace

PolarLayout::PolarLayout(const PolarPlot& plot, Drawing& drawing)
    : plot_(plot), drawing_(drawing), theme_(drawing.theme_) {
    std::size_t next = 0;
    double low = std::numeric_limits<double>::infinity(), high = -low;
    for (const Series& s : plot.series) {
        const Color c =
            s.color ? *s.color : theme_.cycle[next++ % theme_.cycle.size()];
        colors_.push_back(with_opacity(c, s.opacity));
        for (std::size_t i = 0; i < std::min(s.x.size(), s.y.size()); ++i) {
            if (!std::isfinite(s.x[i]) || !std::isfinite(s.y[i])) continue;
            low = std::min(low, s.y[i]);
            high = std::max(high, s.y[i]);
        }
    }
    if (low > high) {
        low = 0.0;
        high = 1.0;
    }
    if (low >= 0.0) low = 0.0;
    if (high - low <= 1e-12 * std::abs(low)) {  // one value
        const double extra = low != 0.0 ? 0.05 * std::abs(low) : 1.0;
        if (low != 0.0) low -= extra;
        high += extra;
    }
    const double limit = 0.4 * std::numeric_limits<double>::max();
    low_ = std::max(low, -limit);
    high_ = std::min(high, limit);
}

/// Colours and edges of the cells, and the limits that they set.
Expected<void> PolarLayout::make_cells() {
    double low = std::numeric_limits<double>::infinity(), high = -low;
    for (const ImagePlot& im : plot_.images) {
        const std::string name =
            "image " + std::to_string(cells_.size() + 1) + ": ";
        auto mapper = ColorMapper::make(
            im.values, im.options.cmap.value_or(theme_.colormap),
            im.options.scale);
        if (!mapper) return invalid(name + mapper.error().message);
        auto cells = make_polar_mesh(im);
        if (!cells) return invalid(name + cells.error().message);
        mappers_.push_back(*mapper);
        cells_.push_back(std::move(*cells));
        // Cells around the radius 0 do not make it negative.
        const double first = std::ranges::min(im.x);
        low = std::min(low, first < 0.0 ? cells_.back().left : 0.0);
        high = std::max(high, cells_.back().right);
    }
    if (plot_.images.empty()) return {};
    low_ = low;
    high_ = high;
    return {};
}

Expected<void> PolarLayout::check() {
    if (Expected<void> ok = make_cells(); !ok) return ok;
    const AxisSettings& r = plot_.r;
    if (r.limits) {
        const auto [a, b] = *r.limits;
        if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(b - a) ||
            std::abs(b - a) <= 1e-12 * std::max(std::abs(a), std::abs(b))) {
            return invalid("the limits of the radius must be two different "
                           "finite numbers");
        }
    }
    auto finite = [](const std::vector<double>& v) {
        return std::ranges::all_of(v, [](double x) {
            return std::isfinite(x);
        });
    };
    if (r.ticks) {
        if (!finite(*r.ticks)) {
            return invalid("the radius of a ring is not a finite number");
        }
        if (!r.tick_labels.empty() &&
            r.tick_labels.size() != r.ticks->size()) {
            return invalid("as many labels as rings are needed");
        }
    }
    if (plot_.angles) {
        if (!finite(*plot_.angles)) {
            return invalid("an angle tick is not a finite number");
        }
        if (!plot_.angle_labels.empty() &&
            plot_.angle_labels.size() != plot_.angles->size()) {
            return invalid("as many labels as angle ticks are needed");
        }
    }
    if (plot_.number_angle && !std::isfinite(*plot_.number_angle)) {
        return invalid("the angle of the ring numbers is not a finite "
                       "number");
    }
    return {};
}

/// Where an angle of the data points on the page.
Point PolarLayout::direction(double degrees) const {
    double a = plot_.direction == ThetaDirection::Clockwise ? -degrees
                                                            : degrees;
    a += 90.0 * static_cast<double>(plot_.zero);
    a = turn(a);
    // Exact along the axes, so that lines are upright and level.
    if (a == 0.0) return {1.0, 0.0};
    if (a == 90.0) return {0.0, 1.0};
    if (a == 180.0) return {-1.0, 0.0};
    if (a == 270.0) return {0.0, -1.0};
    return {std::cos(a * kDegree), std::sin(a * kDegree)};
}

/// Place of a radius: 0 at the centre, 1 at the circle.
double PolarLayout::fraction(double r) const {
    return (r - inner_) / (edge_ - inner_);
}

Point PolarLayout::spot(double theta, double r) const {
    const double sign =
        plot_.direction == ThetaDirection::Clockwise ? -1.0 : 1.0;
    const double a = sign * theta + 0.5 * std::numbers::pi *
                                        static_cast<double>(plot_.zero);
    // Not so far out that the arithmetic suffers.
    const double d = radius_ * std::min(fraction(r), 1e4);
    return {centre_.x + d * std::cos(a), centre_.y + d * std::sin(a)};
}

bool PolarLayout::place(const Rect& cell) {
    cell_ = cell;
    centre_ = {cell.x + 0.5 * cell.width, cell.y + 0.5 * cell.height};
    radius_ = 0.5 * std::min(cell.width, cell.height);
    return radius_ >= kMinRadius;
}

// ---- Ticks ---------------------------------------------------------------

void PolarLayout::ring_ticks(int intervals) {
    double low = low_, high = high_;
    int steps = intervals;
    if (plot_.r.limits) {
        inner_ = plot_.r.limits->first;
        edge_ = plot_.r.limits->second;
        low = std::min(inner_, edge_);
        high = std::max(inner_, edge_);
    } else if (!plot_.images.empty()) {
        inner_ = low;
        edge_ = high;
    } else {
        const Outward o = outward(low_, high_, intervals);
        if (o.steps > 0) {
            low = o.low;
            high = o.high;
            steps = o.steps;
        }
        inner_ = low;
        edge_ = high;
    }
    Ticks all = plot_.r.ticks ? ticks_at(*plot_.r.ticks)
                              : linear_ticks(low, high, steps);
    if (plot_.r.ticks && !plot_.r.tick_labels.empty()) {
        all.labels = plot_.r.tick_labels;
        all.note.clear();
    }
    // From the outer circle inwards; none at the centre.
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < all.at.size(); ++i) {
        const double t = fraction(all.at[i]);
        if (t > 1e-9 && t < 1.0 + 1e-9) order.push_back(i);
    }
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        return fraction(all.at[a]) > fraction(all.at[b]);
    });
    rings_ = {};
    for (const std::size_t i : order) {
        rings_.at.push_back(all.at[i]);
        rings_.labels.push_back(all.labels[i]);
    }
    if (!order.empty() && !all.note.empty()) {
        rings_.labels[0] += " " + all.note;
    }
}

/// The box of a ring's number, just inside the ring.
Rect PolarLayout::number_box(std::size_t ring, Point way) const {
    const double em = theme_.tick_size_pt * kMmPerPt;
    const double w = width(rings_.labels[ring], em) + 0.3 * em;
    const double h = capital(em) + 0.4 * em;
    const double r = radius_ * fraction(rings_.at[ring]);
    // Distance of the farthest corner from the centre.
    const double t = solve(r - 0.15 * em, r, [&](double d) {
        return std::hypot(std::abs(d * way.x) + 0.5 * w,
                          std::abs(d * way.y) + 0.5 * h);
    });
    return around({centre_.x + t * way.x, centre_.y + t * way.y}, w, h);
}

/// The boxes of all numbers in this direction, from the outer ring inwards.
/// One without a size is not drawn: it has no text, or it is an inner one
/// that would cover the centre, where the lines meet.
std::vector<Rect> PolarLayout::number_boxes(Point way) const {
    const double em = theme_.tick_size_pt * kMmPerPt;
    std::vector<Rect> boxes(rings_.at.size());
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        if (rings_.labels[i].empty()) continue;
        const Rect b = number_box(i, way);
        const double x = std::clamp(centre_.x, b.x, b.x + b.width);
        const double y = std::clamp(centre_.y, b.y, b.y + b.height);
        const bool central = std::hypot(x - centre_.x, y - centre_.y) < em;
        if (i == 0 || !central) boxes[i] = b;
    }
    return boxes;
}

/// Whether the numbers stay clear of each other and inside their rings when
/// they stand in this direction.
bool PolarLayout::fits(Point way) const {
    const double em = theme_.tick_size_pt * kMmPerPt;
    const std::vector<Rect> boxes = number_boxes(way);
    int central = 0;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const Rect& b = boxes[i];
        if (!(b.width > 0.0)) {
            // Only the innermost number may be missing.
            if (!rings_.labels[i].empty() && ++central > 1) return false;
            continue;
        }
        const double far = std::hypot(
            std::abs(b.x + 0.5 * b.width - centre_.x) + 0.5 * b.width,
            std::abs(b.y + 0.5 * b.height - centre_.y) + 0.5 * b.height);
        // A number larger than its ring stands in the centre.
        if (far > radius_ * fraction(rings_.at[i]) - 0.1 * em) return false;
        for (std::size_t k = 0; k < i; ++k) {
            if (boxes[k].width > 0.0 && overlap(b, boxes[k])) return false;
        }
    }
    return true;
}

bool PolarLayout::numbers_fit() const {
    return std::ranges::any_of(number_ways(),
                               [this](Point way) { return fits(way); });
}

void PolarLayout::angle_ticks() {
    spokes_.clear();
    labels_.clear();
    std::vector<double> at;
    if (plot_.angles) {
        at = *plot_.angles;
    } else {
        for (int i = 0; i < 8; ++i) at.push_back(45.0 * i);
    }
    const Ticks numbers = ticks_at(at);
    std::vector<std::string> texts = plot_.angle_labels;
    if (texts.empty()) {
        for (const std::string& t : numbers.labels) texts.push_back(t + "°");
    }
    std::vector<AngleLabel> all;
    for (std::size_t i = 0; i < at.size(); ++i) {
        // 360 is 0 again.
        const bool again = std::ranges::any_of(spokes_, [&](double other) {
            const double d = turn(at[i] - other);
            return d < 1e-6 || d > 360.0 - 1e-6;
        });
        if (again) continue;
        spokes_.push_back(at[i]);
        const Point way = direction(at[i]);
        all.push_back({std::atan2(way.y, way.x), texts[i]});
    }
    // All labels, or every second, fourth ... until none is close to
    // another.
    const double em = theme_.tick_size_pt * kMmPerPt;
    for (std::size_t every = 1;; every *= 2) {
        labels_.clear();
        for (std::size_t i = 0; i < all.size(); i += every) {
            labels_.push_back(all[i]);
        }
        bool clear = true;
        for (std::size_t i = 0; i < labels_.size() && clear; ++i) {
            const Rect b = Drawing::grown(label_box(labels_[i]), 0.2 * em);
            for (std::size_t k = 0; k < i; ++k) {
                clear = clear &&
                        !overlap(b, Drawing::grown(label_box(labels_[k]),
                                                   0.2 * em));
            }
        }
        if (clear || labels_.size() < 2) return;
    }
}

void PolarLayout::make_ticks() {
    angle_ticks();
    for (int n = kMaxRings; n >= 1; --n) {
        ring_ticks(n);
        if (numbers_fit()) return;
        if (plot_.r.ticks) break;
    }
    // Rings set by the user, or a single one that is too small: keep the
    // rings and leave numbers out, the outermost last.
    const std::vector<std::string> all = rings_.labels;
    for (std::size_t every = 2; every <= 2 * all.size(); every *= 2) {
        for (std::size_t i = 0; i < all.size(); ++i) {
            rings_.labels[i] = i % every == 0 ? all[i] : "";
        }
        if (numbers_fit()) return;
    }
    for (std::string& t : rings_.labels) t.clear();
}

// ---- Places --------------------------------------------------------------

/// The box of a label, everywhere the same distance from the circle.
Rect PolarLayout::label_box(const AngleLabel& l) const {
    const double em = theme_.tick_size_pt * kMmPerPt;
    const double w = width(l.text, em), h = capital(em);
    const double gap =
        (0.5 * theme_.tick_length_pt + theme_.tick_pad_pt) * kMmPerPt;
    const Point way{std::cos(l.angle), std::sin(l.angle)};
    const double t =
        solve(radius_ + gap, radius_ + gap + w + h, [&](double d) {
            return std::hypot(
                std::max(std::abs(d * way.x) - 0.5 * w, 0.0),
                std::max(std::abs(d * way.y) - 0.5 * h, 0.0));
        });
    return around({centre_.x + t * way.x, centre_.y + t * way.y}, w, h);
}

LegendBox PolarLayout::legend_box() const {
    const LegendOptions& o = *plot_.legend;
    std::vector<Entry> entries = drawing_.by_hand(o.entries, o.marker_scale);
    if (entries.empty()) {
        drawing_.from_series(plot_.series, colors_, o.marker_scale, entries);
    }
    const bool below = o.loc == Loc::Best || o.loc == Loc::OutsideBelow;
    if (o.columns <= 0 && !below) {
        return o.loc == Loc::OutsideRight
                   ? drawing_.legend_box(std::move(entries), legend_columns,
                                         o.title)
                   : drawing_.inside_legend(entries, size(), size(), o.title);
    }
    int n = o.columns > 0 ? o.columns : static_cast<int>(entries.size());
    // As many columns as fit below the panel with its labels.
    const double room =
        std::max(cell_.width, 2.0 * radius_ + margins_.left + margins_.right);
    for (;; --n) {
        LegendBox box = drawing_.legend_box(entries, n, o.title);
        if (o.columns > 0 || n <= 1 || box.width <= room) return box;
    }
}

Rect PolarLayout::outside_legend(const LegendBox& box) const {
    if (plot_.legend->loc == Loc::OutsideRight) {
        return {centre_.x + radius_ + legend_gap_,
                centre_.y + radius_ - box.height, box.width, box.height};
    }
    return {centre_.x - 0.5 * box.width,
            centre_.y - radius_ - legend_gap_ - box.height, box.width,
            box.height};
}

Margins PolarLayout::measure() {
    const double half_line = 0.5 * theme_.frame_width_pt * kMmPerPt;
    const double low = kDescent * theme_.tick_size_pt * kMmPerPt;
    Margins m{half_line, half_line, half_line, half_line};
    for (const AngleLabel& l : labels_) {
        if (l.text.empty()) continue;
        const Rect b = label_box(l);
        m.left = std::max(m.left, centre_.x - radius_ - b.x);
        m.right = std::max(m.right, b.x + b.width - centre_.x - radius_);
        m.bottom = std::max(m.bottom, centre_.y - radius_ - b.y + low);
        m.top = std::max(m.top, b.y + b.height - centre_.y - radius_);
    }
    margins_ = m;
    if (!plot_.title.empty()) {
        m.top += theme_.title_pad_pt * kMmPerPt +
                 capital(theme_.title_size_pt * kMmPerPt);
    }
    if (plot_.legend) {
        const LegendBox box = legend_box();
        if (!box.entries.empty()) {
            if (plot_.legend->loc == Loc::OutsideRight) {
                legend_gap_ = m.right + theme_.panel_gap_pt * kMmPerPt;
                m.right = legend_gap_ + box.width;
                // It hangs down from the top of the circle.
                m.bottom = std::max(
                    m.bottom, box.height - radius_ - 0.5 * cell_.height);
            } else if (plot_.legend->loc == Loc::Best ||
                       plot_.legend->loc == Loc::OutsideBelow) {
                legend_gap_ = m.bottom + 0.5 * box.em;
                m.bottom = legend_gap_ + box.height;
                const double over = 0.5 * (box.width - cell_.width);
                m.left = std::max(m.left, over);
                m.right = std::max(m.right, over);
            }
        }
    }
    return m;
}

/// How much data some rectangles cover: line length plus marker widths.
double PolarLayout::covered(const std::vector<Rect>& boxes) const {
    double sum = 0.0;
    for (const Series& s : plot_.series) {
        const double size = s.marker == Marker::None
                                ? 0.0
                                : s.marker_size_pt.value_or(
                                      theme_.marker_size_pt) * kMmPerPt;
        Point last{};
        bool have = false;
        for (std::size_t i = 0; i < s.x.size(); ++i) {
            const Point q = fraction(s.y[i]) < 0.0 ? centre_
                                                   : spot(s.x[i], s.y[i]);
            const bool ok = std::isfinite(q.x) && std::isfinite(q.y);
            for (const Rect& r : boxes) {
                if (!ok) break;
                if (s.line && have) sum += length_inside(last, q, r);
                const Rect near = Drawing::grown(r, 0.5 * size);
                if (size > 0.0 && q.x >= near.x && q.y >= near.y &&
                    q.x <= near.x + near.width &&
                    q.y <= near.y + near.height) {
                    sum += size;
                }
            }
            last = q;
            have = ok;
        }
    }
    return sum;
}

/// Directions for the ring numbers: half way between two spokes.
std::vector<Point> PolarLayout::number_ways() const {
    if (plot_.number_angle) return {direction(*plot_.number_angle)};
    std::vector<double> at;
    for (const double a : spokes_) at.push_back(turn(a));
    if (at.empty()) at = {0.0, 90.0, 180.0, 270.0};
    std::ranges::sort(at);
    const std::size_t step = 1 + (at.size() - 1) / 12;
    std::vector<Point> ways;
    for (std::size_t i = 0; i < at.size(); i += step) {
        const double next = i + 1 < at.size() ? at[i + 1] : at[0] + 360.0;
        ways.push_back(direction(0.5 * (at[i] + next)));
    }
    return ways;
}

/// The one where the numbers fit and cover least data.
Point PolarLayout::number_way() const {
    std::vector<Point> ways = number_ways();
    std::erase_if(ways, [this](Point way) { return !fits(way); });
    Point best = ways.empty() ? Point{1.0, 0.0} : ways[0];
    if (ways.size() < 2) return best;
    double least = std::numeric_limits<double>::infinity();
    for (const Point way : ways) {
        std::vector<Rect> boxes = number_boxes(way);
        std::erase_if(boxes, [](const Rect& b) { return !(b.width > 0.0); });
        const double cost = covered(boxes);
        if (cost < least - 1e-6) {
            least = cost;
            best = way;
        }
    }
    return best;
}

// ---- Drawing -------------------------------------------------------------

void PolarLayout::draw_series(const Series& s, Color color) {
    const double line_pt = s.line_width_pt.value_or(theme_.line_width_pt);
    // Points at the outer value but for rounding are inside.
    const double inside = radius_ * (1.0 + 1e-9);
    if (s.line) {
        const Stroke stroke = line_stroke(line_pt, color, s.dash);
        double period = 0.0;
        for (const double d : stroke.dash_mm) period += d;
        std::vector<Point> run;
        auto flush = [&] {
            std::vector<Point> line = simplify(run, 0.01);
            run.clear();
            if (line.empty()) return;
            if (line.size() == 1) line.push_back(line[0]);
            for (const Piece& piece : cut_circle(line, centre_, inside)) {
                PathItem p = polyline(piece.points, false, stroke, "line");
                if (period > 0.0) {
                    p.stroke->dash_offset_mm =
                        std::fmod(piece.before, period);
                }
                // No round end beyond the circle where the line is cut.
                if (piece.points.front() != line.front() ||
                    piece.points.back() != line.back()) {
                    p.stroke->cap = LineCap::Butt;
                }
                drawing_.sheet_.items.emplace_back(std::move(p));
            }
        };
        for (std::size_t i = 0; i < s.x.size(); ++i) {
            if (std::isfinite(s.x[i]) && std::isfinite(s.y[i])) {
                const bool under = fraction(s.y[i]) < 0.0;
                run.push_back(under ? centre_ : spot(s.x[i], s.y[i]));
            } else {
                flush();
            }
        }
        flush();
    }
    if (s.marker == Marker::None) return;
    MarkerItem m;
    m.shape = drawing_.marker(
        s.marker, s.marker_size_pt.value_or(theme_.marker_size_pt) * kMmPerPt,
        color, line_pt * kMmPerPt, s.hollow);
    m.tag = "points";
    for (std::size_t i = 0; i < s.x.size(); ++i) {
        if (!std::isfinite(s.x[i]) || !std::isfinite(s.y[i])) continue;
        const double t = fraction(s.y[i]);
        if (t < -1e-9 || t > 1.0 + 1e-9) continue;
        m.at.push_back(spot(s.x[i], s.y[i]));
    }
    if (!m.at.empty()) drawing_.sheet_.items.emplace_back(std::move(m));
}

void PolarLayout::draw_numbers() {
    std::vector<Item>& items = drawing_.sheet_.items;
    const std::vector<Rect> numbers = number_boxes(number_way());
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        const Rect& b = numbers[i];
        if (!(b.width > 0.0)) continue;
        items.emplace_back(filled(rectangle(b), theme_.legend_background,
                                  "number-panel"));
        drawing_.text({b.x + 0.5 * b.width, b.y + 0.5 * b.height},
                      theme_.tick_size_pt, rings_.labels[i],
                      theme_.tick_text, HAlign::Center, VAlign::Middle,
                      "number-r");
    }
}

void PolarLayout::draw_cells() {
    const Dial dial{
        .centre = centre_,
        .radius = radius_,
        .inner = inner_,
        .edge = edge_,
        .zero = 0.5 * std::numbers::pi * static_cast<double>(plot_.zero),
        .clockwise = plot_.direction == ThetaDirection::Clockwise};
    for (std::size_t i = 0; i < cells_.size(); ++i) {
        drawing_.sheet_.items.emplace_back(
            draw_polar_mesh(plot_.images[i], cells_[i], mappers_[i], dial));
    }
}

void PolarLayout::draw() {
    std::vector<Item>& items = drawing_.sheet_.items;
    items.emplace_back(
        circle(centre_, radius_, std::nullopt, theme_.panel, "panel"));
    draw_cells();
    if (plot_.grid_shown()) {
        const Stroke thin{.width_mm = theme_.grid_width_pt * kMmPerPt,
                          .color = theme_.grid};
        for (const double r : rings_.at) {
            const double t = fraction(r);
            if (t > 1.0 - 1e-6) continue;  // the outer circle itself
            items.emplace_back(circle(centre_, t * radius_, thin,
                                      std::nullopt, "ring"));
        }
        for (const double a : spokes_) {
            const Point way = direction(a);
            drawing_.ruler(centre_, {centre_.x + radius_ * way.x,
                                     centre_.y + radius_ * way.y},
                           theme_.grid_width_pt, theme_.grid, "spoke");
            if (way.x != 0.0 && way.y != 0.0) {  // not to whole pixels
                std::get<PathItem>(items.back()).snap = false;
            }
        }
    }
    if (!plot_.numbers_above) draw_numbers();
    for (std::size_t i = 0; i < plot_.series.size(); ++i) {
        draw_series(plot_.series[i], colors_[i]);
    }
    items.emplace_back(
        circle(centre_, radius_,
               Stroke{.width_mm = theme_.frame_width_pt * kMmPerPt,
                      .color = theme_.frame},
               std::nullopt, "circle"));
    if (plot_.numbers_above) draw_numbers();
    double left = centre_.x - radius_;
    double top = centre_.y + radius_;
    for (const AngleLabel& l : labels_) {
        const Rect b = label_box(l);
        if (!l.text.empty()) {
            left = std::min(left, b.x);
            top = std::max(top, b.y + b.height);
        }
        drawing_.text({b.x + 0.5 * b.width, b.y + 0.5 * b.height},
                      theme_.tick_size_pt, l.text, theme_.tick_text,
                      HAlign::Center, VAlign::Middle, "label-theta");
    }
    drawing_.text({std::min(left, cell_.x),
                   top + theme_.title_pad_pt * kMmPerPt},
                  theme_.title_size_pt, plot_.title, theme_.text,
                  HAlign::Left, VAlign::Baseline, "title", FontWeight::Bold);
    if (!plot_.legend) return;
    const LegendBox box = legend_box();
    if (box.entries.empty()) return;
    const Rect square{centre_.x - radius_, centre_.y - radius_,
                      2.0 * radius_, 2.0 * radius_};
    switch (plot_.legend->loc) {
    case Loc::Best:
    case Loc::OutsideBelow:
        drawing_.draw_legend(box, {centre_.x - 0.5 * box.width,
                                   square.y - legend_gap_});
        return;
    case Loc::OutsideRight:
        drawing_.draw_legend(box, {square.x + square.width + legend_gap_,
                                   square.y + square.height});
        return;
    default: break;
    }
    const Point at = drawing_.corner(square, box, plot_.legend->loc);
    items.emplace_back(filled(
        rectangle({at.x, at.y - box.height, box.width, box.height}),
        theme_.legend_background, "legend"));
    drawing_.draw_legend(box, at);
}

}  // namespace cplotplot::detail
