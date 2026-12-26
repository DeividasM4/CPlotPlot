#include "mesh.hpp"

#include <cplotplot/error.hpp>

#include "drawing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <string>
#include <utility>

namespace cplotplot::detail {

namespace {

Unexpected<Error> invalid(std::string message) {
    return unexpected(Error{code::kFigureInvalid, std::move(message)});
}

/// A coordinate as it is placed along the axis: itself, or its logarithm.
Expected<std::vector<double>> scaled(const std::vector<double>& values,
                                     Scale scale, const std::string& name) {
    std::vector<double> out;
    out.reserve(values.size());
    for (const double v : values) {
        if (!std::isfinite(v)) {
            return invalid(name + " must be finite numbers");
        }
        if (scale == Scale::Log && !(v > 0.0)) {
            return invalid(name + " must be > 0 on a log axis");
        }
        out.push_back(scale == Scale::Log ? std::log10(v) : v);
    }
    return out;
}

double value(double scaled, Scale scale) {
    return scale == Scale::Log ? std::pow(10.0, scaled) : scaled;
}

/// Edges halfway between centres; the outer ones as far out as the next
/// ones are inside. A single cell is one unit or one decade wide.
std::vector<double> edges_around(const std::vector<double>& c) {
    if (c.size() == 1) return {c[0] - 0.5, c[0] + 0.5};
    std::vector<double> out{c[0] - 0.5 * (c[1] - c[0])};
    for (std::size_t i = 1; i < c.size(); ++i) {
        out.push_back(c[i - 1] + 0.5 * (c[i] - c[i - 1]));
    }
    const std::size_t n = c.size();
    out.push_back(c[n - 1] + 0.5 * (c[n - 1] - c[n - 2]));
    return out;
}

/// The edges of the columns or rows, and their smallest and largest value.
Expected<std::vector<double>> axis_edges(const std::vector<double>& given,
                                         std::size_t cells, Scale scale,
                                         const std::string& name,
                                         double& low, double& high) {
    auto v = scaled(given, scale, name);
    if (!v) return v;
    const bool centres = given.size() == cells;
    std::vector<double> e = centres ? edges_around(*v) : std::move(*v);
    const bool falling = e.back() < e.front();
    for (std::size_t i = 1; i < e.size(); ++i) {
        if (!(falling ? e[i] < e[i - 1] : e[i] > e[i - 1])) {
            return invalid(name + " must rise or fall from each value to "
                                  "the next");
        }
    }
    low = centres ? value(e.front(), scale) : given.front();
    high = centres ? value(e.back(), scale) : given.back();
    if (falling) std::swap(low, high);
    if (!std::isfinite(high - low)) {
        return invalid(name + ": the range is too large");
    }
    return e;
}

/// The corners of slanted cells: each is the mean of the four points around
/// it. Outside of the grid the points go on as at its border.
std::vector<double> corners_around(const std::vector<double>& c, int rows,
                                   int columns) {
    auto at = [&](int j, int i) {
        return c[static_cast<std::size_t>(j) *
                     static_cast<std::size_t>(columns) +
                 static_cast<std::size_t>(i)];
    };
    auto across = [&](int j, int i) {
        if (i < 0) return 2.0 * at(j, 0) - at(j, 1);
        if (i == columns) return 2.0 * at(j, i - 1) - at(j, i - 2);
        return at(j, i);
    };
    auto any = [&](int j, int i) {
        if (j < 0) return 2.0 * across(0, i) - across(1, i);
        if (j == rows) return 2.0 * across(j - 1, i) - across(j - 2, i);
        return across(j, i);
    };
    std::vector<double> out;
    out.reserve((static_cast<std::size_t>(rows) + 1) *
                (static_cast<std::size_t>(columns) + 1));
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= columns; ++i) {
            out.push_back(0.25 * (any(j - 1, i - 1) + any(j - 1, i)) +
                          0.25 * (any(j, i - 1) + any(j, i)));
        }
    }
    return out;
}

/// A cell that a pixel covers, and how much of the pixel it fills.
struct Part {
    int cell;
    std::int64_t share;  ///< In 1 / kWhole.
};
constexpr std::int64_t kWhole = 256;

