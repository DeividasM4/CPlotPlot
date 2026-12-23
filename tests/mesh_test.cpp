/// @file
/// pcolormesh(): cells of any width and slanted cells. Oracles: edges and
/// areas worked out by hand, and imshow() where both can show the same.

#include <cplotplot/cplotplot.hpp>

#include "sheet_tools.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace {

using namespace cplotplot;
using namespace sheet_tools;

const Color kFirst = sample(Colormap::Viridis, 0.0);
const Color kLast = sample(Colormap::Viridis, 1.0);

ImageItem image(const Sheet& s) {
    const auto all = images(s, "image");
    REQUIRE(all.size() == 1);
    return all[0];
}

void check_same(const Rect& a, const Rect& b) {
    CHECK(a.x == doctest::Approx(b.x));
    CHECK(a.y == doctest::Approx(b.y));
    CHECK(a.width == doctest::Approx(b.width));
    CHECK(a.height == doctest::Approx(b.height));
}

/// A figure with one mesh.
Figure mesh(const Values& x, const Values& y, const Values& v,
            const std::function<void(Axes&)>& more = {}) {
    Figure f({.width_mm = 100, .height_mm = 80});
    Axes& ax = f.subplot(1, 1, 0);
    ax.pcolormesh(x, y, v);
    if (more) more(ax);
    return f;
}

/// Colour at a data point, for linear axes from (x0, y0) to (x1, y1).
Color at(const Sheet& s, const Rect& limits, double x, double y) {
    const ImageItem im = image(s);
    const Rect b = frame(s);
    const double px = b.x + (x - limits.x) / limits.width * b.width;
    const double py = b.y + (y - limits.y) / limits.height * b.height;
    return im.pixels.at(
        static_cast<int>((px - im.box.x) / im.box.width * im.pixels.width),
        static_cast<int>((im.box.y + im.box.height - py) / im.box.height *
                         im.pixels.height));
}

}  // namespace

TEST_CASE("mesh: edges on a common raster are exact") {
    // Widths 1, 2 and 3, heights 1 and 1: six by two pixels.
    const Sheet s = sheet(mesh({0, 1, 3, 6}, {0, 1, 2}, {0, 1, 2, 3, 4, 5}));
    const ImageItem im = image(s);
    CHECK(im.pixels.width == 6);
    CHECK(im.pixels.height == 2);
    const std::vector<int> column{0, 1, 1, 2, 2, 2};
    for (int i = 0; i < 6; ++i) {
        const int k = column[static_cast<std::size_t>(i)];
        // The first row is the lower one.
        CHECK(im.pixels.at(i, 1) == sample(Colormap::Viridis, k / 5.0));
        CHECK(im.pixels.at(i, 0) == sample(Colormap::Viridis, (k + 3) / 5.0));
    }
    check_same(im.box, frame(s));  // the limits end at the cells
    CHECK(paths(s, "grid-x").empty());
}

TEST_CASE("mesh: even cells are stored as imshow() stores them") {
    const Values v{1, 5, kNan, 2, 8, 3, 7, 4, 6, 9, 0, 1};
    const Sheet a = sheet(mesh({10, 20, 30, 40}, {-1, 0, 1}, v));
    Figure f({.width_mm = 100, .height_mm = 80});
    Axes& ax = f.subplot(1, 1, 0);
    ax.imshow(v, 3, 4, {.extent = Extent{5, 45, -1.5, 1.5},
                        .origin = Origin::Lower});
    ax.set_aspect(Aspect::Auto);
    const Sheet b = sheet(f);
    const Image &p = image(a).pixels, &q = image(b).pixels;
    REQUIRE(p.width == 4);
    REQUIRE(p.height == 3);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 4; ++x) {
            CHECK(p.at(x, y).a == q.at(x, y).a);
            if (q.at(x, y).a > 0) CHECK(p.at(x, y) == q.at(x, y));
        }
    }
    check_same(image(a).box, image(b).box);
    CHECK(render_image(a, 150)->rgba == render_image(b, 150)->rgba);
}

