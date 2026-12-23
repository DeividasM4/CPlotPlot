/// @file
/// Draws the pictures people look at while the library is developed.
/// Usage: cplotplot_pictures [FOLDER]   (default: the current folder)

#include <cplotplot/cplotplot.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace cplotplot;

namespace {

bool write(const std::filesystem::path& path, const std::string& bytes) {
    std::ofstream f(path, std::ios::binary);
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(f);
}

/// Everything the display list can do, on one page.
Sheet test_card() {
    const Color ink{0x22, 0x26, 0x2B}, grey{0x8A, 0x90, 0x99};
    const std::vector<Color> cycle{{0x4C, 0x72, 0xB0}, {0xC9, 0x6A, 0x28},
                                   {0x2F, 0x9E, 0x8F}, {0x7C, 0x63, 0xB8},
                                   {0xB8, 0x3A, 0x44}, {0xC2, 0x63, 0xAC}};
    Sheet s{150, 90, {}};
    auto text = [&](Point at, std::string t, double pt = 8) {
        TextItem i;
        i.at = at;
        i.size_mm = pt / kPointsPerMm;
        i.text = std::move(t);
        i.color = ink;
        return i;
    };
    auto area = [](PathItem p, Color c) {
        p.stroke.reset();
        p.fill = c;
        return p;
    };
    auto rect = [](Rect r) {
        return polyline(std::vector<Point>{{r.x, r.y},
                                           {r.x + r.width, r.y},
                                           {r.x + r.width, r.y + r.height},
                                           {r.x, r.y + r.height}},
                        true, Stroke{}, "");
    };
    s.items.emplace_back(area(rect({0, 0, 150, 90}), {255, 255, 255}));
    TextItem title = text({6, 82}, "Display list test card", 12);
    title.weight = FontWeight::Bold;
    s.items.emplace_back(title);

    // Colours: lines with dashes; opacity: discs on top of each other.
    const std::vector<std::vector<double>> dash{
        {}, {5, 2}, {1, 1.65}, {6, 2, 1, 2}, {}, {}};
    for (std::size_t i = 0; i < cycle.size(); ++i) {
        const double y = 74 - 4.5 * static_cast<double>(i);
        Stroke st{.width_mm = 1.5 / kPointsPerMm, .color = cycle[i]};
        for (const double d : dash[i]) st.dash_mm.push_back(d * st.width_mm);
        if (i == 4) st.width_mm *= 3;
        if (i == 5) {
            st.width_mm *= 3;
            st.cap = LineCap::Round;
        }
        s.items.emplace_back(
            polyline(std::vector<Point>{{8, y}, {40, y}}, false, st, ""));
    }
    for (std::size_t i = 0; i < 3; ++i) {
        Color c = cycle[i];
        c.a = 128;
        s.items.emplace_back(circle({54 + 6 * static_cast<double>(i), 66}, 6,
                                    std::nullopt, c, ""));
    }
    s.items.emplace_back(text({48, 54}, "50 % opacity"));

    // Clipping: curves and markers cut at a frame.
    const Rect frame{84, 50, 58, 26};
    for (std::size_t i = 0; i < 3; ++i) {
        PathItem c;
        const double k = 6 * static_cast<double>(i);
        c.start = {80, 45 + k};
        c.curve_to({100, 100 - k}, {120, 20 + k}, {146, 80 - k});
        c.stroke = Stroke{.width_mm = 1.5 / kPointsPerMm, .color = cycle[i]};
        c.clip = frame;
        s.items.emplace_back(c);
    }
    PathItem border = rect(frame);
    border.stroke = Stroke{.width_mm = 0.8 / kPointsPerMm, .color = grey,
                           .join = LineJoin::Miter};
    border.snap = true;
    s.items.emplace_back(border);
    s.items.emplace_back(text({84, 45.5}, "clipped to the frame"));

    // Markers.
    const std::vector<PathItem> shapes{
        area(circle({0, 0}, 0.8, std::nullopt, Color{}, ""), cycle[0]),
        area(rect({-0.7, -0.7, 1.4, 1.4}), cycle[1]),
        area(polyline(std::vector<Point>{{-0.8, -0.7}, {0.8, -0.7}, {0, 0.8}},
                      true, Stroke{}, ""), cycle[2])};
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        MarkerItem m;
        m.shape = shapes[i];
        for (int k = 0; k < 12; ++k) {
            m.at.push_back({10 + 3.0 * k,
                            38 - 5 * static_cast<double>(i) + 0.08 * k});
        }
        s.items.emplace_back(m);
    }

    // Text at any angle, small and large.
    for (int k = 0; k < 12; ++k) {
        TextItem t = text({72, 22}, "      " + std::to_string(30 * k) + "°");
        t.angle_deg = 30.0 * k;
        t.v_align = VAlign::Middle;
        s.items.emplace_back(t);
    }
    s.items.emplace_back(text({98, 36}, "7 pt: Größe (µm), λ = 588 nm", 7));
    s.items.emplace_back(text({98, 30}, "9 pt: 10⁻³ I₀ αβγ −0.25", 9));
    TextItem big = text({98, 18}, "83.5 µm", 20);
    big.weight = FontWeight::Bold;
    s.items.emplace_back(big);
    TextItem pale = text({98, 10}, "30 % opacity", 14);
    pale.color.a = 77;
    s.items.emplace_back(pale);
    return s;
}

/// Images of all kinds, on a striped page that shows where they are
/// transparent.
Sheet image_card() {
    Sheet s{150, 90, {}};
    auto area = [](Rect r, Color c) {
        PathItem p = polyline(
            std::vector<Point>{{r.x, r.y}, {r.x + r.width, r.y},
                               {r.x + r.width, r.y + r.height},
                               {r.x, r.y + r.height}},
            true, Stroke{}, "");
        p.stroke.reset();
        p.fill = c;
        return p;
    };
    s.items.emplace_back(area({0, 0, 150, 90}, {255, 255, 255}));
    for (int i = 0; i < 50; ++i) {
        s.items.emplace_back(area({3.0 * i, 0, 1, 90}, {232, 234, 238}));
    }
    // Colour from a function of the position (0 to 1, y down).
    auto image = [&](Rect r, int w, int h, const auto& color) {
        ImageItem i;
        i.pixels.width = w;
        i.pixels.height = h;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const Color c = color((x + 0.5) / w, (y + 0.5) / h);
                i.pixels.rgba.insert(i.pixels.rgba.end(),
                                     {c.r, c.g, c.b, c.a});
            }
        }
        i.box = r;
        return i;
    };
    auto label = [&](Point at, std::string text) {
        TextItem t;
        t.at = at;
        t.size_mm = 8 / kPointsPerMm;
        t.text = std::move(text);
        s.items.emplace_back(t);
    };
    auto rings = [](double x, double y) {
        const double r = std::hypot(x - 0.35, y - 0.35);
        return sample(Colormap::Viridis, 0.5 + 0.5 * std::cos(60 * r));
    };
    auto letter = [](double x, double y) {  // an F: which way is up?
        const bool on = x < 0.4 || y < 0.2 || (y > 0.4 && y < 0.6 && x < 0.8);
        return on ? Color{76, 114, 176} : Color{255, 220, 160};
    };
    auto rgb = [](double x, double y) {
        return Color{static_cast<std::uint8_t>(255 * x),
                     static_cast<std::uint8_t>(255 * y), 128};
    };
    auto fading = [](double x, double y) {
        Color c = sample(Colormap::Turbo, x);
        c.a = static_cast<std::uint8_t>(255 * (1 - y));
        return c;
    };
    auto holes = [](double x, double y) {
        return sample(Colormap::Turbo,
                      std::hypot(x - 0.5, y - 0.5) < 0.2 ? std::nan("") : x);
    };
    s.items.emplace_back(image({5, 50, 25, 32}, 5, 5, letter));
    label({5, 45}, "5 x 5, F");
    s.items.emplace_back(image({35, 50, 32, 32}, 40, 40, rings));
    label({35, 45}, "40 x 40");
    s.items.emplace_back(image({72, 50, 32, 32}, 1200, 1200, rings));
    label({72, 45}, "1200 x 1200");
    s.items.emplace_back(image({109, 50, 36, 32}, 300, 260, rgb));
    label({109, 45}, "many colours");
    s.items.emplace_back(image({5, 8, 40, 30}, 128, 64, fading));
    label({5, 3}, "fading out");
    s.items.emplace_back(image({52, 8, 40, 30}, 40, 30, holes));
    label({52, 3}, "a hole");
    ImageItem cut = image({94, 3, 50, 45}, 20, 18, rings);
    cut.clip = Rect{99, 8, 40, 30};
    s.items.emplace_back(cut);
    label({99, 3}, "clipped");
    return s;
}

