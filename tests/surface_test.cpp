/// @file
/// 3D panels. Oracles: projections worked out by hand, and rays sent
/// through every cell to find the one nearest to the viewer.

#include "sheet_tools.hpp"

#include "surface.hpp"

#include <functional>

namespace {

using namespace cplotplot;
using namespace sheet_tools;
using detail::Camera;
using detail::Mesh;
using detail::Patch;
using detail::Vec3;

constexpr double kPi = std::numbers::pi;
const Vec3 kSides{1.0, 1.0, 0.55};
const Vec3 kHalf{0.5, 0.5, 0.275};

Values line(double first, double last, int n) {
    Values v;
    for (int i = 0; i < n; ++i) {
        v.push_back(first + (last - first) * i / (n - 1));
    }
    return v;
}

/// A mesh in box coordinates from a function of u and v, both 0 to 1.
Mesh mesh(std::size_t rows, std::size_t columns, bool grid,
          const std::function<Vec3(double, double)>& f) {
    Mesh m{rows, columns, {}, {}, grid, 0.0};
    for (std::size_t i = 0; i < rows; ++i) {
        for (std::size_t j = 0; j < columns; ++j) {
            m.points.push_back(f(static_cast<double>(j) /
                                     static_cast<double>(columns - 1),
                                 static_cast<double>(i) /
                                     static_cast<double>(rows - 1)));
            m.values.push_back(0.0);
        }
    }
    return m;
}

Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

/// Distance along a ray to a triangle, or below 0.
double hit(Vec3 from, Vec3 way, Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 e = minus(b, a), f = minus(c, a), p = cross(way, f);
    const double det = dot(e, p);
    if (std::abs(det) < 1e-15) return -1.0;
    const Vec3 t = minus(from, a), q = cross(t, e);
    const double u = dot(t, p) / det, v = dot(way, q) / det;
    if (u < 0.0 || v < 0.0 || u + v > 1.0) return -1.0;
    return dot(f, q) / det;
}

/// Share of the surface where the cell painted last is not the nearest.
double wrong(const std::vector<Mesh>& meshes, const View& view) {
    const double e = view.elevation_deg * kPi / 180.0;
    const double a = view.azimuth_deg * kPi / 180.0;
    const Vec3 out{std::cos(e) * std::cos(a), std::cos(e) * std::sin(a),
                   std::sin(e)};
    const Vec3 right{-std::sin(a), std::cos(a), 0.0};
    const Vec3 up = cross(out, right);
    const bool far = view.projection == Projection::Orthographic;
    const double away = 5.25 * std::sqrt(2.0 + 0.55 * 0.55);
    constexpr int n = 150;  // rays in each direction over 1.7 box units
    auto pixel = [](double v) { return (v / 1.7 + 0.5) * n - 0.5; };
    auto place = [](int i) { return ((i + 0.5) / n - 0.5) * 1.7; };
    std::vector<double> nearest(n * n, 1e9), painted(n * n, 1e9);
    std::vector<std::size_t> first(n * n), last(n * n);
    const Camera camera(view, kSides);
    std::size_t number = 0;
    for (const Patch& p : detail::patches(meshes, camera, kHalf)) {
        ++number;
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (std::size_t i = 0; i < p.count; ++i) {
            const Point q = camera.on_page(p.corners[i]);
            x0 = std::min(x0, q.x);
            x1 = std::max(x1, q.x);
            y0 = std::min(y0, q.y);
            y1 = std::max(y1, q.y);
        }
        for (int j = static_cast<int>(std::ceil(pixel(y0)));
             j <= pixel(y1); ++j) {
            for (int i = static_cast<int>(std::ceil(pixel(x0)));
                 i <= pixel(x1); ++i) {
                // The point in the plane through the middle.
                const double u = place(i), v = place(j);
                const Vec3 at{u * right.x + v * up.x,
                              u * right.y + v * up.y,
                              u * right.z + v * up.z};
                const Vec3 eye{away * out.x, away * out.y, away * out.z};
                const Vec3 from =
                    far ? Vec3{at.x + eye.x, at.y + eye.y, at.z + eye.z}
                        : eye;
                const Vec3 way = minus(at, from);
                const auto k = static_cast<std::size_t>(j * n + i);
                for (std::size_t c = 1; c + 1 < p.count; ++c) {
                    const double d = hit(from, way, p.corners[0],
                                         p.corners[c], p.corners[c + 1]);
                    if (d < 0.0) continue;
                    if (d < nearest[k]) {
                        nearest[k] = d;
                        first[k] = number;
                    }
                    painted[k] = d;
                    last[k] = number;
                }
            }
        }
    }
    int covered = 0, bad = 0;
    for (std::size_t k = 0; k < nearest.size(); ++k) {
        if (nearest[k] > 1e8) continue;
        ++covered;
        // Neighbours are equally near along their common edge.
        if (first[k] != last[k] && painted[k] > nearest[k] + 1e-9) ++bad;
    }
    REQUIRE(covered > 100);
    return static_cast<double>(bad) / covered;
}

const std::vector<View>& views() {
    static const std::vector<View> all = [] {
        std::vector<View> v;
        for (const double e : {-90.0, -30.0, 0.0, 10.0, 30.0, 60.0, 90.0}) {
            for (int k = 0; k < 8; ++k) {
                v.push_back({e, -60.0 + 45.0 * k, Projection::Perspective});
            }
            v.push_back({e, 0.0, Projection::Perspective});
            v.push_back({e, -90.0, Projection::Orthographic});
            v.push_back({e, 30.0, Projection::Orthographic});
        }
        return v;
    }();
    return all;
}

double worst(const std::vector<Mesh>& meshes) {
    double w = 0.0;
    for (const View& v : views()) w = std::max(w, wrong(meshes, v));
    return w;
}

std::vector<std::vector<Point>> polygons(const Sheet& s,
                                         const std::string& tag) {
    std::vector<std::vector<Point>> out;
    for (const PathItem& p : paths(s, tag)) {
        out.push_back({p.start});
        for (const Segment& g : p.segments) out.back().push_back(g.to);
    }
    return out;
}

/// Whether two convex shapes overlap.
bool meet(const std::vector<Point>& a, const std::vector<Point>& b) {
    for (const auto* r : {&a, &b}) {
        for (std::size_t i = 0; i < r->size(); ++i) {
            const Point p = (*r)[i], q = (*r)[(i + 1) % r->size()];
            const Point n{q.y - p.y, p.x - q.x};
            if (std::hypot(n.x, n.y) < 1e-9) continue;
            double low[2] = {1e9, 1e9}, high[2] = {-1e9, -1e9};
            for (const int side : {0, 1}) {
                for (const Point v : side == 0 ? a : b) {
                    const double t = v.x * n.x + v.y * n.y;
                    low[side] = std::min(low[side], t);
                    high[side] = std::max(high[side], t);
                }
            }
            if (low[0] + 1e-6 >= high[1] || low[1] + 1e-6 >= high[0]) {
                return false;
            }
        }
    }
    return true;
}

/// All texts are tidy and none covers the box.
void check_space(const Sheet& s) {
    check_tidy(s);
    const auto walls = polygons(s, "wall");
    REQUIRE(walls.size() >= 3);
    for (const TextItem& t : texts(s)) {
        const auto c = corners(t);
        for (const auto& w : walls) {
            INFO(t.tag, " '", t.text, "'");
            CHECK_FALSE(meet({c.begin(), c.end()}, w));
        }
    }
}

const Values kX = line(-1, 1, 21);

Values saddle(const Values& x, const Values& y) {
    Values z;
    for (const double b : y) {
        for (const double a : x) z.push_back(a * a - b * b);
    }
    return z;
}

}  // namespace