TEST_CASE("mesh: other edges are mixed by area at their place") {
    // These edges have no common raster. The first and third cell cover
    // 0.123 + 0.393 of the width.
    const double share = 0.1234567 + (std::sqrt(0.5) - 0.3141593);
    const Sheet s = sheet(mesh({0, 0.1234567, 0.3141593, std::sqrt(0.5), 1},
                               {0, 1}, {0, 1, 0, 1}));
    const ImageItem im = image(s);
    CHECK(im.pixels.height == 1);
    // At most 0.04 mm per pixel, and no more pixels than needed for it.
    const double pitch = im.box.width / im.pixels.width;
    CHECK(pitch <= 0.04);
    CHECK(pitch > 0.0399);
    int mixed = 0;
    double sum = 0.0;  // pixels of these two
    for (int i = 0; i < im.pixels.width; ++i) {
        const Color c = im.pixels.at(i, 0);
        if (c == kFirst) {
            sum += 1.0;
        } else if (!(c == kLast)) {
            ++mixed;
            sum += static_cast<double>(kLast.r - c.r) / (kLast.r - kFirst.r);
        }
    }
    CHECK(mixed <= 3);
    CHECK(std::abs(sum - share * im.pixels.width) < 0.01);
}

TEST_CASE("mesh: cells narrower than a pixel are not lost") {
    // 30 000 columns on about 2 200 pixels; every tenth is high.
    Values x{0}, v;
    for (int i = 0; i < 30000; ++i) {
        x.push_back(x.back() + 1.0 + i % 7 + 0.3 * std::sqrt(i % 13));
        v.push_back(i % 10 == 0 ? 1.0 : 0.0);
    }
    const ImageItem im = image(sheet(mesh(x, {0, 1}, v)));
    CHECK(im.pixels.width < 3000);
    double sum = 0.0;
    bool all = true;
    for (int i = 0; i < im.pixels.width; ++i) {
        const int red = im.pixels.at(i, 0).r - kFirst.r;
        all = all && red > 0;
        sum += static_cast<double>(red) / (kLast.r - kFirst.r);
    }
    CHECK(all);
    CHECK(sum / im.pixels.width == doctest::Approx(0.1).epsilon(0.02));
}

TEST_CASE("mesh: falling coordinates show the same as rising ones") {
    const Sheet a = sheet(mesh({0, 1, 4}, {0, 2, 3}, {1, 2, 3, 4}));
    const Sheet b = sheet(mesh({4, 1, 0}, {3, 2, 0}, {4, 3, 2, 1}));
    CHECK(image(a).pixels.rgba == image(b).pixels.rgba);
    check_same(image(a).box, image(b).box);
    // A reversed axis turns the image, too.
    const Sheet c = sheet(mesh({0, 1, 4}, {0, 1}, {1, 2}, [](Axes& ax) {
        ax.set_xlim(4, 0);
    }));
    const Image& p = image(c).pixels;
    CHECK(p.width == 4);
    CHECK(p.at(0, 0) == kLast);
    CHECK(p.at(3, 0) == kFirst);
}