/// The pixels along one axis.
struct Pixels {
    double low{0.0}, high{0.0};  ///< Outer edges, as fractions.
    std::vector<std::vector<Part>> parts;  ///< From the low end.
};

/// Fewest steps that put every edge on a common raster; 0: more than
/// @p most. @p e rises from 0 to 1, @p length is its size on the page.
int raster(const std::vector<double>& e, double length, int most) {
    const int cells = static_cast<int>(e.size()) - 1;
    for (int n = cells; n <= std::max(most, cells); ++n) {
        double last = -1.0;
        const bool fits = std::ranges::all_of(e, [&](double t) {
            const double k = std::floor(t * n + 0.5);
            const bool ok = std::abs(t * n - k) * length <= kExactMm * n &&
                            k > last;
            last = k;
            return ok;
        });
        if (fits) return n;
    }
    return 0;
}

/// Pixels along an axis for cells between edges.
/// @param e      The edges, as fractions of the panel.
/// @param length Of the panel [mm].
Pixels pixels_along(std::vector<double> e, double length) {
    Pixels out;
    const int cells = static_cast<int>(e.size()) - 1;
    const bool falling = e.back() < e.front();
    if (falling) std::ranges::reverse(e);
    auto number = [&](int k) { return falling ? cells - 1 - k : k; };
    const double first = e.front(), size = e.back() - e.front();
    out.low = std::max(first, 0.0);
    out.high = std::min(e.back(), 1.0);
    if (!(out.low < out.high)) return out;

    std::vector<double> own(e);  // from 0 to 1 over the image
    for (double& t : own) t = (t - first) / size;
    own.back() = 1.0;
    const double all = size * length;
    const int n = raster(own, all,
                         static_cast<int>(std::min<double>(
                             kMaxRasterCells, all / kFinePixelMm)));
    if (n > 0) {
        const double step = size / n;
        const int from = std::clamp(static_cast<int>(std::floor(
                             (out.low - first) / step)), 0, n - 1);
        const int to = std::clamp(static_cast<int>(std::ceil(
                           (out.high - first) / step)), from + 1, n);
        int k = 0;
        for (int i = from; i < to; ++i) {
            while (k + 1 < cells &&
                   own[static_cast<std::size_t>(k) + 1] * n <= i + 0.5) {
                ++k;
            }
            out.parts.push_back({{number(k), kWhole}});
        }
        out.low = from == 0 ? first : first + from * step;
        out.high = to == n ? e.back() : first + to * step;
        return out;
    }

    const double wide = out.high - out.low;
    const int pixels = static_cast<int>(std::clamp(
        std::ceil(wide * length / kFinePixelMm), 1.0,
        static_cast<double>(kMaxFinePixels)));
    out.parts.resize(static_cast<std::size_t>(pixels));
    const std::int64_t end = kWhole * pixels;
    auto place = [&](double t) {
        return static_cast<std::int64_t>(std::floor(
            std::clamp((t - out.low) / wide, 0.0, 1.0) *
                static_cast<double>(end) + 0.5));
    };
    for (int k = 0; k < cells; ++k) {
        const std::int64_t a = place(e[static_cast<std::size_t>(k)]);
        const std::int64_t b = place(e[static_cast<std::size_t>(k) + 1]);
        for (std::int64_t p = a / kWhole; p * kWhole < b; ++p) {
            const std::int64_t share = std::min(b, (p + 1) * kWhole) -
                                       std::max(a, p * kWhole);
            if (share <= 0) continue;
            out.parts[static_cast<std::size_t>(p)].push_back(
                {number(k), share});
        }
    }
    return out;
}

/// Colours of all cells.
std::vector<Color> cell_colors(const ImagePlot& image,
                               const ColorMapper& mapper) {
    std::vector<Color> out;
    out.reserve(image.values.size());
    for (const double v : image.values) {
        out.push_back(with_opacity(mapper.color(v), image.options.opacity));
    }
    return out;
}

void put(Image& im, int x, int y, Color c) {
    std::uint8_t* p = im.rgba.data() +
                      4 * (static_cast<std::size_t>(y) *
                               static_cast<std::size_t>(im.width) +
                           static_cast<std::size_t>(x));
    p[0] = c.r;
    p[1] = c.g;
    p[2] = c.b;
    p[3] = c.a;
}