TEST_CASE("surface: projections worked out by hand") {
    auto near = [](Point p, double x, double y) {
        CHECK(p.x == doctest::Approx(x).epsilon(1e-9));
        CHECK(p.y == doctest::Approx(y).epsilon(1e-9));
    };
    const double q = std::sqrt(3.0) / 2.0;
    const Vec3 c{0.5, -0.5, 0.25};
    // From +x: y runs to the right, z up.
    near(Camera({0, 0, Projection::Orthographic}, kSides).on_page(c), -0.5,
         0.25);
    // From above with -y at the bottom, as on paper.
    near(Camera({90, -90, Projection::Orthographic}, kSides).on_page(c), 0.5,
         -0.5);
    // The default angles: right (q, 1/2, 0), up (-1/4, q/2, q).
    near(Camera({30, -60, Projection::Orthographic}, kSides).on_page(c),
         0.5 * q - 0.25, -0.125 - 0.25 * q + 0.25 * q);
    // With perspective the point is nearer by its part along the direction
    // to the viewer, (q/2, -3/4, 1/2).
    const double away = 5.25 * std::sqrt(1.0 + 1.0 + 0.3025);
    const double s = away / (away - (0.25 * q + 0.375 + 0.125));
    near(Camera({30, -60, Projection::Perspective}, kSides).on_page(c),
         s * (0.5 * q - 0.25), s * -0.125);
}