std::vector<double> grid_values(int rows, int columns, const auto& f) {
    std::vector<double> v;
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < columns; ++i) {
            v.push_back(f(2.0 * i / (columns - 1) - 1.0,
                          2.0 * j / (rows - 1) - 1.0));
        }
    }
    return v;
}

/// n values from -1 to 1.
std::vector<double> line_values(int n) {
    std::vector<double> v;
    for (int i = 0; i < n; ++i) v.push_back(2.0 * i / (n - 1) - 1.0);
    return v;
}

/// A ring pattern that falls off outwards.
double beam(double x, double y) {
    const double r = 24.0 * std::hypot(x, y);
    const double c = std::cos(r) / (1.0 + 0.8 * r);
    return c * c * std::exp(-0.004 * r * r);
}

/// The same data in the colour maps for intensity.
Figure images(const Theme& theme) {
    Figure fig({.width_mm = 170, .height_mm = 84, .theme = theme});
    AxesGrid g = fig.subplots(1, 2);
    const auto v = grid_values(181, 181, beam);
    int i = 0;
    for (const auto& [name, map] :
         {std::pair{"viridis", Colormap::Viridis},
          std::pair{"turbo", Colormap::Turbo}}) {
        Axes& ax = g[static_cast<std::size_t>(i++)];
        ax.imshow(v, 181, 181,
                  {.cmap = map,
                   .scale = {.scaling = Scaling::Power, .gamma = 0.5},
                   .extent = Extent{-420, 420, -420, 420},
                   .origin = Origin::Lower});
        ax.set_title(name);
        ax.set_xlabel("x (µm)");
        ax.set_ylabel("y (µm)");
    }
    return fig;
}

/// Colour bars for every kind of scaling.
Figure colorbars(const Theme& theme) {
    Figure fig({.width_mm = 240, .height_mm = 130, .theme = theme});
    AxesGrid g = fig.subplots(2, 3);
    const Extent e{-1, 1, -1, 1};
    const auto v = grid_values(121, 121, beam);
    const auto wave = grid_values(121, 121, [](double x, double y) {
        return 40.0 * (x * x - y * y) + 25.0 * x * y * y;
    });
    const auto phase = grid_values(121, 121, [](double x, double y) {
        return std::remainder(14.0 * (x * x + y * y), 6.283185307179586);
    });
    g[0].set_title("Linear");
    g[0].imshow(v, 121, 121, {.extent = e});
    g[0].colorbar({.label = "Intensity"});
    g[1].set_title("Log");
    g[1].imshow(v, 121, 121, {.scale = {.vmin = 1e-5, .scaling = Scaling::Log},
                              .extent = e});
    g[1].colorbar({.label = "Intensity"});
    g[2].set_title("Power 0.5");
    g[2].imshow(v, 121, 121,
                {.cmap = Colormap::Turbo,
                 .scale = {.scaling = Scaling::Power}, .extent = e});
    g[2].colorbar({.label = "Intensity"});
    g[3].set_title("Signed");
    g[3].imshow(wave, 121, 121, {.cmap = Colormap::Balance, .extent = e});
    g[3].colorbar({.label = "Height (nm)"});
    g[4].set_title("Phase");
    g[4].imshow(phase, 121, 121, {.cmap = Colormap::RomaO, .extent = e});
    g[4].colorbar({.label = "Phase (rad)"});
    g[5].set_title("Large values, 6 x 8 pixels");
    g[5].imshow(grid_values(6, 8, [](double x, double y) {
                    return 4e6 * (2.0 + x - y);
                }), 6, 8);
    g[5].colorbar({.label = "Irradiance (W/m²)"});
    return fig;
}

/// Data that break naive layouts, one per panel.
Figure hard_cases() {
    using V = std::vector<double>;
    Figure fig({.width_mm = 240, .height_mm = 150});
    AxesGrid g = fig.subplots(3, 4);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    V x, decay, noise, gap;
    unsigned seed = 1;
    for (int i = 0; i < 2000; ++i) {
        seed = seed * 1103515245u + 12345u;
        x.push_back(0.01 * i);
        decay.push_back(std::exp(-x.back()));
        noise.push_back((seed >> 16) % 1000 / 1000.0 + 0.1 * x.back());
        gap.push_back(i / 250 % 2 == 0 ? std::sin(x.back()) : nan);
    }
    g[0].set_title("No data");
    g[1].set_title("One point");
    g[1].scatter(V{3}, V{7});
    g[2].set_title("Tiny range");
    g[2].plot(V{0, 1, 2}, V{1.0, 1.0 + 3e-9, 1.0 + 1e-9});
    g[3].set_title("Huge offsets");
    g[3].plot(V{1e9, 1e9 + 1, 1e9 + 2}, V{-2.5e7, -2.5e7 + 1, -2.5e7 + 5});
    g[3].set_xlabel("a label");
    g[4].set_title("Large numbers");
    g[4].plot(V{0, 1e6, 2e6}, V{0, 4e12, 3e12});
    g[5].set_title("Log y");
    g[5].plot(x, decay);
    g[5].set_yscale(Scale::Log);
    g[6].set_title("Log-log, narrow");
    g[6].plot(V{2, 5, 9}, V{3, 20, 45}, {.marker = Marker::Diamond});
    g[6].set_xscale(Scale::Log);
    g[6].set_yscale(Scale::Log);
    g[7].set_title("Log, 60 decades");
    g[7].plot(V{1, 2, 3}, V{1e-30, 1, 1e30}, {.marker = Marker::Cross});
    g[7].set_yscale(Scale::Log);
    g[8].set_title("Gaps");
    g[8].plot(x, gap, {.label = "with NaN"});
    g[8].legend();
    g[9].set_title("Noise, legend placed");
    g[9].plot(x, noise, {.label = "noise", .line_width_pt = 0.7});
    g[9].legend();
    g[10].set_title("Constant, reversed x");
    g[10].plot(V{0, 1}, V{5, 5}, {.dash = Dash::dash_dot()});
    g[10].set_xlim(1, 0);
    g[11].set_title("Own ticks, equal");
    g[11].plot(V{0, 1, 1, 0, 0}, V{0, 0, 1, 1, 0},
               {.marker = Marker::Plus, .marker_size_pt = 8});
    g[11].set_xticks({0, 0.5, 1}, {"left", "middle", "right"});
    g[11].set_aspect(Aspect::Equal);
    return fig;
}