Image blank(int width, int height) {
    Image im;
    im.width = width;
    im.height = height;
    im.rgba.assign(4 * static_cast<std::size_t>(width) *
                       static_cast<std::size_t>(height), 0);
    return im;
}

/// Average of the cells under a pixel, weighted by area and opacity.
Color blend(const std::vector<Color>& colors, std::size_t columns,
            const std::vector<Part>& across, const std::vector<Part>& up) {
    std::int64_t rgb[3] = {0, 0, 0}, alpha = 0;
    for (const Part& y : up) {
        for (const Part& x : across) {
            const Color c = colors[static_cast<std::size_t>(y.cell) *
                                       columns +
                                   static_cast<std::size_t>(x.cell)];
            const std::int64_t a = x.share * y.share * c.a;
            alpha += a;
            rgb[0] += a * c.r;
            rgb[1] += a * c.g;
            rgb[2] += a * c.b;
        }
    }
    if (alpha == 0) return {0, 0, 0, 0};
    auto mean = [&](std::int64_t sum) {
        return static_cast<std::uint8_t>((sum + alpha / 2) / alpha);
    };
    constexpr std::int64_t kArea = kWhole * kWhole;
    return {mean(rgb[0]), mean(rgb[1]), mean(rgb[2]),
            static_cast<std::uint8_t>((alpha + kArea / 2) / kArea)};
}

Image straight(const ImagePlot& image, const std::vector<Color>& colors,
               const Pixels& across, const Pixels& up) {
    const int w = static_cast<int>(across.parts.size());
    const int h = static_cast<int>(up.parts.size());
    Image im = blank(w, h);
    const std::size_t row = 4 * static_cast<std::size_t>(w);
    for (int y = 0; y < h; ++y) {  // from the top
        const auto k = static_cast<std::size_t>(h - 1 - y);
        const std::vector<Part>& part = up.parts[k];
        // Most rows of fine pixels are like the one above.
        if (y > 0 && part.size() == 1 && up.parts[k + 1].size() == 1 &&
            part[0].cell == up.parts[k + 1][0].cell) {
            const auto to = im.rgba.begin() +
                            static_cast<std::ptrdiff_t>(
                                row * static_cast<std::size_t>(y));
            std::copy(to - static_cast<std::ptrdiff_t>(row), to, to);
            continue;
        }
        for (int x = 0; x < w; ++x) {
            put(im, x, y,
                blend(colors, static_cast<std::size_t>(image.columns),
                      across.parts[static_cast<std::size_t>(x)], part));
        }
    }
    return im;
}

/// Give transparent pixels the colour of a neighbour, and stay transparent.
/// PDF viewers average colour and opacity separately when they show an image
/// smaller than it is; black behind holes would make their rims grey.
void spread(Image& im) {
    const auto w = static_cast<std::size_t>(im.width);
    const auto h = static_cast<std::size_t>(im.height);
    std::uint8_t* p = im.rgba.data();
    auto take = [p](std::size_t to, std::size_t from) {
        std::copy_n(p + 4 * from, 3, p + 4 * to);
    };
    std::vector<bool> known(h);
    for (std::size_t y = 0; y < h; ++y) {
        const std::size_t row = y * w;
        std::size_t first = 0;
        while (first < w && p[4 * (row + first) + 3] == 0) ++first;
        if (first == w) continue;
        known[y] = true;
        for (std::size_t x = 0; x < first; ++x) take(row + x, row + first);
        for (std::size_t x = first + 1; x < w; ++x) {
            if (p[4 * (row + x) + 3] == 0) take(row + x, row + x - 1);
        }
    }
    // Rows without any colour: like the next one above, else below.
    auto copy_row = [&](std::size_t to, std::size_t from) {
        for (std::size_t x = 0; x < w; ++x) take(to * w + x, from * w + x);
        known[to] = true;
    };
    for (std::size_t y = 1; y < h; ++y) {
        if (!known[y] && known[y - 1]) copy_row(y, y - 1);
    }
    for (std::size_t y = h; y-- > 1;) {
        if (!known[y - 1] && known[y]) copy_row(y - 1, y);
    }
}

