#include <cplotplot/error.hpp>
#include <cplotplot/image.hpp>

#include "curve.hpp"
#include "glyph_outline.hpp"
#include "writer_common.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>

namespace cplotplot {

namespace {

/// Steps per pixel of the coordinate grid.
constexpr std::int64_t kGrid = 256;
/// Sample lines per pixel row.
constexpr std::int64_t kLines = 16;
/// Grid steps between two sample lines.
constexpr std::int64_t kLineStep = kGrid / kLines;
/// Coverage of a full pixel.
constexpr std::int64_t kFull = kGrid * kLines;
/// Largest distance of a flattened curve from the true one [pixels].
constexpr double kFlatness = 0.02;
/// Coordinates are limited to this many pixels, so that products of two
/// differences fit 64 bits.
constexpr double kMaxPixel = 4.0e6;

/// A polyline in pixels, y down.
struct Line {
    std::vector<Point> points;
    bool closed{false};
};

Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point operator*(double k, Point a) { return {k * a.x, k * a.y}; }
double dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
double cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }
double length(Point a) { return std::sqrt(dot(a, a)); }

/// Number of straight pieces for a curve whose second differences are at
/// most @p bend: the error of n pieces is bend / (8 n^2) times the degree
/// factor already in @p bend.
int pieces(double bend) {
    const double n = std::ceil(std::sqrt(bend / (8.0 * kFlatness)));
    return static_cast<int>(std::clamp(n, 1.0, 500.0));
}

void flatten_cubic(std::vector<Point>& out, Point a, Point b, Point c,
                   Point d) {
    const double bend = 6.0 * std::max(length(a - 2.0 * b + c),
                                       length(b - 2.0 * c + d));
    const int n = pieces(bend);
    for (int i = 1; i < n; ++i) {
        const double t = static_cast<double>(i) / n;
        const double u = 1.0 - t;
        out.push_back((u * u * u) * a + (3.0 * u * u * t) * b +
                      (3.0 * u * t * t) * c + (t * t * t) * d);
    }
    out.push_back(d);
}

void flatten_quad(std::vector<Point>& out, Point a, Point b, Point c) {
    const int n = pieces(2.0 * length(a - 2.0 * b + c));
    for (int i = 1; i < n; ++i) {
        const double t = static_cast<double>(i) / n;
        const double u = 1.0 - t;
        out.push_back((u * u) * a + (2.0 * u * t) * b + (t * t) * c);
    }
    out.push_back(c);
}

/// Collects polygons and fills their union.
class Canvas {
public:
    Canvas(int width, int height) : w_(width), h_(height) {
        image_.width = width;
        image_.height = height;
        image_.rgba.assign(4 * static_cast<std::size_t>(width) *
                               static_cast<std::size_t>(height), 0);
        reset_clip();
        cover_.resize(static_cast<std::size_t>(width) + 2);
        steps_.resize(static_cast<std::size_t>(width) + 2);
    }

    Image take() { return std::move(image_); }

    void reset_clip() {
        clip_x0_ = 0;
        clip_y0_ = 0;
        clip_x1_ = w_ * kGrid;
        clip_y1_ = h_ * kGrid;
    }

    /// Limit drawing to a rectangle given by two corners [pixels].
    void set_clip(Point low, Point high) {
        reset_clip();
        clip_x0_ = std::max(clip_x0_, grid(low.x));
        clip_y0_ = std::max(clip_y0_, grid(low.y));
        clip_x1_ = std::min(clip_x1_, grid(high.x));
        clip_y1_ = std::min(clip_y1_, grid(high.y));
    }

    /// Add a closed polygon to the shape being built.
    void polygon(const Point* p, std::size_t n) {
        if (n < 2) return;
        std::int64_t ax = grid(p[n - 1].x), ay = grid(p[n - 1].y);
        for (std::size_t i = 0; i < n; ++i) {
            const std::int64_t bx = grid(p[i].x), by = grid(p[i].y);
            edge(ax, ay, bx, by);
            ax = bx;
            ay = by;
        }
    }
    void polygon(const std::vector<Point>& p) { polygon(p.data(), p.size()); }