/// Images that break naive layouts, one per panel.
Figure hard_images() {
    using V = std::vector<double>;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Figure fig({.width_mm = 240, .height_mm = 150});
    AxesGrid g = fig.subplots(3, 4);
    g[0].set_title("One pixel");
    g[0].imshow(V{7}, 1, 1);
    g[1].set_title("All equal");
    g[1].imshow(V(6, 3.0), 2, 3);
    g[2].set_title("No usable value");
    g[2].imshow(V(4, nan), 2, 2);
    g[3].set_title("Holes");
    g[3].imshow(V{1, nan, 3, nan, 5, nan, 7, nan, 9}, 3, 3);
    g[4].set_title("Tiny range");
    g[4].imshow(V{1.0, 1.0 + 1e-9, 1.0 + 2e-9, 1.0 + 3e-9}, 2, 2);
    g[5].set_title("Log, 60 decades");
    g[5].imshow(V{1e-30, 1, 1e10, 1e30}, 2, 2,
                {.scale = {.scaling = Scaling::Log}});
    g[6].set_title("Largest numbers");
    g[6].imshow(V{-1.7e308, 0, 1e308, 1.7e308}, 2, 2);
    g[7].set_title("Log, nothing above 0");
    g[7].imshow(V{-1, 0}, 1, 2, {.scale = {.scaling = Scaling::Log}});
    const V strip = grid_values(30, 400, [](double x, double y) {
        return std::sin(30 * x) + y;
    });
    g[8].set_title("30 x 400, square");
    g[8].imshow(strip, 30, 400);
    g[9].set_title("30 x 400, filled");
    g[9].imshow(strip, 30, 400);
    g[9].set_aspect(Aspect::Auto);
    g[10].set_title("400 x 30, square");
    g[10].imshow(grid_values(400, 30, [](double x, double y) {
        return std::sin(30 * y) + x;
    }), 400, 30);
    g[11].set_title("Zoomed far in");
    g[11].imshow(V{1, 2, 3, 4}, 2, 2);
    g[11].set_xlim(0.499, 0.501);
    g[11].set_ylim(0.501, 0.499);
    for (std::size_t i = 0; i < g.size(); ++i) g[i].colorbar();
    return fig;
}

/// Legends with a title: beside a panel, inside it and below the figure.
Figure legends() {
    Figure fig({.width_mm = 200, .height_mm = 80});
    fig.gridspec(1, 2);
    for (const int i : {0, 1}) {
        Axes& ax = fig.subplot({.row = 0, .column = i});
        for (int k = 1; k <= 4; ++k) {
            std::vector<double> x, y;
            for (int n = 0; n <= 100; ++n) {
                x.push_back(0.01 * n);
                y.push_back(std::pow(x.back(), k));
            }
            ax.plot(x, y, {.label = "n = " + std::to_string(k)});
        }
        ax.set_xlabel("x");
        ax.set_title(i == 0 ? "Beside the panel" : "Inside");
        ax.legend({.loc = i == 0 ? Loc::OutsideRight : Loc::Best,
                   .title = "Power"});
    }
    return fig;
}

/// Stacked and horizontal bars, long names, a log scale.
Figure bar_kinds(const Theme& theme) {
    Figure fig({.width_mm = 200, .height_mm = 150, .theme = theme});
    const std::vector<std::string> years{"2021", "2022", "2023", "2024"};
    const std::vector<double> a{3, 4, 2.5, 5}, b{2, 1.5, 3, 2},
        c{-1, -2, -0.5, -1.5}, d{4, 5, 4.5, 6};
    Axes& stack = fig.subplot(2, 2, 0);
    stack.bar(years, a, {.label = "Glass"});
    stack.bar(years, b, {.label = "Metal", .stacked = true});
    stack.bar(years, c, {.label = "Returned", .stacked = true});
    stack.bar(years, d, {.label = "Planned"});
    stack.set_title("Stacked, beside another series");
    stack.set_ylabel("Parts (1000)");
    stack.legend({.loc = Loc::OutsideBelow});

    Axes& flat = fig.subplot(2, 2, 1);
    const std::vector<std::string> parts{"Front lens", "Second lens",
                                         "Mirror", "Detector window"};
    flat.barh(parts, a, {.label = "Tilt"});
    flat.barh(parts, b, {.label = "Decentre"});
    flat.set_title("barh");
    flat.set_xlabel("Share of the error (%)");
    flat.legend();

    Axes& names = fig.subplot(2, 2, 2);
    std::vector<std::string> many;
    std::vector<double> v;
    for (int i = 0; i < 12; ++i) {
        many.push_back("Component " + std::to_string(i + 1));
        v.push_back(1.0 + 0.5 * ((i * 5) % 7));
    }
    names.bar(many, v);
    names.set_title("Long names");

    Axes& log = fig.subplot(2, 2, 3);
    const std::vector<double> x{10, 20, 30, 40, 50},
        counts{12000, 900, 85, 6, 1};
    log.bar(x, counts);
    log.set_yscale(Scale::Log);
    log.set_title("Numbers as positions, log scale");
    log.set_xlabel("Size (µm)");
    log.set_ylabel("Count");
    return fig;
}