TEST_CASE("surface: a saddle and a peak from all sides, nearest on top") {
    auto on_grid = [](const std::function<double(double, double)>& f) {
        return mesh(31, 31, true, [&](double u, double v) {
            return Vec3{u - 0.5, v - 0.5, f(2 * u - 1, 2 * v - 1)};
        });
    };
    CHECK(worst({on_grid([](double x, double y) {
              return 0.27 * (x * x - y * y);
          })}) == 0.0);
    CHECK(worst({on_grid([](double x, double y) {
              return 0.5 * std::exp(-8 * (x * x + y * y)) - 0.25;
          })}) == 0.0);
}

TEST_CASE("surface: hard shapes, nearest on top") {
    // Waves over uneven steps, x falling.
    CHECK(worst({mesh(25, 35, true, [](double u, double v) {
              const double x = 0.5 - u * u * u, y = v * v - 0.5;
              return Vec3{x, y, 0.25 * std::sin(18 * x) * std::cos(16 * y)};
          })}) == 0.0);
    // Rings and spokes.
    CHECK(worst({mesh(16, 49, false, [](double u, double v) {
              const double t = 2 * kPi * u, r2 = v * v;
              return Vec3{0.5 * v * std::cos(t), 0.5 * v * std::sin(t),
                          0.2 * (6 * r2 * r2 - 6 * r2 + 0.5) +
                              0.1 * r2 * std::cos(2 * t)};
          })}) == 0.0);
    // A sphere: two heights over each point.
    CHECK(worst({mesh(25, 49, false, [](double u, double v) {
              const double t = 2 * kPi * u, p = kPi * v;
              return Vec3{0.27 * std::sin(p) * std::cos(t),
                          0.27 * std::sin(p) * std::sin(t),
                          0.27 * std::cos(p)};
          })}) == 0.0);
}

TEST_CASE("surface: two surfaces, one above the other or crossing") {
    auto flat = [](double rise, double height) {
        return mesh(31, 31, true, [=](double u, double v) {
            return Vec3{u - 0.5, v - 0.5, height + rise * (u - 0.5) +
                                                  0.1 * (v - 0.5)};
        });
    };
    // Cells are ordered by their distance, which is not exact here.
    const double apart = worst({flat(0.1, -0.15), flat(0.1, 0.15)});
    const double crossing = worst({flat(0.4, 0.01), flat(-0.3, 0.0)});
    const double close = worst({flat(0.1, 0.0), flat(0.1, 0.01)});
    CHECK(close < 0.01);
    CHECK(apart < 0.01);
    CHECK(crossing < 0.05);
}

TEST_CASE("surface: the colour bar shows the values that give the colour") {
    Figure f;
    Axes3D& ax = f.axes3d(1, 1, 0);
    // Heights 0 to 3, colours 10 to 40.
    ax.plot_surface(Values{0, 1}, Values{0, 1}, Values{0, 1, 2, 3},
                    {.color_values = {10, 20, 30, 40}});
    ax.colorbar({.label = "Other"});
    const Sheet s = sheet(f);
    const auto numbers = texts(s, "bar-number");
    REQUIRE(numbers.size() >= 2);
    for (const TextItem& t : numbers) {
        INFO(t.text);
        CHECK(std::stod(t.text) >= 10.0);
        CHECK(std::stod(t.text) <= 40.0);
    }
    // The mean of the cell is the middle of the bar.
    const auto cell = paths(s, "cell");
    REQUIRE(cell.size() == 1);
    CHECK(*cell[0].fill == sample(Colormap::Viridis, 0.5));
}