/// Fill the pixels whose middle lies inside a cell. The side between two
/// cells gives the same crossing for both, so none is left out or taken
/// twice.
void fill(Image& im, const std::array<Point, 4>& corner, Color color) {
    double low = corner[0].y, high = low;
    for (const Point q : corner) {
        low = std::min(low, q.y);
        high = std::max(high, q.y);
    }
    // First pixel with its middle at or after v.
    auto from = [](double v, int size) {
        return static_cast<int>(std::ceil(
            std::clamp(v - 0.5, 0.0, static_cast<double>(size))));
    };
    const int end = from(high, im.height);
    for (int y = from(low, im.height); y < end; ++y) {
        const double middle = y + 0.5;
        std::array<double, 4> x;
        x.fill(std::numeric_limits<double>::infinity());
        std::size_t n = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            Point a = corner[i], b = corner[(i + 1) % 4];
            if (a.y > b.y || (a.y == b.y && a.x > b.x)) std::swap(a, b);
            if (!(a.y <= middle && middle < b.y)) continue;
            x[n++] = a.x + (middle - a.y) * ((b.x - a.x) / (b.y - a.y));
        }
        std::ranges::sort(x);
        for (std::size_t i = 0; i + 1 < n; i += 2) {
            const int stop = from(x[i + 1], im.width);
            for (int k = from(x[i], im.width); k < stop; ++k) {
                put(im, k, y, color);
            }
        }
    }
}

int fine_pixels(double mm) {
    return static_cast<int>(std::clamp(std::ceil(mm / kFinePixelMm), 1.0,
                                       static_cast<double>(kMaxFinePixels)));
}

/// The cell between two edges in which @p v lies.
std::optional<std::size_t> cell_at(const std::vector<double>& e, double v) {
    const bool falling = e.back() < e.front();
    const auto after = falling
                           ? std::ranges::upper_bound(e, v, std::greater{})
                           : std::ranges::upper_bound(e, v);
    if (after == e.begin()) return std::nullopt;
    if (after == e.end()) {
        if (v != e.back()) return std::nullopt;
        return e.size() - 2;
    }
    return static_cast<std::size_t>(after - e.begin()) - 1;
}

std::optional<ImageItem> slanted(const ImagePlot& image, const CellGrid& mesh,
                                 const std::vector<Color>& colors,
                                 const Rect& panel) {
    const auto [x0, x1] = std::ranges::minmax(mesh.x);
    const auto [y0, y1] = std::ranges::minmax(mesh.y);
    const double left = std::max(x0, 0.0), right = std::min(x1, 1.0);
    const double low = std::max(y0, 0.0), high = std::min(y1, 1.0);
    if (!(left < right) || !(low < high)) return std::nullopt;
    ImageItem item;
    item.pixels = blank(fine_pixels((right - left) * panel.width),
                        fine_pixels((high - low) * panel.height));
    const double sx = item.pixels.width / (right - left);
    const double sy = item.pixels.height / (high - low);
    const auto wide = static_cast<std::size_t>(image.columns);
    auto corner = [&](std::size_t k) {
        return Point{(mesh.x[k] - left) * sx, (high - mesh.y[k]) * sy};
    };
    for (std::size_t j = 0; j < static_cast<std::size_t>(image.rows); ++j) {
        for (std::size_t i = 0; i < wide; ++i) {
            const Color c = colors[j * wide + i];
            if (c.a == 0) continue;
            const std::size_t k = j * (wide + 1) + i;
            fill(item.pixels, {corner(k), corner(k + 1),
                               corner(k + wide + 2), corner(k + wide + 1)},
                 c);
        }
    }
    item.box = {panel.x + left * panel.width, panel.y + low * panel.height,
                (right - left) * panel.width, (high - low) * panel.height};
    return item;
}

}  // namespace