/// Two histograms filled and as outlines, unequal bins, whole numbers.
Figure histograms(const Theme& theme) {
    std::mt19937 random(5);
    auto normal = [&random](double mean, double sigma, int n) {
        std::vector<double> v;
        for (int i = 0; i < n; ++i) {
            const double a =
                (static_cast<double>(random()) + 1.0) / 4294967297.0;
            const double b = static_cast<double>(random()) / 4294967296.0;
            v.push_back(mean + sigma * std::sqrt(-2.0 * std::log(a)) *
                                   std::cos(6.283185307179586 * b));
        }
        return v;
    };
    const std::vector<double> one = normal(10.0, 1.0, 1500),
                              two = normal(12.0, 1.6, 900);
    Figure fig({.width_mm = 200, .height_mm = 150, .theme = theme});
    for (int i = 0; i < 2; ++i) {
        Axes& ax = fig.subplot(2, 2, i);
        const HistStyle style = i == 0 ? HistStyle::Filled : HistStyle::Step;
        ax.hist(one, {.label = "Before", .style = style});
        ax.hist(two, {.label = "After", .style = style});
        ax.set_title(i == 0 ? "Filled, common bins" : "Outlines");
        ax.set_xlabel("Focal length (mm)");
        ax.set_ylabel("Parts");
        ax.legend();
    }
    Axes& density = fig.subplot(2, 2, 2);
    density.hist(one, {.bins = {.edges = {7, 8.5, 9.5, 10, 10.5, 11.5, 13}},
                       .density = true});
    std::vector<double> x, y;
    for (int i = 0; i <= 120; ++i) {
        x.push_back(7.0 + 0.05 * i);
        y.push_back(std::exp(-0.5 * (x.back() - 10) * (x.back() - 10)) /
                    std::sqrt(6.283185307179586));
    }
    density.plot(x, y, {.label = "Expected"});
    density.set_title("Density, unequal bins");
    density.legend();
    Axes& dice = fig.subplot(2, 2, 3);
    std::vector<double> sums;
    for (int i = 0; i < 1000; ++i) {
        sums.push_back(static_cast<double>(random() % 6 + random() % 6 + 2));
    }
    dice.hist(sums);
    dice.axvline(7, {.dash = Dash::dashed(), .text = "Mean"});
    dice.axhline(150, {.text = "Limit"});
    dice.set_title("Whole numbers: two dice");
    return fig;
}

/// Texts of reference lines close to each other: few, many, at the edges
/// and at the same place; upright and lying ones.
Figure close_marks(const Theme& theme) {
    Figure fig({.width_mm = 200, .height_mm = 150, .theme = theme});
    std::vector<double> x, y;
    for (int i = 0; i <= 200; ++i) {
        x.push_back(0.5 * i);
        y.push_back(1.0 + 2.0 * std::exp(-0.002 * x.back() * x.back()));
    }
    Axes& few = fig.subplot(2, 2, 0);
    few.set_title("Few");
    few.axvline(0, {.text = "Start"});
    few.axvline(4, {.text = "A"});
    few.axvline(100, {.text = "B"});
    few.axvline(100, {.text = "End"});
    few.plot(x, y);
    Axes& many = fig.subplot(2, 2, 1);
    many.set_title("Many");
    for (int i = 0; i < 14; ++i) {
        many.axvline(20 + 4 * i, {.line_width_pt = 0.5,
                                  .text = std::to_string(i + 1)});
    }
    many.plot(x, y);
    Axes& more = fig.subplot(2, 2, 2);
    more.set_title("Too many: some texts are left out");
    for (int i = 0; i < 24; ++i) {
        more.axvline(40 + i, {.line_width_pt = 0.5,
                              .text = "M" + std::to_string(i + 1)});
    }
    more.plot(x, y);
    Axes& lying = fig.subplot(2, 2, 3);
    lying.set_title("From left to right");
    lying.plot(x, y);
    for (const double v : {1.0, 1.5, 1.55, 1.6, 3.0}) {
        lying.axhline(v, {.text = "Limit " + std::to_string(v).substr(0, 4)});
    }
    return fig;
}

/// Bars and histograms that are easy to get wrong.
Figure hard_bars() {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Figure fig({.width_mm = 240, .height_mm = 150});
    auto panel = [&](int i, const char* title) -> Axes& {
        Axes& ax = fig.subplot(2, 4, i);
        ax.set_title(title);
        return ax;
    };
    const std::vector<std::string> abc{"A", "B", "C"};
    panel(0, "All zero").bar(abc, std::vector<double>{0, 0, 0});
    panel(1, "One bar").bar({"Only"}, std::vector<double>{3});
    panel(2, "Missing value").bar(abc, std::vector<double>{2, nan, 1});
    panel(3, "All negative").bar(abc, std::vector<double>{-2, -3, -1});
    std::vector<double> many, at;
    for (int i = 0; i < 400; ++i) {
        at.push_back(i);
        many.push_back(1.0 + std::sin(0.05 * i));
    }
    panel(4, "400 bars").bar(at, many);
    panel(5, "One value").hist(std::vector<double>(20, 2.5));
    Axes& log = panel(6, "Counts, log scale");
    std::vector<double> tail;
    for (int i = 1; i <= 5000; ++i) tail.push_back(-std::log(i / 5001.0));
    log.hist(tail);
    log.set_yscale(Scale::Log);
    Axes& names = panel(7, "60 names");
    std::vector<std::string> long_names;
    std::vector<double> ones;
    for (int i = 1; i <= 60; ++i) {
        long_names.push_back("Part " + std::to_string(i));
        ones.push_back(1.0 + i % 3);
    }
    names.bar(long_names, ones);
    return fig;
}

/// Two lobes, for polar plots of any size.
void lobes(PolarAxes& ax) {
    std::vector<double> t, a, b;
    for (int i = 0; i <= 360; ++i) {
        t.push_back(i * 3.141592653589793 / 180.0);
        const double c = std::abs(std::cos(t.back()));
        a.push_back(c * c * c);
        b.push_back(0.75 * std::pow(std::abs(std::sin(t.back())), 1.5));
    }
    ax.plot(t, a, {.label = "Vertical"});
    ax.plot(t, b, {.label = "Horizontal"});
}

/// The kinds of polar plots.
Figure polar_kinds(const Theme& theme) {
    Figure fig({.width_mm = 200, .height_mm = 150, .theme = theme});
    std::vector<double> t, gain, wind, speed;
    for (int i = 0; i <= 720; ++i) {
        t.push_back(i * 3.141592653589793 / 360.0);
        const double u = 9.0 * std::sin(t.back());
        const double e = u == 0.0 ? 1.0 : std::sin(u) / u;
        gain.push_back(20.0 * std::log10(std::max(std::abs(e), 1e-6)));
    }
    PolarAxes& antenna = fig.polar(2, 2, 0);
    antenna.plot(t, gain, {.label = "Gain (dB)"});
    antenna.set_rlim(-40, 0);
    antenna.set_theta_zero(ThetaZero::North);
    antenna.set_theta_direction(ThetaDirection::Clockwise);
    antenna.set_title("Decibels, 0° at the top, clockwise");
    antenna.legend();

    std::mt19937 random(3);
    for (int i = 0; i < 250; ++i) {
        const double a = static_cast<double>(random()) / 4294967296.0;
        const double b = static_cast<double>(random()) / 4294967296.0;
        wind.push_back(0.8 + 1.4 * a * a - 0.9 * b);
        speed.push_back(14.0 * std::sqrt(a * b));
    }
    PolarAxes& compass = fig.polar(2, 2, 1);
    compass.scatter(wind, speed, {.label = "Wind (m/s)", .opacity = 0.6});
    compass.set_theta_zero(ThetaZero::North);
    compass.set_theta_direction(ThetaDirection::Clockwise);
    compass.set_thetaticks_deg({0, 45, 90, 135, 180, 225, 270, 315},
                               {"N", "NE", "E", "SE", "S", "SW", "W", "NW"});
    compass.set_title("Points, labels of your own");
    compass.legend({.loc = Loc::OutsideRight});

    PolarAxes& cut = fig.polar(2, 2, 2);
    lobes(cut);
    cut.set_rlim(0, 0.6);
    cut.set_title("Cut at the outer circle");

    PolarAxes& large = fig.polar(2, 2, 3);
    std::vector<double> big;
    for (const double a : t) {
        big.push_back(2.4e6 * (1.0 + 0.4 * std::cos(3 * a)));
    }
    large.plot(t, big, {.dash = Dash::dashed()});
    large.set_title("Large numbers");
    return fig;
}