TEST_CASE("mesh: edges lie halfway between centres, also on a log axis") {
    // Linear: 0, 1, 4 gives -0.5, 0.5, 2.5, 5.5, on a raster of 6.
    const Sheet s = sheet(mesh({0, 1, 4}, {0}, {1, 2, 3}, [](Axes& ax) {
        ax.scatter(Values{0}, Values{0});
    }));
    CHECK(image(s).pixels.width == 6);
    CHECK(image(s).pixels.at(1, 0) == sample(Colormap::Viridis, 0.5));
    const Rect b = frame(s);
    const Point q = markers(s, "points").at(0).at[0];
    CHECK(q.x == doctest::Approx(b.x + b.width / 12.0));
    CHECK(q.y == doctest::Approx(b.y + 0.5 * b.height));  // -0.5 .. 0.5

    // Logarithmic: 1, 10, 100 are even cells from 10^-0.5 to 10^2.5.
    const Sheet t = sheet(mesh({1, 10, 100}, {1, 10}, {1, 2, 3, 4, 5, 6},
                               [](Axes& ax) {
        ax.set_xscale(Scale::Log);
        ax.set_yscale(Scale::Log);
        ax.scatter(Values{10}, Values{10});
        ax.colorbar();
    }));
    CHECK(image(t).pixels.width == 3);
    CHECK(image(t).pixels.height == 2);
    const Rect a = frame(t);
    check_same(image(t).box, a);
    const Point m = markers(t, "points").at(0).at[0];
    CHECK(m.x == doctest::Approx(a.x + 0.5 * a.width));
    CHECK(m.y == doctest::Approx(a.y + 0.75 * a.height));
    check_tidy(t);
}

TEST_CASE("mesh: limits set by the user cut the cells") {
    const Sheet s = sheet(mesh({0, 1, 3, 6}, {0, 1}, {0, 1, 2},
                               [](Axes& ax) { ax.set_xlim(2, 4); }));
    const ImageItem im = image(s);
    REQUIRE(im.pixels.width == 2);  // 2..3 and 3..4
    CHECK(im.pixels.at(0, 0) == sample(Colormap::Viridis, 0.5));
    CHECK(im.pixels.at(1, 0) == kLast);
    CHECK(im.clip == frame(s));
    check_same(im.box, frame(s));
    // Not in view at all.
    CHECK(images(sheet(mesh({0, 1}, {0, 1}, {1}, [](Axes& ax) {
        ax.set_xlim(5, 6);
    })), "image").empty());
}

TEST_CASE("mesh: data beyond the cells get a margin, also on a log axis") {
    const Sheet s = sheet(mesh({1, 10, 100}, {0, 1, 2}, {1, 2, 3, 4},
                               [](Axes& ax) {
        ax.set_xscale(Scale::Log);
        ax.scatter(Values{1e4}, Values{1});
    }));
    // From 0 to 4 decades and 5 % of them; nothing at the cells' edge.
    const Rect b = frame(s);
    CHECK(markers(s, "points").at(0).at[0].x ==
          doctest::Approx(b.x + b.width * 4.0 / 4.2));
    CHECK(image(s).box.x == doctest::Approx(b.x));
    CHECK(image(s).box.width == doctest::Approx(b.width * 2.0 / 4.2));
}

TEST_CASE("mesh: scaling is free, or equal on request") {
    const Values x{0, 1, 3, 10}, y{0, 1, 5}, v{1, 2, 3, 4, 5, 6};
    const Rect free = frame(sheet(mesh(x, y, v)));
    CHECK(free.width / free.height < 1.6);
    const Rect equal = frame(sheet(mesh(x, y, v, [](Axes& ax) {
        ax.set_aspect(Aspect::Equal);
    })));
    CHECK(equal.width / equal.height == doctest::Approx(2.0));
}