Expected<CellGrid> make_mesh(const ImagePlot& image, Scale x, Scale y) {
    const auto rows = static_cast<std::size_t>(image.rows);
    const auto columns = static_cast<std::size_t>(image.columns);
    CellGrid m;
    if (!image.slanted) {
        auto ex = axis_edges(image.x, columns, x, "x", m.left, m.right);
        if (!ex) return unexpected(ex.error());
        auto ey = axis_edges(image.y, rows, y, "y", m.bottom, m.top);
        if (!ey) return unexpected(ey.error());
        m.x = std::move(*ex);
        m.y = std::move(*ey);
        return m;
    }
    auto sx = scaled(image.x, x, "x");
    if (!sx) return unexpected(sx.error());
    auto sy = scaled(image.y, y, "y");
    if (!sy) return unexpected(sy.error());
    m.x = corners_around(*sx, image.rows, image.columns);
    m.y = corners_around(*sy, image.rows, image.columns);
    const auto [x0, x1] = std::ranges::minmax(m.x);
    const auto [y0, y1] = std::ranges::minmax(m.y);
    auto finite = [](double v) { return std::isfinite(v); };
    if (!std::ranges::all_of(m.x, finite) ||
        !std::ranges::all_of(m.y, finite)) {
        return invalid("the range of x or y is too large");
    }
    m.left = value(x0, x);
    m.right = value(x1, x);
    m.bottom = value(y0, y);
    m.top = value(y1, y);
    if (!std::isfinite(m.right - m.left) || !std::isfinite(m.top - m.bottom)) {
        return invalid("the range of x or y is too large");
    }
    if (!(m.left < m.right) || !(m.bottom < m.top)) {
        return invalid("the points lie on a line, so the cells have no "
                       "area");
    }
    return m;
}

std::optional<ImageItem> draw_mesh(const ImagePlot& image, const CellGrid& mesh,
                                   const ColorMapper& mapper,
                                   const Rect& panel) {
    const std::vector<Color> colors = cell_colors(image, mapper);
    std::optional<ImageItem> item;
    if (image.slanted) {
        item = slanted(image, mesh, colors, panel);
    } else {
        const Pixels across = pixels_along(mesh.x, panel.width);
        const Pixels up = pixels_along(mesh.y, panel.height);
        if (across.parts.empty() || up.parts.empty()) return std::nullopt;
        item.emplace();
        item->pixels = straight(image, colors, across, up);
        item->box = {panel.x + across.low * panel.width,
                     panel.y + up.low * panel.height,
                     (across.high - across.low) * panel.width,
                     (up.high - up.low) * panel.height};
    }
    if (item) {
        spread(item->pixels);
        item->clip = panel;
        item->tag = "image";
    }
    return item;
}

Expected<CellGrid> make_polar_mesh(const ImagePlot& image) {
    CellGrid m;
    auto r = axis_edges(image.x, static_cast<std::size_t>(image.columns),
                        Scale::Linear, "r", m.left, m.right);
    if (!r) return unexpected(r.error());
    auto theta = axis_edges(image.y, static_cast<std::size_t>(image.rows),
                            Scale::Linear, "theta", m.bottom, m.top);
    if (!theta) return unexpected(theta.error());
    m.x = std::move(*r);
    m.y = std::move(*theta);
    return m;
}

ImageItem draw_polar_mesh(const ImagePlot& image, const CellGrid& mesh,
                          const ColorMapper& mapper, const Dial& dial) {
    constexpr double kTurn = 2.0 * std::numbers::pi;
    const std::vector<Color> colors = cell_colors(image, mapper);
    const int n = fine_pixels(2.0 * dial.radius);
    const double middle = 0.5 * n;
    const double sign = dial.clockwise ? -1.0 : 1.0;
    ImageItem item;
    item.pixels = blank(n, n);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const double dx = (x + 0.5 - middle) / middle;
            const double dy = (middle - y - 0.5) / middle;
            const double t = std::hypot(dx, dy);
            if (t > 1.0) continue;
            const auto column =
                cell_at(mesh.x, dial.inner + t * (dial.edge - dial.inner));
            if (!column) continue;
            // The same angle in the first turn that the cells reach.
            const double a = sign * (std::atan2(dy, dx) - dial.zero);
            const auto row = cell_at(
                mesh.y,
                a + kTurn * std::ceil((mesh.bottom - a) / kTurn));
            if (!row) continue;
            put(item.pixels, x, y,
                colors[*row * static_cast<std::size_t>(image.columns) +
                       *column]);
        }
    }
    spread(item.pixels);
    item.box = {dial.centre.x - dial.radius, dial.centre.y - dial.radius,
                2.0 * dial.radius, 2.0 * dial.radius};
    item.tag = "image";
    return item;
}

}  // namespace cplotplot::detail