/// The same plot at falling sizes.
Figure polar_sizes() {
    Figure fig({.width_mm = 250, .height_mm = 84});
    fig.gridspec(1, 5, {.width_ratios = {80, 60, 45, 35, 25}});
    for (int i = 0; i < 5; ++i) {
        lobes(fig.polar({.row = 0, .column = i}));
    }
    return fig;
}

/// A saddle and a peak from eight directions.
Figure surface_views() {
    Figure fig({.width_mm = 240, .height_mm = 200});
    const int n = 41;
    const auto x = line_values(n);
    const auto saddle = grid_values(n, n, [](double a, double b) {
        return a * a - b * b;
    });
    const auto peak = grid_values(n, n, [](double a, double b) {
        return std::exp(-8.0 * (a * a + b * b));
    });
    for (int i = 0; i < 16; ++i) {
        Axes3D& ax = fig.axes3d(4, 4, i);
        const int azimuth = -60 + 45 * (i % 8);
        ax.plot_surface(x, x, i < 8 ? saddle : peak);
        ax.view_init({.azimuth_deg = static_cast<double>(azimuth)});
        ax.set_title(std::string(i < 8 ? "Saddle, " : "Peak, ") +
                     (azimuth < 0 ? "−" : "") +
                     std::to_string(std::abs(azimuth)) + "°");
        ax.set_xlabel("x");
        ax.set_ylabel("y");
    }
    return fig;
}

/// What a surface can show besides its height.
Figure surface_kinds(const Theme& theme) {
    Figure fig({.width_mm = 240, .height_mm = 130, .theme = theme});
    const int n = 61;
    const auto x = line_values(n);
    const auto wave = grid_values(n, n, [](double a, double b) {
        return std::sin(5.0 * a) * std::cos(4.0 * b) + 0.3 * a;
    });
    const auto spot = grid_values(n, n, [](double a, double b) {
        return std::exp(-4.0 * (a * a + b * b));
    });
    auto panel = [&](int i, const char* title) -> Axes3D& {
        Axes3D& ax = fig.axes3d(2, 3, i);
        ax.set_title(title);
        ax.set_xlabel("x (mm)");
        ax.set_ylabel("y (mm)");
        return ax;
    };
    Axes3D& bar = panel(0, "Colour bar");
    bar.plot_surface(x, x, spot, {.cmap = Colormap::Turbo});
    bar.colorbar({.label = "Irradiance (W/mm²)"});
    Axes3D& phase = panel(1, "Colour from other values");
    phase.plot_surface(x, x, spot,
                       {.cmap = Colormap::RomaO,
                        .color_values = grid_values(
                            n, n, [](double a, double b) {
                                return std::remainder(
                                    9.0 * (a * a + b * b),
                                    6.283185307179586);
                            })});
    phase.colorbar({.label = "Phase (rad)"});
    Axes3D& lines = panel(2, "Mesh lines");
    lines.plot_surface(x, x, wave,
                       {.cmap = Colormap::Balance,
                        .line_color = Color{0, 0, 0, 90},
                        .max_cells = 30});
    Axes3D& cut = panel(3, "Cut at the limits");
    cut.plot_surface(x, x, wave);
    cut.set_zlim(-0.6, 0.6);
    cut.set_xlim(-0.8, 0.8);
    Axes3D& hole = panel(4, "Values missing");
    hole.plot_surface(x, x, grid_values(n, n, [](double a, double b) {
        const double r = std::hypot(a, b);
        return r > 1.0 || r < 0.3 ? std::nan("") : a * a - b * b;
    }));
    Axes3D& two = panel(5, "Two surfaces, no perspective");
    two.plot_surface(x, x, spot);
    std::vector<double> above;
    for (const double v : wave) above.push_back(1.8 + 0.2 * v);
    two.plot_surface(x, x, above, {.cmap = Colormap::Turbo});
    two.view_init({.elevation_deg = 15, .azimuth_deg = -50,
                   .projection = Projection::Orthographic});
    return fig;
}

/// The same surface from below, from above, along an axis, and small.
Figure surface_angles() {
    Figure fig({.width_mm = 240, .height_mm = 125});
    const int n = 41;
    const auto x = line_values(n);
    const auto z = grid_values(n, n, [](double a, double b) {
        return 25.0 * (a * a - b * b + 0.4 * a);
    });
    const std::vector<std::pair<std::string, View>> views{
        {"From below", {-25, -60}}, {"Level", {0, -60}},
        {"Along y", {30, -90}},     {"Along x", {30, 0}},
        {"Steep", {70, -60}},       {"From above", {90, -90}},
        {"Behind", {30, 120}},
        {"No perspective", {35, -45, Projection::Orthographic}}};
    for (std::size_t i = 0; i < views.size(); ++i) {
        Axes3D& ax = fig.axes3d(2, 4, static_cast<int>(i));
        ax.plot_surface(x, x, z);
        ax.view_init(views[i].second);
        ax.set_title(views[i].first);
        ax.set_xlabel("Width x (mm)");
        ax.set_ylabel("Depth y (mm)");
        ax.set_zlabel("Height (µm)");
    }
    return fig;
}

/// Surfaces that break naive layouts, one per panel.
Figure hard_surfaces() {
    using V = std::vector<double>;
    Figure fig({.width_mm = 240, .height_mm = 170});
    int next = 0;
    auto panel = [&](const char* title) -> Axes3D& {
        Axes3D& ax = fig.axes3d(3, 4, next++);
        ax.set_title(title);
        return ax;
    };
    const auto x = line_values(41);
    const auto saddle = grid_values(41, 41, [](double a, double b) {
        return a * a - b * b;
    });
    panel("No data");
    panel("One cell").plot_surface(V{0, 1}, V{0, 1}, V{0, 1, 2, 0});
    panel("Constant").plot_surface(x, x, V(41 * 41, 7.0));
    V huge;
    for (const double v : saddle) huge.push_back(5e9 + 2e6 * v);
    Axes3D& big = panel("Huge offset");
    big.plot_surface(x, x, huge);
    big.set_zlabel("Power (W)");
    // A sphere, with two heights over each point.
    V sx, sy, sz;
    for (int i = 0; i <= 30; ++i) {
        for (int j = 0; j <= 60; ++j) {
            const double p = 3.141592653589793 * i / 30;
            const double t = 3.141592653589793 * j / 30;
            sx.push_back(std::sin(p) * std::cos(t));
            sy.push_back(std::sin(p) * std::sin(t));
            sz.push_back(std::cos(p));
        }
    }
    Axes3D& ball = panel("Sphere");
    ball.plot_surface(sx, sy, sz, 31, 61);
    ball.set_box_aspect(1, 1, 1);
    Axes3D& flat = panel("Flat box");
    flat.plot_surface(x, x, saddle);
    flat.set_box_aspect(3, 1, 0.3);
    Axes3D& tall = panel("Tall box");
    tall.plot_surface(x, x, saddle);
    tall.set_box_aspect(1, 1, 4);
    Axes3D& turned = panel("Axes turned round");
    turned.plot_surface(x, x, saddle);
    turned.set_xlim(1, -1);
    turned.set_zlim(1, -1);
    Axes3D& names = panel("Own ticks");
    names.plot_surface(x, x, saddle);
    names.set_xticks({-1, 0, 1}, {"left", "middle", "right"});
    names.set_yticks({-1, 0, 1}, {"front", "centre", "back"});
    names.set_zticks({});
    Axes3D& many = panel("1000 x 1000 values");
    const auto m = line_values(1000);
    many.plot_surface(m, m, grid_values(1000, 1000, [](double a, double b) {
        return std::cos(12.0 * std::hypot(a, b));
    }));
    Axes3D& crossing = panel("Known limit: crossing");
    crossing.plot_surface(x, x, saddle);
    crossing.plot_surface(x, x, V(41 * 41, 0.0), {.cmap = Colormap::Turbo});
    Axes3D& jumps = panel("A step");
    jumps.plot_surface(x, x, grid_values(41, 41, [](double a, double b) {
        return a + b > 0.0 ? 1.0 : 0.0;
    }));
    return fig;
}