    /// Paint the shape (non-zero winding rule) and start a new one.
    void fill(Color color) {
        std::sort(edges_.begin(), edges_.end(),
                  [](const Edge& a, const Edge& b) {
                      return a.first < b.first;
                  });
        std::size_t next = 0;
        active_.clear();
        std::int64_t line = edges_.empty() ? 0 : edges_.front().first;
        while (next < edges_.size() || !active_.empty()) {
            if (active_.empty()) line = edges_[next].first;
            const std::int64_t row = line / kLines;
            bool any = false;
            for (; line < (row + 1) * kLines; ++line) {
                while (next < edges_.size() && edges_[next].first == line) {
                    active_.push_back(edges_[next++]);
                    active_.back().start();
                }
                std::erase_if(active_, [line](const Edge& e) {
                    return e.last <= line;
                });
                any = sample() || any;
                if (active_.empty() && next == edges_.size()) {
                    line = (row + 1) * kLines;
                    break;
                }
            }
            if (any) blend(row, color);
        }
        edges_.clear();
    }

    /// Paint an image over the rectangle between two corners [pixels].
    /// Every pixel gets the average of the part of the image it covers.
    void image(const Image& im, Point low, Point high) {
        const std::vector<Span> across =
            spans(grid(low.x), grid(high.x), im.width, clip_x0_, clip_x1_);
        const std::vector<Span> down =
            spans(grid(low.y), grid(high.y), im.height, clip_y0_, clip_y1_);
        const std::int64_t part = kLines * std::int64_t{im.width} *
                                  im.height * 255;  // 1 / kFull of a pixel
        for (const Span& y : down) {
            std::uint8_t* row = image_.rgba.data() +
                                4 * static_cast<std::size_t>(y.pixel) *
                                    static_cast<std::size_t>(w_);
            for (const Span& x : across) {
                std::int64_t rgb[3] = {0, 0, 0}, alpha = 0;
                for (std::int64_t j = y.first; j < y.last; ++j) {
                    const std::uint8_t* from =
                        im.rgba.data() + 4 * static_cast<std::size_t>(
                                                 j * im.width + x.first);
                    const std::int64_t tall = y.share(j);
                    for (std::int64_t i = x.first; i < x.last;
                         ++i, from += 4) {
                        const std::int64_t a = tall * x.share(i) * from[3];
                        alpha += a;
                        for (int c = 0; c < 3; ++c) rgb[c] += a * from[c];
                    }
                }
                if (alpha == 0) continue;
                auto mean = [&](std::int64_t sum) {
                    return static_cast<std::uint8_t>((sum + alpha / 2) /
                                                     alpha);
                };
                mix(row + 4 * x.pixel,
                    {mean(rgb[0]), mean(rgb[1]), mean(rgb[2]), 255},
                    (alpha + part / 2) / part);
            }
        }
    }

private:
    /// The cells of an image that one row or column of pixels covers. In
    /// units of 1 / cells of a grid step, all edges are whole numbers.
    struct Span {
        std::int64_t pixel;       ///< Row or column.
        std::int64_t low, high;   ///< The covered stretch.
        std::int64_t origin, step;  ///< Cell i starts at origin + i step.
        std::int64_t first, last;   ///< Cells first <= i < last.

        /// Length of the stretch inside a cell.
        [[nodiscard]] std::int64_t share(std::int64_t i) const {
            const std::int64_t a = origin + i * step;
            return std::min(high, a + step) - std::max(low, a);
        }
    };