TEST_CASE("mesh: a slanted grid covers exactly its cells") {
    // Points at (i + j / 2, j): the grid is a parallelogram from x = -0.75
    // to 11.25 and y = -0.5 to 7.5.
    Values x, y, v;
    for (int j = 0; j < 8; ++j) {
        for (int i = 0; i < 8; ++i) {
            x.push_back(i + 0.5 * j);
            y.push_back(j);
            v.push_back(8 * j + i);
        }
    }
    v[8 * 3 + 4] = kNan;
    Figure f({.width_mm = 100, .height_mm = 80});
    f.subplot(1, 1, 0).pcolormesh(x, y, v, 8, 8);
    const Sheet s = sheet(f);
    const ImageItem im = image(s);
    check_same(im.box, frame(s));
    const Rect limits{-0.75, -0.5, 12.0, 8.0};
    for (std::size_t k = 0; k < v.size(); ++k) {
        const Color c = at(s, limits, x[k], y[k]);
        if (std::isfinite(v[k])) {
            CHECK(c == sample(Colormap::Viridis, v[k] / 63.0));
            // Near the corners of the cell, too.
            CHECK(at(s, limits, x[k] + 0.72, y[k] + 0.48) == c);
            CHECK(at(s, limits, x[k] - 0.72, y[k] - 0.48) == c);
        } else {
            CHECK(c.a == 0);
        }
    }
    // Opaque: 63 of the cells, each of area 1, in a box of 12 x 8. And no
    // gaps: outside of the empty cell each row is one stretch.
    double opaque = 0.0;
    int gaps = 0;
    for (int py = 0; py < im.pixels.height; ++py) {
        int starts = 0;
        for (int px = 0; px < im.pixels.width; ++px) {
            const bool on = im.pixels.at(px, py).a == 255;
            opaque += on ? 1.0 : 0.0;
            starts += on && (px == 0 || im.pixels.at(px - 1, py).a == 0);
        }
        const double row = 7.5 - (py + 0.5) * 8.0 / im.pixels.height;
        if (std::abs(std::abs(row - 3.0) - 0.5) < 0.01) continue;
        const bool hole = row > 2.5 && row < 3.5;
        gaps += starts != (hole ? 2 : 1);
    }
    CHECK(gaps == 0);
    CHECK(opaque / im.pixels.width / im.pixels.height ==
          doctest::Approx(63.0 / 96.0).epsilon(1e-3));
}

TEST_CASE("mesh: a grid of points without slant equals columns and rows") {
    Values x, y, v;
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 4; ++i) {
            x.push_back(std::pow(10.0, i));
            y.push_back(j * j);
            v.push_back(i * j - i);
        }
    }
    Figure f({.width_mm = 100, .height_mm = 80});
    Axes& ax = f.subplot(1, 1, 0);
    ax.set_xscale(Scale::Log);
    ax.pcolormesh(x, y, v, 3, 4);
    const Sheet a = sheet(f);
    const Sheet b = sheet(mesh({1, 10, 100, 1000}, {0, 1, 4}, v,
                               [](Axes& other) {
        other.set_xscale(Scale::Log);
    }));
    check_same(image(a).box, image(b).box);
    // The same colours in the middle of all cells of a 4 x 12 raster.
    const Image &p = image(a).pixels, &q = image(b).pixels;
    REQUIRE(q.width == 4);
    for (int j = 0; j < q.height; ++j) {
        for (int i = 0; i < 4; ++i) {
            CHECK(p.at((2 * i + 1) * p.width / 8,
                       (2 * j + 1) * p.height / (2 * q.height)) ==
                  q.at(i, j));
        }
    }
}

TEST_CASE("mesh: opacity shows no edges between cells") {
    Values x, y;
    for (int j = 0; j < 20; ++j) {
        for (int i = 0; i < 20; ++i) {
            x.push_back(i + 0.3 * j);
            y.push_back(j - 0.2 * i);
        }
    }
    Figure f({.width_mm = 100, .height_mm = 80});
    Axes& ax = f.subplot(1, 1, 0);
    ax.pcolormesh(x, y, Values(400, 1.0), 20, 20, {.opacity = 0.5});
    ax.set_xlim(5, 15);
    ax.set_ylim(2, 12);
    const Image im = *f.render({.dpi = 150});
    // One colour everywhere inside the panel.
    const Rect b = frame(sheet(f));
    const double k = 150 / 25.4;
    const Color c = im.at(static_cast<int>(k * (b.x + 0.5 * b.width)),
                          static_cast<int>(k * (80 - b.y - 0.5 * b.height)));
    int other = 0;
    for (double u = b.x + 1; u < b.x + b.width - 1; u += 0.1) {
        for (double w = b.y + 1; w < b.y + b.height - 1; w += 0.1) {
            other += !(im.at(static_cast<int>(k * u),
                             static_cast<int>(k * (80 - w))) == c);
        }
    }
    CHECK(other == 0);
}