/// Title and note of the whole figure around panels with their own titles,
/// shared axes, equal scaling and the legend below.
Figure titles(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 85, .theme = theme});
    AxesGrid g = fig.subplots(1, 3, {.share_y = true});
    const auto t = line_values(200);
    for (std::size_t k = 0; k < g.size(); ++k) {
        std::vector<double> a, b;
        for (const double v : t) {
            const double turn = 3.14159265 * v;
            a.push_back((1.0 - 0.2 * static_cast<double>(k)) * std::cos(turn));
            b.push_back((0.6 + 0.2 * static_cast<double>(k)) * std::sin(turn));
        }
        g[k].plot(a, b, {.label = "Path"});
        g[k].scatter(std::vector{0.0}, std::vector{0.0},
                     {.label = "Centre", .marker = Marker::Cross});
        g[k].set_xlim(-1.1, 1.1);
        g[k].set_aspect(Aspect::Equal);
        g[k].set_title("Case " + std::to_string(k + 1));
        g[k].set_xlabel("x (mm)");
    }
    g[0].set_ylabel("y (mm)");
    fig.legend();
    fig.suptitle("Three paths around one centre");
    fig.note("Every path is drawn with 200 points. The panels share their y "
             "axis, both axes have the same scale, and this note is broken "
             "into lines at the width of the page.\n"
             "A second paragraph starts on a line of its own.");
    return fig;
}

/// The same around a round and a 3D panel.
Figure titles_round(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 80, .theme = theme});
    PolarAxes& polar = fig.polar(1, 2, 0);
    lobes(polar);
    polar.set_title("Round panel");
    Axes3D& ax = fig.axes3d(1, 2, 1);
    const auto x = line_values(41);
    ax.plot_surface(x, x, grid_values(41, 41, [](double a, double b) {
        return a * a - b * b;
    }));
    ax.set_title("3D panel");
    ax.colorbar({.label = "Height"});
    fig.suptitle("One title above panels of any kind, long enough to be "
                 "broken into two lines at the width of the page");
    fig.note("A note below them.");
    return fig;
}

/// Bands with two ends and with an open one, on linear and log axes and
/// over an image.
Figure bands(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 110, .theme = theme});
    const double inf = std::numeric_limits<double>::infinity();
    std::vector<double> x, y;
    for (const double t : line_values(200)) {
        x.push_back(5.0 + 5.0 * t);
        y.push_back(std::exp(-0.5 * (t * 3.0) * (t * 3.0)));
    }
    Axes& a = fig.subplot(2, 2, 0);
    a.plot(x, y, {.label = "Signal"});
    a.axvspan(4, 6, {.label = "Window"});
    a.axvspan(8, inf, {.label = "Not allowed", .color = theme.cycle[4]});
    a.axvline(8, {.color = theme.cycle[4], .dash = Dash::dashed()});
    a.axhspan(-inf, 0.1, {.label = "Noise", .color = theme.cycle[2]});
    a.legend();
    a.set_title("Two ends and open ends");

    Axes& b = fig.subplot(2, 2, 1);
    std::vector<double> f, gain;
    for (const double t : line_values(100)) {
        f.push_back(std::pow(10.0, 2.0 + 2.0 * t));
        gain.push_back(1.0 / std::hypot(1.0, f.back() / 100.0));
    }
    b.plot(f, gain);
    b.set_xscale(Scale::Log);
    b.set_yscale(Scale::Log);
    b.axvspan(10, 100, {.color = theme.cycle[1]});
    b.axhspan(0, 0.01);
    b.set_title("Log axes; the grey one starts at 0");

    Axes& c = fig.subplot(2, 2, 2);
    c.imshow(grid_values(40, 80, [](double u, double v) {
        return beam(u, v);
    }), 40, 80);
    c.axvspan(20, 35, {.color = Color{255, 255, 255}, .opacity = 0.35});
    c.axhspan(15, 25, {.color = theme.cycle[1], .opacity = 0.5});
    c.set_title("Above an image");

    Axes& d = fig.subplot(2, 2, 3);
    d.bar({"A", "B", "C", "D"}, std::vector<double>{3, 5, 4, 7},
          {.label = "Count"});
    d.axhspan(4.5, 6.5, {.label = "Target", .color = theme.cycle[2],
                         .opacity = 0.3});
    d.legend({.loc = Loc::UpperLeft});
    d.set_title("Below bars");
    return fig;
}

/// Every marker filled and hollow, at three sizes and in legends.
Figure hollow_markers(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 90, .theme = theme});
    fig.gridspec(1, 2, {.width_ratios = {1.3, 1}});
    Axes& a = fig.subplot({.column = 0});
    const std::vector<Marker> all{Marker::Circle,  Marker::Square,
                                  Marker::Triangle, Marker::Diamond,
                                  Marker::Star,    Marker::Plus,
                                  Marker::Cross};
    std::vector<double> rows;
    for (std::size_t k = 0; k < all.size(); ++k) {
        const double y = 6.0 - static_cast<double>(k);
        rows.push_back(y);
        double x = 0.0;
        for (const double size : {4.5, 8.0, 16.0}) {
            for (const bool hollow : {false, true}) {
                a.scatter(std::vector{x}, std::vector{y},
                          {.color = theme.cycle[k % 6], .marker = all[k],
                           .marker_size_pt = size, .hollow = hollow});
                x += 1.0;
            }
        }
    }
    a.set_xlim(-0.6, 5.6);
    a.set_ylim(-0.7, 6.7);
    a.set_xticks({0, 1, 2, 3, 4, 5}, {"4.5 pt", "hollow", "8 pt", "hollow",
                                      "16 pt", "hollow"});
    a.set_yticks(rows, {"Circle", "Square", "Triangle", "Diamond", "Star",
                        "Plus", "Cross"});
    a.set_title("Filled and hollow");

    Axes& b = fig.subplot({.column = 1});
    std::vector<double> x, y, z;
    for (int i = 0; i < 9; ++i) {
        x.push_back(i);
        y.push_back(std::sqrt(static_cast<double>(i)));
        z.push_back(0.5 * std::sqrt(static_cast<double>(i)) + 1.5);
    }
    b.plot(x, y, {.label = "Line, hollow", .marker = Marker::Circle,
                  .marker_size_pt = 6, .hollow = true});
    b.plot(x, z, {.label = "Line, star", .marker = Marker::Star,
                  .marker_size_pt = 7});
    b.scatter(x, std::vector<double>(9, 0.5),
              {.label = "Points, half opaque", .marker = Marker::Diamond,
               .marker_size_pt = 8, .opacity = 0.5, .hollow = true});
    b.legend({.loc = Loc::OutsideBelow, .columns = 1});
    b.set_title("In plots and legends");
    fig.legend({.entries = {{.label = "By hand", .marker = Marker::Star,
                             .marker_size_pt = 8, .line = false},
                            {.label = "By hand, hollow",
                             .marker = Marker::Star, .marker_size_pt = 8,
                             .line = false, .hollow = true},
                            {.label = "Square", .color = theme.cycle[4],
                             .marker = Marker::Square, .line = false,
                             .hollow = true}}});
    return fig;
}