TEST_CASE("surface: cells beyond the limits are cut there") {
    // A slope from -1 to 1 in a box half as high: the area that is left on
    // the floor is half of it.
    const Mesh m = mesh(2, 2, true, [](double u, double v) {
        return Vec3{u - 0.5, v - 0.5, 2 * u - 1};
    });
    const Camera camera({}, {1, 1, 1});
    const auto p = detail::patches(std::vector{m}, camera, {0.5, 0.5, 0.5});
    REQUIRE(p.size() == 1);
    double area = 0.0;
    for (std::size_t i = 0; i < p[0].count; ++i) {
        const Vec3 a = p[0].corners[i], b = p[0].corners[(i + 1) % p[0].count];
        area += 0.5 * (a.x * b.y - b.x * a.y);
        CHECK(std::abs(a.z) <= 0.5);
    }
    CHECK(area == doctest::Approx(0.5));
}

TEST_CASE("surface: missing values leave holes") {
    using Counts = std::pair<std::size_t, std::size_t>;
    auto cells = [](const Values& z) {
        Figure f;
        f.axes3d(1, 1, 0).plot_surface(line(0, 2, 3), line(0, 2, 3), z);
        const auto all = polygons(sheet(f), "cell");
        std::size_t corners = 0;
        for (const auto& c : all) corners += c.size();
        return Counts{all.size(), corners};
    };
    CHECK(cells(Values{0, 1, 2, 3, 4, 5, 6, 7, 8}) == Counts{4, 16});
    // A corner: its cell becomes a triangle.
    CHECK(cells(Values{kNan, 1, 2, 3, 4, 5, 6, 7, 8}) ==
          Counts{4, 15});
    // Two at an edge: one cell is gone, its neighbours are triangles.
    CHECK(cells(Values{kNan, 1, 2, kNan, 4, 5, 6, 7, 8}) ==
          Counts{3, 11});
    CHECK(cells(Values(9, kNan)).first == 0);
}

TEST_CASE("surface: a cell has the colour of its mean value") {
    Figure f;
    Axes3D& ax = f.axes3d(1, 1, 0);
    // Values 0 to 6 over one row of three cells: means 1, 3 and 5.
    const Values x{0, 1, 2, 3}, y{0, 1};
    const Values v{0, 2, 4, 6, 0, 2, 4, 6};
    ax.plot_surface(x, y, v, {.cmap = Colormap::Turbo});
    ax.view_init({.elevation_deg = 30, .azimuth_deg = -90});
    auto colours = [&] {
        auto cells = paths(sheet(f), "cell");
        std::ranges::sort(cells, {}, [](const PathItem& p) {
            return p.start.x;
        });
        std::vector<Color> c;
        for (const PathItem& p : cells) {
            c.push_back(*p.fill);
            CHECK(p.stroke->color == *p.fill);
        }
        return c;
    };
    CHECK(colours() ==
          std::vector<Color>{sample(Colormap::Turbo, 1.0 / 6),
                             sample(Colormap::Turbo, 3.0 / 6),
                             sample(Colormap::Turbo, 5.0 / 6)});
    // Phase just below and above the jump: the middle is at the jump, not
    // at 0.
    Figure g;
    Axes3D& bx = g.axes3d(1, 1, 0);
    bx.plot_surface(Values{0, 1}, y, Values{0, 1, 2, 3},
                    {.cmap = Colormap::RomaO,
                     .color_values = {3.1, -3.1, 3.1, -3.1},
                     .line_color = rgb(0x112233)});
    const auto cell = paths(sheet(g), "cell");
    REQUIRE(cell.size() == 1);
    const Color end = sample(Colormap::RomaO, 0.0);
    const Color last = sample(Colormap::RomaO, 0.9999);
    CHECK((*cell[0].fill == end || *cell[0].fill == last));
    CHECK(cell[0].stroke->color == rgb(0x112233));
}