TEST_CASE("mesh: files of large grids stay small") {
    Values x, y, v, line, w;
    for (int j = 0; j < 257; ++j) {
        for (int i = 0; i < 257; ++i) {
            x.push_back(i + 0.3 * j);
            y.push_back(j - 0.1 * i);
            v.push_back(std::sin(0.05 * i) * std::cos(0.03 * j));
        }
    }
    for (int i = 0; i < 200; ++i) line.push_back(std::pow(1.02, i));
    for (int j = 0; j < 200; ++j) {
        for (int i = 0; i < 200; ++i) w.push_back(std::sin(0.1 * i + 0.2 * j));
    }
    Figure f({.width_mm = 150, .height_mm = 120});
    f.subplot(1, 1, 0).pcolormesh(x, y, v, 257, 257);
    const auto svg = f.to_svg(), pdf = f.to_pdf();
    REQUIRE(svg.has_value());
    REQUIRE(pdf.has_value());
    CHECK(svg->size() < 2'000'000);
    CHECK(pdf->size() < 2'000'000);
    CHECK(*svg == *f.to_svg());
    const auto uneven = mesh(line, line, w).to_svg();
    REQUIRE(uneven.has_value());
    CHECK(uneven->size() < 2'000'000);
}

TEST_CASE("mesh: errors say what is wrong") {
    auto says = [](const Figure& f, const char* text) {
        const std::string p = problem(f);
        INFO(p);
        CHECK(p.find(text) != std::string::npos);
        CHECK(p.find("image 1") != std::string::npos);
    };
    says(mesh({0, 1}, {0, 1}, {1, 2, 3}), "need");
    says(mesh({0, 1, 2}, {0, 1}, {1, 2, 3}), "need");
    says(mesh({}, {}, {}), "rows and columns");
    says(mesh({0, 2, 1}, {0, 1}, {1, 2}), "x must rise or fall");
    says(mesh({0, 1, 2}, {1, 1}, {1, 2}), "y must rise or fall");
    says(mesh({0, kNan, 2}, {0, 1}, {1, 2}), "finite");
    says(mesh({-1e308, 1e308}, {0, 1}, {1}), "too large");
    says(mesh({0, 1, 2}, {0, 1}, {1, 2},
              [](Axes& ax) { ax.set_xscale(Scale::Log); }), "> 0");

    auto slanted = [](const Values& x, const Values& y, int rows,
                      int columns) {
        Figure f;
        f.subplot(1, 1, 0).pcolormesh(x, y, Values(4, 1.0), rows, columns);
        return f;
    };
    says(slanted({0, 1, 0, 1}, {0, 0, 1, 1}, 4, 1), "at least 2");
    says(slanted({0, 1, 0}, {0, 0, 1, 1}, 2, 2), "as many x and y");
    says(slanted({0, 1, 0, kNan}, {0, 0, 1, 1}, 2, 2), "finite");
    says(slanted({0, 1, 2, 3}, {0, 0, 0, 0}, 2, 2), "on a line");
    says(slanted({-1e308, 1e308, -1e308, 1e308}, {0, 0, 1, 1}, 2, 2),
         "too large");
    CHECK(slanted({0, 1, 0, 1}, {0, 0, 1, 1}, 2, 2).to_sheet().has_value());

    Figure f = mesh({0, 1}, {0, 1}, {1});
    f.subplot(1, 1, 0).pcolormesh(Values{0, 1}, Values{0, 1}, Values{1},
                                  {.opacity = 2.0});
    CHECK(problem(f).find("opacity") != std::string::npos);
}