/// Uneven, logarithmic, slanted and curved cells.
Figure meshes(const Theme& theme) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Figure fig({.width_mm = 170, .height_mm = 130, .theme = theme});
    Axes& a = fig.subplot(2, 2, 0);
    a.pcolormesh(std::vector<double>{0, 1, 3, 6, 10, 15},
                 std::vector<double>{0, 0.5, 2, 3.7, 5},
                 std::vector<double>{0, 1, 2, 3, 4,  //
                                     5, nan, 7, 8, 9,  //
                                     10, 11, 12, nan, 14,  //
                                     15, 16, 17, 18, 19});
    a.colorbar({.label = "Value"});
    a.set_title("Edges given, two values missing");

    Axes& b = fig.subplot(2, 2, 1);
    std::vector<double> f, r, v;
    for (int i = 0; i < 60; ++i) f.push_back(std::pow(10.0, i / 20.0));
    for (int j = 0; j < 40; ++j) r.push_back(0.01 * (j + 1) * (j + 1));
    for (const double q : r) {
        for (const double p : f) {
            v.push_back(std::sin(3.0 * std::log10(p)) / (1.0 + q));
        }
    }
    b.pcolormesh(f, r, v, {.cmap = Colormap::Balance});
    b.set_xscale(Scale::Log);
    b.set_yscale(Scale::Log);
    b.colorbar();
    b.set_title("Centres on log axes");

    Axes& c = fig.subplot(2, 2, 2);
    std::vector<double> x, y, z;
    for (int j = -20; j <= 20; ++j) {
        for (int i = -20; i <= 20; ++i) {
            x.push_back(i + 0.5 * j);
            y.push_back(0.8 * j - 0.15 * i);
            const double q = std::hypot(x.back(), y.back());
            z.push_back(std::cos(0.6 * q) / (1.0 + 0.1 * q));
        }
    }
    c.pcolormesh(x, y, z, 41, 41);
    c.set_aspect(Aspect::Equal);
    c.colorbar();
    c.set_title("Slanted grid");

    Axes& d = fig.subplot(2, 2, 3);
    x.clear();
    y.clear();
    z.clear();
    for (int j = 0; j < 12; ++j) {
        for (int i = 0; i < 30; ++i) {
            const double turn = 3.14159265 * (i + 0.5) / 30.0;
            const double radius = 1.0 + 0.1 * j;
            x.push_back(radius * std::cos(turn));
            y.push_back(radius * std::sin(turn));
            z.push_back(i % 7 == 3 && j % 4 == 2 ? nan : std::sin(5 * turn) *
                                                             radius);
        }
    }
    d.pcolormesh(x, y, z, 12, 30, {.cmap = Colormap::Turbo});
    d.set_aspect(Aspect::Equal);
    d.set_title("Curved grid with holes");
    return fig;
}

/// The largest usual sizes: 257 x 257 slanted and 200 x 200 uneven cells.
Figure large_meshes(const Theme& theme) {
    Figure fig({.width_mm = 170, .height_mm = 80, .theme = theme});
    std::vector<double> x, y, z;
    for (int j = -128; j <= 128; ++j) {
        for (int i = -128; i <= 128; ++i) {
            x.push_back(0.1 * i + 0.03 * j);
            y.push_back(0.09 * j);
            z.push_back(beam(0.03 * x.back(), 0.05 * y.back()));
        }
    }
    Axes& a = fig.subplot(1, 2, 0);
    a.pcolormesh(x, y, z, 257, 257);
    a.set_aspect(Aspect::Equal);
    a.set_title("257 x 257, slanted");
    std::vector<double> u, v;
    for (int i = 0; i < 200; ++i) {
        u.push_back(std::sinh(0.02 * (i - 99.5)));
    }
    for (const double q : u) {
        for (const double p : u) v.push_back(std::sin(4 * p) * std::cos(3 * q));
    }
    Axes& b = fig.subplot(1, 2, 1);
    b.pcolormesh(u, u, v);
    b.set_title("200 x 200, uneven");
    return fig;
}

/// Long texts under many bars, as names and as own ticks.
Figure many_names(const Theme& theme) {
    Figure fig({.width_mm = 170, .height_mm = 170, .theme = theme});
    int panel = 0;
    for (const int n : {30, 60}) {
        std::vector<std::string> names;
        std::vector<double> at, values;
        for (int i = 0; i < n; ++i) {
            names.push_back("Element " + std::to_string(i + 1));
            at.push_back(i);
            values.push_back(1.0 + std::sin(0.4 * i));
        }
        Axes& a = fig.subplot(4, 1, panel++);
        a.bar(names, values);
        a.set_title(std::to_string(n) + " names");
        Axes& b = fig.subplot(4, 1, panel++);
        b.bar(at, values);
        b.set_xticks(at, names);
        b.set_title(std::to_string(n) + " own ticks");
    }
    return fig;
}

/// A legend beside the panel that is higher than the page in one column.
Figure tall_legend(const Theme& theme) {
    Figure fig({.width_mm = 150, .height_mm = 66, .theme = theme});
    Axes& ax = fig.subplot(1, 1, 0);
    const auto x = line_values(50);
    for (int k = 0; k < 16; ++k) {
        std::vector<double> y;
        for (const double v : x) y.push_back(std::sin(3.0 * v + 0.2 * k));
        ax.plot(x, y, {.label = "Run " + std::to_string(k + 1)});
    }
    ax.legend({.loc = Loc::OutsideRight});
    return fig;
}

/// Large numbers on short axes: two or three ticks, never a lone 0.000.
Figure narrow_ticks(const Theme& theme) {
    Theme large = theme;
    large.tick_size_pt = 14;
    Figure fig({.width_mm = 190, .height_mm = 60, .theme = large});
    int panel = 0;
    for (const auto& [low, high] :
         {std::pair{-0.047, 0.047}, {1.12, 1.88}, {-0.9, 0.9}}) {
        Axes& ax = fig.subplot(1, 3, panel++);
        ax.set_xlim(low, high);
        ax.plot(std::vector{low, high}, std::vector{low, high});
    }
    return fig;
}