    /// @p a and @p b are the image's edges, @p from and @p to the clip's
    /// [grid steps].
    static std::vector<Span> spans(std::int64_t a, std::int64_t b,
                                   std::int64_t cells, std::int64_t from,
                                   std::int64_t to) {
        std::vector<Span> out;
        const std::int64_t begin = std::max(a, from);
        const std::int64_t end = std::min(b, to);
        for (std::int64_t p = begin / kGrid; p * kGrid < end; ++p) {
            Span s{p, std::max(begin, p * kGrid) * cells,
                   std::min(end, (p + 1) * kGrid) * cells, a * cells, b - a,
                   0, 0};
            if (s.low >= s.high) continue;
            s.first = (s.low - s.origin) / s.step;
            s.last = (s.high - s.origin + s.step - 1) / s.step;
            out.push_back(s);
        }
        return out;
    }

    /// One polygon side, for the sample lines first <= line < last.
    struct Edge {
        std::int64_t x0, y0, x1, y1;
        std::int64_t first, last;
        int winding;
        /// Position on the current sample line as x + rest / (y1 - y0), and
        /// its change from one line to the next in the same form.
        std::int64_t x{0}, rest{0}, step{0}, step_rest{0};

        void start() {
            const std::int64_t dy = y1 - y0;
            const std::int64_t y = first * kLineStep + kLineStep / 2;
            const std::int64_t way = (x1 - x0) * (y - y0);
            x = x0 + floor_div(way, dy);
            rest = way - floor_div(way, dy) * dy;
            step = floor_div((x1 - x0) * kLineStep, dy);
            step_rest = (x1 - x0) * kLineStep - step * dy;
        }
        void advance() {
            x += step;
            rest += step_rest;
            if (rest >= y1 - y0) {
                rest -= y1 - y0;
                ++x;
            }
        }
    };
    struct Crossing {
        std::int64_t x;
        int winding;
    };

    /// Crossings of one pixel column, as a linked list in links_.
    struct Column {
        int head{-1};  ///< First link, or -1.
        int sum{0};    ///< Sum of the windings.
        int down{0};   ///< Number of negative ones.
    };
    struct Link {
        Crossing crossing;
        int next;
    };
    /// Sides on one sample line from which sample_dense() is faster.
    static constexpr std::size_t kDense = 256;

    int w_, h_;
    std::vector<Column> columns_;
    std::vector<Link> links_;
    bool any_{false};         ///< the sample line covered something
    int winding_{0};          ///< winding number so far
    std::int64_t start_{0};   ///< where it left zero
    Image image_;
    std::int64_t clip_x0_{0}, clip_y0_{0}, clip_x1_{0}, clip_y1_{0};
    std::vector<Edge> edges_, active_;
    std::vector<Crossing> crossings_;
    std::vector<std::int64_t> cover_;  ///< partly covered pixels
    std::vector<std::int64_t> steps_;  ///< starts and ends of full runs
    std::size_t low_{0}, high_{0};     ///< columns touched in this row

    static std::int64_t grid(double v) {
        return static_cast<std::int64_t>(std::floor(
            std::clamp(v, -kMaxPixel, kMaxPixel) *
                static_cast<double>(kGrid) + 0.5));
    }

    static std::int64_t floor_div(std::int64_t a, std::int64_t b) {
        const std::int64_t q = a / b;
        return a % b != 0 && (a < 0) != (b < 0) ? q - 1 : q;
    }

    /// First sample line at or below y; line k is at (k + 1/2) steps.
    static std::int64_t line_at(std::int64_t y) {
        return -floor_div(-(y - kLineStep / 2), kLineStep);
    }

    void edge(std::int64_t ax, std::int64_t ay, std::int64_t bx,
              std::int64_t by) {
        if (ay == by) return;
        Edge e{ax, ay, bx, by, 0, 0, 1};
        if (ay > by) e = Edge{bx, by, ax, ay, 0, 0, -1};
        e.first = line_at(std::max(e.y0, clip_y0_));
        e.last = line_at(std::min(e.y1, clip_y1_));
        if (e.first < e.last) edges_.push_back(e);
    }