TEST_CASE("surface: large data are thinned, limits come from all of them") {
    using V = std::vector<std::size_t>;
    CHECK(detail::thinned(2, 120) == V{0, 1});
    CHECK(detail::thinned(5, 4) == V{0, 1, 2, 3, 4});
    CHECK(detail::thinned(6, 4) == V{0, 2, 4, 5});
    CHECK(detail::thinned(121, 120).size() == 121);
    CHECK(detail::thinned(122, 120).size() == 62);
    CHECK(detail::thinned(9, 1) == V{0, 8});
    CHECK(detail::thinned(1000, kAllCells).size() == 1000);
    // 150 x 130 values have 149 x 129 cells.
    const Values wide = line(0, 1, 150), high = line(0, 1, 130);
    Figure all;
    all.axes3d(1, 1, 0).plot_surface(wide, high, saddle(wide, high),
                                     {.max_cells = kAllCells});
    CHECK(paths(sheet(all), "cell").size() == 149 * 129);
    Values z = saddle(kX, kX);
    z[1] = 100.0;  // between the rows that are drawn
    Figure f;
    Axes3D& ax = f.axes3d(1, 1, 0);
    ax.plot_surface(kX, kX, z, {.max_cells = 10});
    const Sheet s = sheet(f);
    CHECK(paths(s, "cell").size() == 100);
    bool found = false;
    for (const TextItem& t : texts(s, "number-z")) {
        found = found || t.text == "100";
    }
    CHECK(found);
}

TEST_CASE("surface: ticks are where the values are") {
    Figure f({.width_mm = 100, .height_mm = 90});
    Axes3D& ax = f.axes3d(1, 1, 0);
    ax.plot_surface(kX, kX, saddle(kX, kX));
    ax.set_box_aspect(2, 2, 1);
    ax.set_xlim(0, 4);
    ax.set_xticks({1, 9});
    ax.view_init({0, -90, Projection::Orthographic});  // x right, z up
    const Sheet s = sheet(f);
    const auto axis = polygons(s, "axis-x"), tick = polygons(s, "tick-x");
    REQUIRE(axis.size() == 1);
    REQUIRE(tick.size() == 1);  // 9 is outside
    const Point a = axis[0][0], b = axis[0][1];
    CHECK(tick[0][0].x == doctest::Approx(a.x + 0.25 * (b.x - a.x)));
    CHECK(tick[0][0].y == doctest::Approx(a.y));
    // The box is as high as half its width.
    const auto z = polygons(s, "axis-z");
    REQUIRE(z.size() == 1);
    CHECK(std::abs(z[0][1].y - z[0][0].y) ==
          doctest::Approx(0.5 * std::abs(b.x - a.x)));
    // y points at the viewer: no numbers.
    CHECK(texts(s, "number-y").empty());
}

TEST_CASE("surface: labels are tidy from every side and at small sizes") {
    for (const double size : {120.0, 60.0, 40.0}) {
        for (const View& v : views()) {
            Figure f({.width_mm = size, .height_mm = 0.85 * size});
            Axes3D& ax = f.axes3d(1, 1, 0);
            ax.plot_surface(kX, kX, saddle(kX, kX));
            ax.view_init(v);
            ax.set_title("Surface");
            ax.set_xlabel(size > 50 ? "Position x (mm)" : "x");
            ax.set_ylabel(size > 50 ? "Position y (mm)" : "y");
            ax.set_zlabel("Height");
            if (v.azimuth_deg > 0) ax.colorbar({.label = "Height"});
            INFO(size, " mm, ", v.elevation_deg, ", ", v.azimuth_deg);
            const Sheet s = sheet(f);
            check_space(s);
            // Never a panel without numbers.
            const bool roomy = size > 50 && texts(s, "bar-number").empty();
            CHECK(texts(s, "number-x").size() +
                      texts(s, "number-y").size() >= (roomy ? 2u : 1u));
        }
    }
}