/// Panels with equal scaling in the middle of wide cells: the title of the
/// figure stands above the leftmost one.
Figure title_above_equal(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 60, .theme = theme});
    AxesGrid g = fig.subplots(1, 2);
    for (std::size_t k = 0; k < 2; ++k) {
        g[k].plot(std::vector{0.0, 1.0}, std::vector{0.0, 1.0});
        g[k].set_aspect(Aspect::Equal);
        g[k].set_title(k == 0 ? "First" : "Second");
    }
    fig.suptitle("Two square panels");
    return fig;
}

/// Where the automatic legend goes when no corner is free.
Figure legend_places(const Theme& theme) {
    Figure fig({.width_mm = 170, .height_mm = 120, .theme = theme});
    const auto t = line_values(401);
    auto curve = [&](Axes& ax, const char* name, const auto& f) {
        std::vector<double> y;
        for (const double v : t) y.push_back(f(v));
        ax.plot(t, y, {.label = name});
    };
    auto bell = [](double v, double at, double width) {
        const double q = (v - at) / width;
        return std::exp(-0.5 * q * q);
    };
    Axes& a = fig.subplot(2, 2, 0);
    curve(a, "Middle", [&](double v) { return bell(v, 0.2, 0.3); });
    curve(a, "Sides", [&](double v) {
        return bell(v, -0.95, 0.1) + bell(v, 0.95, 0.1);
    });
    a.legend();
    a.set_title("Free only between the peaks");
    Axes& b = fig.subplot(2, 2, 1);
    curve(b, "Peak", [&](double v) { return bell(v, 0.0, 0.05); });
    curve(b, "Noise", [&](double v) {
        return std::abs(v) < 0.3 ? std::nan("")
                                 : 0.5 + 0.5 * std::sin(160.0 * v);
    });
    b.legend();
    b.set_title("Nothing free: not on the peak");
    Axes& c = fig.subplot(2, 2, 2);
    c.plot(std::vector{0.0, 1.0, 2.0}, std::vector{0.0, 1.0, 0.0},
           {.label = "Three points"});
    c.legend();
    c.set_title("Few points");
    Axes& d = fig.subplot(2, 2, 3);
    curve(d, "Cosine", [](double v) { return std::cos(9.0 * v); });
    curve(d, "Sine", [](double v) { return std::sin(9.0 * v); });
    d.legend();
    d.set_title("Waves");
    return fig;
}

/// Equal scaling in a grid with an empty cell and the legend below.
Figure grid_with_gap(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 110, .theme = theme});
    for (int k = 0; k < 3; ++k) {
        Axes& ax = fig.subplot(2, 2, k);
        ax.plot(std::vector{-1.0, 1.0}, std::vector{-1.0, 1.0},
                {.label = "Up"});
        ax.plot(std::vector{-1.0, 1.0}, std::vector{1.0, -1.0},
                {.label = "Down"});
        ax.set_aspect(Aspect::Equal);
        ax.set_title("Panel " + std::to_string(k + 1));
        ax.set_xlabel("x (mm)");
        ax.set_ylabel("y (mm)");
    }
    fig.legend();
    fig.suptitle("Three of four cells");
    return fig;
}

/// The two cyclic maps on the same phase.
Figure cyclic_maps(const Theme& theme) {
    Figure fig({.width_mm = 160, .height_mm = 70, .theme = theme});
    int panel = 0;
    const auto phase = grid_values(201, 201, [](double a, double b) {
        return 9.0 * (a * a + b * b) + std::atan2(b, a);
    });
    for (const auto& [name, map] :
         {std::pair{"romaO", Colormap::RomaO},
          std::pair{"twilight", Colormap::Twilight}}) {
        Axes& ax = fig.subplot(1, 2, panel++);
        ax.imshow(phase, 201, 201, {.cmap = map,
                                    .extent = Extent{-1, 1, -1, 1},
                                    .origin = Origin::Lower});
        ax.colorbar({.label = "Phase (rad)"});
        ax.set_title(name);
    }
    return fig;
}

}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path out = argc > 1 ? argv[1] : ".";
    for (const auto& [name, card] :
         {std::pair{"test_card", test_card()},
          std::pair{"image_card", image_card()}}) {
        const auto svg = write_svg(card);
        const auto pdf = write_pdf({card}, {.title = name});
        const auto image = render_image(card, 200);
        if (!svg || !pdf || !image) {
            std::fprintf(stderr, "%s\n", (!svg   ? svg.error()
                                          : !pdf ? pdf.error()
                                                 : image.error())
                                             .message.c_str());
            return 1;
        }
        const auto png = write_png(*image, 200);
        const std::string file = name;
        if (!png || !write(out / (file + ".svg"), *svg) ||
            !write(out / (file + ".pdf"), *pdf) ||
            !write(out / (file + ".png"), *png)) {
            std::fprintf(stderr, "cannot write to %s\n",
                         out.string().c_str());
            return 1;
        }
    }
    for (const auto& [name, fig] :
         {std::pair<const char*, Figure (*)()>{"hard_cases.png", hard_cases},
          {"hard_images.png", hard_images},
          {"legends.png", legends},
          {"hard_bars.png", hard_bars},
          {"polar_sizes.png", polar_sizes},
          {"surface_views.png", surface_views},
          {"surface_angles.png", surface_angles},
          {"hard_surfaces.png", hard_surfaces}}) {
        const auto saved = fig().save(out / name, {.dpi = 180});
        if (saved) continue;
        std::fprintf(stderr, "%s\n", saved.error().message.c_str());
        return 1;
    }
    for (const bool dark : {false, true}) {
        const Theme theme = dark ? themes::dark() : themes::light();
        const std::string end = dark ? "_dark" : "_light";
        for (const char* ending : {".png", ".pdf", ".svg"}) {
            for (const auto& [name, draw] :
                 {std::pair<const char*, Figure (*)(const Theme&)>{
                      "images", images},
                  {"colorbars", colorbars},
                  {"bar_kinds", bar_kinds},
                  {"histograms", histograms},
                  {"polar_kinds", polar_kinds},
                  {"surface_kinds", surface_kinds},
                  {"titles", titles},
                  {"titles_round", titles_round},
                  {"bands", bands},
                  {"hollow_markers", hollow_markers},
                  {"meshes", meshes},
                  {"large_meshes", large_meshes},
                  {"many_names", many_names},
                  {"tall_legend", tall_legend},
                  {"narrow_ticks", narrow_ticks},
                  {"title_above_equal", title_above_equal},
                  {"legend_places", legend_places},
                  {"grid_with_gap", grid_with_gap},
                  {"cyclic_maps", cyclic_maps},
                  {"close_marks", close_marks}}) {
                const auto saved = draw(theme).save(out / (name + end +
                                                           ending));
                if (saved) continue;
                std::fprintf(stderr, "%s\n", saved.error().message.c_str());
                return 1;
            }
        }
    }
    return 0;
}