    /// Add the covered stretches of the next sample line; false when none.
    bool sample() {
        if (active_.empty()) return false;
        any_ = false;
        winding_ = 0;
        if (active_.size() > kDense) {
            sample_dense();
            return any_;
        }
        crossings_.clear();
        for (Edge& e : active_) {
            crossings_.push_back({e.x, e.winding});
            e.advance();
        }
        cross_all();
        return any_;
    }

    /// Follow the winding number over the collected crossings.
    void cross_all() {
        std::sort(crossings_.begin(), crossings_.end(),
                  [](const Crossing& a, const Crossing& b) {
                      return a.x < b.x;
                  });
        for (const Crossing& c : crossings_) {
            if (winding_ == 0) start_ = c.x;
            winding_ += c.winding;
            if (winding_ == 0) any_ = span(start_, c.x) || any_;
        }
    }

    /// The same result without sorting everything, for noise drawn as a
    /// line, where tens of thousands of sides cross a sample line: where
    /// the winding number stays above zero through a whole pixel, the
    /// order of the crossings inside it does not matter.
    void sample_dense() {
        columns_.resize(static_cast<std::size_t>(w_) + 1);
        links_.resize(active_.size());
        for (std::size_t i = 0; i < active_.size(); ++i) {
            Edge& e = active_[i];
            const std::int64_t x = std::clamp(e.x, clip_x0_, clip_x1_);
            Column& c = columns_[static_cast<std::size_t>(x / kGrid)];
            links_[i] = {{x, e.winding}, c.head};
            c.head = static_cast<int>(i);
            c.sum += e.winding;
            if (e.winding < 0) ++c.down;
            e.advance();
        }
        for (Column& c : columns_) {
            if (c.head < 0) continue;
            if (winding_ > c.down) {
                winding_ += c.sum;
            } else {
                crossings_.clear();
                for (int i = c.head; i >= 0;) {
                    const Link& l = links_[static_cast<std::size_t>(i)];
                    crossings_.push_back(l.crossing);
                    i = l.next;
                }
                cross_all();
            }
            c = {};
        }
    }

    bool span(std::int64_t a, std::int64_t b) {
        a = std::max(a, clip_x0_);
        b = std::min(b, clip_x1_);
        if (a >= b) return false;
        const auto ia = static_cast<std::size_t>(a / kGrid);
        const auto ib = static_cast<std::size_t>(b / kGrid);
        if (high_ == 0) {
            low_ = ia;
            high_ = ib + 1;
        } else {
            low_ = std::min(low_, ia);
            high_ = std::max(high_, ib + 1);
        }
        if (ia == ib) {
            cover_[ia] += b - a;
        } else {
            cover_[ia] += kGrid - a % kGrid;
            cover_[ib] += b % kGrid;
            steps_[ia + 1] += kGrid;
            steps_[ib] -= kGrid;
        }
        return true;
    }

    void blend(std::int64_t row, Color c) {
        std::int64_t run = 0;
        std::uint8_t* px = image_.rgba.data() +
                           4 * static_cast<std::size_t>(row) *
                               static_cast<std::size_t>(w_);
        const std::size_t end = std::min(high_, static_cast<std::size_t>(w_));
        for (std::size_t x = low_; x < end; ++x) {
            run += steps_[x];
            mix(px + 4 * x, c, run + cover_[x]);
        }
        for (std::size_t x = low_; x <= high_; ++x) cover_[x] = steps_[x] = 0;
        low_ = high_ = 0;
    }