TEST_CASE("surface: large and tiny numbers, long labels, other panels") {
    Figure f({.width_mm = 200, .height_mm = 90});
    Axes3D& ax = f.axes3d(1, 2, 0);
    Values z = saddle(kX, kX);
    for (double& v : z) v = 3e9 * v + 5e9;
    Values x;
    for (const double v : kX) x.push_back(1e-7 * v);
    ax.plot_surface(x, kX, z);
    ax.set_xlabel("A long label along the first axis");
    ax.set_ylabel("Another long label (µm)");
    ax.set_zlabel("Irradiance (W/m²)");
    ax.set_title("Left");
    Axes& flat = f.subplot(1, 2, 1);
    flat.plot(kX, kX);
    flat.set_title("Right");
    const Sheet s = sheet(f);
    check_space(s);
    CHECK(texts(s, "label-z").at(0).text == "Irradiance (W/m²)  ×10⁹");
    const auto title = texts(s, "title");
    REQUIRE(title.size() == 2);
    CHECK(title[0].at.y == doctest::Approx(title[1].at.y));
}

TEST_CASE("surface: flat, empty and single cells are drawn") {
    Figure f({.width_mm = 200, .height_mm = 90});
    f.axes3d(1, 3, 0);
    f.axes3d(1, 3, 1).plot_surface(kX, kX, Values(441, 7.0));
    f.axes3d(1, 3, 2).plot_surface(Values{0, 1}, Values{0, 1},
                                   Values{-1e308, 1e308, 0, 1.7e308});
    const Sheet s = sheet(f);
    check_space(s);
    CHECK(paths(s, "cell").size() == 401);
    for (const auto& c : polygons(s, "cell")) {
        for (const Point p : c) {
            CHECK(std::isfinite(p.x + p.y));
            CHECK(p.x > 0.0);
            CHECK(p.x < 200.0);
        }
    }
}

TEST_CASE("surface: mistakes are named") {
    auto with = [](const std::function<void(Axes3D&)>& f) {
        Figure fig;
        Axes3D& ax = fig.axes3d(1, 1, 0);
        ax.set_title("T");
        f(ax);
        return problem(fig);
    };
    const Values two{0, 1}, four{0, 1, 2, 3};
    CHECK(with([&](Axes3D& a) { a.plot_surface(two, two, two); }) ==
          "panel 1 (\"T\"), surface 1: 2 rows of 2 need 4 values of z, "
          "there are 2");
    auto has = [](const std::string& s, const char* part) {
        INFO(s);
        CHECK(s.find(part) != std::string::npos);
    };
    has(with([&](Axes3D& a) { a.plot_surface(Values{0, 0}, two, four); }),
        "x must rise or fall");
    has(with([&](Axes3D& a) { a.plot_surface(two, Values{1}, two); }),
        "at least 2 rows");
    has(with([&](Axes3D& a) { a.plot_surface(two, four, four, 2, 2); }),
        "values of x");
    has(with([&](Axes3D& a) {
            a.plot_surface(two, two, four, {.color_values = {1}});
        }), "color_values");
    has(with([&](Axes3D& a) {
            a.plot_surface(two, two, four, {.max_cells = 0});
        }), "max_cells");
    has(with([&](Axes3D& a) {
            a.plot_surface(two, two, four, {.line_width_pt = 0});
        }), "line width");
    has(with([](Axes3D& a) { a.colorbar(); }), "no surface");
    has(with([](Axes3D& a) { a.view_init({.elevation_deg = 91}); }),
        "elevation");
    has(with([](Axes3D& a) { a.set_box_aspect(1, 0, 1); }), "box aspect");
    has(with([](Axes3D& a) { a.set_zlim(1, 1); }), "z axis");
    Figure small({.width_mm = 6, .height_mm = 6});
    small.axes3d(1, 1, 0).set_zlabel("A label");
    has(problem(small), "too small");
    Figure twice;
    twice.gridspec(1, 1);
    twice.axes3d({});
    twice.polar(Cell{});
    has(problem(twice), "used twice");
}