    /// Draw colour @p c over a pixel; all opacities in 1 / kOne.
    static void mix(std::uint8_t* px, Color c, std::int64_t cover) {
        constexpr std::int64_t kOne = kFull * 255;
        const std::int64_t top = cover * c.a;
        if (top == 0) return;
        const std::int64_t below =
            (px[3] * kFull * (kOne - top) + kOne / 2) / kOne;
        const std::int64_t sum = top + below;
        const std::uint8_t rgb[3] = {c.r, c.g, c.b};
        for (int i = 0; i < 3; ++i) {
            px[i] = static_cast<std::uint8_t>(
                (rgb[i] * top + px[i] * below + sum / 2) / sum);
        }
        px[3] = static_cast<std::uint8_t>((sum + kFull / 2) / kFull);
    }
};

/// Turns lines into the polygons that cover them. Every polygon runs in
/// the same direction, so that overlaps count once.
class Stroker {
public:
    Stroker(Canvas& canvas, double width, LineCap cap, LineJoin join)
        : canvas_(canvas), r_(0.5 * width), cap_(cap), join_(join) {
        // A circle from four cubic Béziers; the constant is 4/3 tan(pi/8).
        constexpr double k = 0.5522847498307936;
        const Point corner[4] = {{r_, 0}, {0, r_}, {-r_, 0}, {0, -r_}};
        for (int i = 0; i < 4; ++i) {
            const Point a = corner[i], b = corner[(i + 1) % 4];
            flatten_cubic(circle_, a, a + k * b, b + k * a, b);
        }
    }

    void draw(const Line& line, const std::vector<double>& dash,
              double offset) {
        std::vector<Point> p;
        for (const Point q : line.points) {
            if (p.empty() || length(q - p.back()) > 1e-6) p.push_back(q);
        }
        if (line.closed && p.size() > 1 &&
            length(p.front() - p.back()) <= 1e-6) {
            p.pop_back();
        }
        if (p.size() < 2) {
            // A line without length shows only with round ends.
            if (p.size() == 1 && cap_ == LineCap::Round) disc(p[0]);
            return;
        }
        if (dash.empty() && !line.closed && p.size() > 2000) {
            // Noise with many points per pixel would take very long. Where
            // it is that dense, half a pixel sideways cannot be seen.
            const auto [left, right] = std::minmax_element(
                p.begin(), p.end(),
                [](Point a, Point b) { return a.x < b.x; });
            if (static_cast<double>(p.size()) >
                8.0 * (right->x - left->x)) {
                p = detail::thin_columns(p, 0.5);
            }
        }
        if (dash.empty()) {
            solid(p, line.closed && p.size() > 2);
            return;
        }
        if (line.closed) p.push_back(p.front());
        dashes(p, dash, offset);
    }

private:
    Canvas& canvas_;
    double r_;
    LineCap cap_;
    LineJoin join_;
    std::vector<Point> circle_;

    void disc(Point at) {
        std::vector<Point> c = circle_;
        for (Point& q : c) q = q + at;
        canvas_.polygon(c);
    }

    void solid(const std::vector<Point>& p, bool closed) {
        const std::size_t n = p.size();
        const std::size_t sides = closed ? n : n - 1;
        Point before{};
        for (std::size_t i = 0; i < sides; ++i) {
            const Point a = p[i], b = p[(i + 1) % n];
            const Point d = (1.0 / length(b - a)) * (b - a);
            const Point m{-d.y * r_, d.x * r_};
            const Point quad[4] = {a - m, b - m, b + m, a + m};
            canvas_.polygon(quad, 4);
            if (i > 0) join(a, before, d);
            before = d;
        }
        if (closed) {
            join(p[0], before, (1.0 / length(p[1] - p[0])) * (p[1] - p[0]));
        } else if (cap_ == LineCap::Round) {
            disc(p.front());
            disc(p.back());
        }
    }

    /// Fill the wedge between two sides that meet at @p at, with
    /// directions @p d and @p e.
    void join(Point at, Point d, Point e) {
        const double turn = cross(d, e);
        const double along = dot(d, e);
        if (along > 0.0 && std::abs(turn) < 1e-9) return;
        // Outer corners of the two sides.
        const double side = turn > 0.0 ? -1.0 : 1.0;
        const Point m{-d.y * r_ * side, d.x * r_ * side};
        const Point q{-e.y * r_ * side, e.x * r_ * side};
        // Below about 10 degrees a straight cut is within 0.4 % of r.
        const bool small = along > 0.985;
        // Miter length / line width = 1 / sin(half the inner angle); the
        // limit is 4, SVG's default: cos(turn) >= 2 / 16 - 1.
        const bool miter = join_ == LineJoin::Miter && along >= -0.875;
        if (join_ == LineJoin::Round && !small) {
            disc(at);
            return;
        }
        std::vector<Point> w{at, at + m};
        if (miter) w.push_back(at + (1.0 / (1.0 + along)) * (m + q));
        w.push_back(at + q);
        if (cross(w[1] - w[0], w.back() - w[0]) < 0.0) {
            std::reverse(w.begin(), w.end());
        }
        canvas_.polygon(w);
    }

    void dashes(const std::vector<Point>& p, const std::vector<double>& dash,
                double offset) {
        double total = 0.0;
        for (const double d : dash) total += d;
        // Dashes far below a pixel would only cost time.
        if (total < 0.05) {
            solid(p, false);
            return;
        }
        std::size_t k = 0;
        double left = std::fmod(offset, total);
        while (left >= dash[k]) {
            left -= dash[k];
            k = (k + 1) % dash.size();
        }
        left = dash[k] - left;  // rest of the current dash or gap
        std::vector<Point> part;
        if (k % 2 == 0) part.push_back(p[0]);
        auto flush = [&] {
            draw({part, false}, {}, 0.0);
            part.clear();
        };
        for (std::size_t i = 0; i + 1 < p.size(); ++i) {
            const double len = length(p[i + 1] - p[i]);
            double at = 0.0;
            while (len - at > left) {
                at += left;
                const Point q = p[i] + (at / len) * (p[i + 1] - p[i]);
                if (k % 2 == 0) {
                    part.push_back(q);
                    flush();
                } else {
                    part.push_back(q);
                }
                k = (k + 1) % dash.size();
                left = dash[k];
            }
            left -= len - at;
            if (k % 2 == 0) part.push_back(p[i + 1]);
        }
        if (!part.empty()) flush();
    }
};

class Renderer {
public:
    Renderer(const Sheet& sheet, double dpi, int width, int height)
        : canvas_(width, height), scale_(dpi / 25.4),
          right_(sheet.width_mm), top_(sheet.height_mm), width_(width),
          height_(height) {}

    Expected<void> add(const Item& item) {
        if (const auto* p = std::get_if<PathItem>(&item)) {
            clip(p->clip);
            path(*p, {0.0, 0.0});
        } else if (const auto* m = std::get_if<MarkerItem>(&item)) {
            clip(m->clip);
            for (const Point q : m->at) path(m->shape, q);
        } else if (const auto* im = std::get_if<ImageItem>(&item)) {
            clip(im->clip);
            const Rect& b = im->box;
            canvas_.image(im->pixels, px({b.x, b.y + b.height}),
                          px({b.x + b.width, b.y}));
        } else {
            const auto& t = std::get<TextItem>(item);
            Expected<detail::PlacedText> placed = detail::place_text(t);
            if (!placed) return unexpected(std::move(placed).error());
            clip(t.clip);
            text(t, *placed);
        }
        return {};
    }

    Image take() { return canvas_.take(); }

private:
    Canvas canvas_;
    double scale_;            ///< Pixels per mm.
    double right_, top_;      ///< Page size [mm].
    double width_, height_;   ///< Image size [pixels].
    std::map<std::pair<FontWeight, std::uint16_t>,
             std::vector<detail::GlyphContour>> glyphs_;

    /// What reaches the edge of the page reaches the edge of the image,
    /// also when the page is no whole number of pixels large.
    Point px(Point mm) const {
        Point p{mm.x * scale_, (top_ - mm.y) * scale_};
        if (mm.x >= right_) p.x = std::max(p.x, width_);
        if (mm.y <= 0.0) p.y = std::max(p.y, height_);
        return p;
    }

    void clip(const std::optional<Rect>& r) {
        if (!r) {
            canvas_.reset_clip();
            return;
        }
        canvas_.set_clip(px({r->x, r->y + r->height}),
                         px({r->x + r->width, r->y}));
    }

    void path(const PathItem& p, Point shift) {
        Line line;
        line.closed = p.closed || p.fill.has_value();
        Point last = px(p.start + shift);
        line.points.push_back(last);
        for (const Segment& s : p.segments) {
            const Point to = px(s.to + shift);
            if (s.kind == SegmentKind::Cubic) {
                flatten_cubic(line.points, last, px(s.c1 + shift),
                              px(s.c2 + shift), to);
            } else {
                line.points.push_back(to);
            }
            last = to;
        }
        if (p.fill) {
            canvas_.polygon(line.points);
            canvas_.fill(*p.fill);
        }
        if (!p.stroke) return;
        double width = p.stroke->width_mm * scale_;
        if (p.snap) {
            // Whole pixels: odd widths centred on a pixel, even ones on
            // the line between two.
            width = std::max(1.0, std::floor(width + 0.5));
            const double centre = std::fmod(width, 2.0) == 1.0 ? 0.5 : 0.0;
            for (Point& q : line.points) {
                q.x = std::floor(q.x - centre + 0.5) + centre;
                q.y = std::floor(q.y - centre + 0.5) + centre;
            }
        }
        std::vector<double> dash = p.stroke->dash_mm;
        for (double& d : dash) d *= scale_;
        Stroker(canvas_, width, p.stroke->cap, p.stroke->join)
            .draw(line, dash, p.stroke->dash_offset_mm * scale_);
        canvas_.fill(p.stroke->color);
    }

    void text(const TextItem& t, const detail::PlacedText& p) {
        const FontMetrics& font = builtin_font(t.weight);
        const double k = t.size_mm * scale_ / font.units_per_em();
        const Point o = px(p.origin);
        const Point u = p.along;
        double pen = 0.0;
        std::vector<Point> points;
        for (const std::uint16_t g : p.glyphs) {
            auto [it, fresh] = glyphs_.try_emplace({t.weight, g});
            if (fresh) it->second = detail::builtin_outline(t.weight, g);
            auto at = [&](Point q) {
                const double x = k * (q.x + pen), y = k * q.y;
                return Point{o.x + x * u.x - y * u.y,
                             o.y - x * u.y - y * u.x};
            };
            for (const detail::GlyphContour& c : it->second) {
                points.assign(1, at(c.start));
                for (const detail::GlyphSegment& s : c.segments) {
                    if (s.curve) {
                        flatten_quad(points, points.back(), at(s.c),
                                     at(s.to));
                    } else {
                        points.push_back(at(s.to));
                    }
                }
                canvas_.polygon(points);
            }
            pen += font.advance(g);
        }
        canvas_.fill(t.color);
    }
};

}  // namespace

Expected<Image> render_image(const Sheet& sheet, double dpi) {
    if (Expected<void> ok = detail::check_sheet(sheet); !ok) {
        return unexpected(ok.error());
    }
    const double w = std::floor(sheet.width_mm * dpi / 25.4 + 0.5);
    const double h = std::floor(sheet.height_mm * dpi / 25.4 + 0.5);
    if (!(dpi > 0.0) || !(w >= 1.0) || !(h >= 1.0) || w > kMaxImageSide ||
        h > kMaxImageSide || w * h > static_cast<double>(kMaxImagePixels)) {
        return unexpected(Error{
            code::kImageInvalid,
            "the image would have no pixels or too many (at most " +
                std::to_string(kMaxImageSide) + " per side); check dpi"});
    }
    Renderer r(sheet, dpi, static_cast<int>(w), static_cast<int>(h));
    for (const Item& item : sheet.items) {
        if (Expected<void> ok = r.add(item); !ok) {
            return unexpected(ok.error());
        }
    }
    return r.take();
}

}  // namespace cplotplot
