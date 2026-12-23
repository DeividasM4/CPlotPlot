/// @file
/// The reference figures of docs/style/ that the library can draw so far:
/// line plots with a legend, scatter plots in panels that share their axes,
/// bars and a histogram, a polar plot, a 3D surface, and an image with its
/// cross-sections and results.
/// The data are those of docs/style/make_reference.py.
/// Usage: cplotplot_reference_figures [FOLDER]   (default: this folder)

#include <cplotplot/cplotplot.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace cplotplot;

namespace {

std::vector<double> linspace(double first, double last, int n) {
    std::vector<double> v;
    for (int i = 0; i < n; ++i) {
        v.push_back(first + (last - first) * i / (n - 1));
    }
    return v;
}

/// Colour is the field, dash the direction.
Figure lines(const Theme& theme) {
    struct Curve {
        std::string field;
        double tangential, sagittal;  // how fast it falls
    };
    const std::vector<Curve> curves{
        {"0°", 0.12, 0.12}, {"7°", 0.35, 0.6}, {"10°", 0.95, 1.7}};
    const std::vector<double> freq = linspace(0.0, 200.0, 400);
    std::vector<double> limit;
    for (const double f : freq) {
        const double x = f / 210.0;
        limit.push_back(2.0 / std::numbers::pi *
                        (std::acos(x) - x * std::sqrt(1.0 - x * x)));
    }
    auto falling = [&](double k) {
        std::vector<double> y;
        for (std::size_t i = 0; i < freq.size(); ++i) {
            const double t = freq[i] / 110.0;
            y.push_back(limit[i] * std::exp(-k * t * t));
        }
        return y;
    };

    Figure fig({.width_mm = 150, .height_mm = 90, .theme = theme});
    Axes& ax = fig.subplot(1, 1, 0);
    ax.plot(freq, limit, {.color = theme.muted, .line_width_pt = 1.1,
                          .dash = Dash::dotted()});
    std::vector<LegendEntry> entries;
    for (std::size_t i = 0; i < curves.size(); ++i) {
        const Color c = theme.cycle[i];
        ax.plot(freq, falling(curves[i].tangential), {.color = c});
        ax.plot(freq, falling(curves[i].sagittal),
                {.color = c, .dash = Dash::dashed()});
        entries.push_back({.label = "Field " + curves[i].field, .color = c});
    }
    entries.push_back({.label = "Tangential"});
    entries.push_back({.label = "Sagittal", .dash = Dash::dashed()});
    entries.push_back({.label = "Diffraction limit", .line_width_pt = 1.1,
                       .dash = Dash::dotted()});
    ax.set_xlim(0, 200);
    ax.set_ylim(0, 1.02);
    ax.set_xlabel("Spatial frequency (cycles/mm)");
    ax.set_ylabel("Modulation");
    ax.set_title("Polychromatic MTF");
    ax.legend({.loc = Loc::UpperRight, .columns = 2, .entries = entries});
    return fig;
}

/// Three panels with equal scaling and one scale for all.
Figure spots(const Theme& theme) {
    struct Wave {
        std::string name;
        double defocus;
        Marker marker;
    };
    const std::vector<Wave> waves{{"486 nm", 1.6, Marker::Circle},
                                  {"588 nm", 0.0, Marker::Square},
                                  {"656 nm", -1.0, Marker::Triangle}};
    const std::vector<std::string> fields{"0°", "7°", "10°"};
    const std::vector<double> coma{0.0, 2.6, 4.4};

    Figure fig({.width_mm = 165, .height_mm = 74, .theme = theme});
    AxesGrid axes = fig.subplots(1, 3, {.share_x = true, .share_y = true});
    const std::vector<double> grid = linspace(-1.0, 1.0, 23);
    for (std::size_t p = 0; p < 3; ++p) {
        Axes& ax = axes[p];
        for (const Wave& w : waves) {
            std::vector<double> x, y;
            for (const double py : grid) {
                for (const double px : grid) {
                    const double r2 = px * px + py * py;
                    if (std::hypot(px, py) > 1.0) continue;
                    const double k = 1.2 * r2 + w.defocus;
                    x.push_back(px * k + coma[p] * px * py);
                    y.push_back(py * k +
                                coma[p] * 0.5 * (r2 + 2.0 * py * py) -
                                coma[p] / 2.0);
                }
            }
            ax.scatter(x, y, {.label = w.name, .marker = w.marker,
                              .marker_size_pt = 2.2});
        }
        std::vector<double> cx, cy;
        for (const double t : linspace(0.0, 2.0 * std::numbers::pi, 200)) {
            cx.push_back(2.8 * std::cos(t));
            cy.push_back(2.8 * std::sin(t));
        }
        ax.plot(cx, cy, {.label = "Airy disc", .color = theme.muted,
                         .line_width_pt = 0.9});
        ax.set_aspect(Aspect::Equal);
        ax.set_xlim(-7, 7);
        ax.set_ylim(-7, 7);
        ax.set_xticks({-5, 0, 5});
        ax.set_yticks({-5, 0, 5});
        ax.set_xlabel("x (µm)");
        ax.set_title("Field " + fields[p]);
    }
    axes[0].set_ylabel("y (µm)");
    fig.legend({.columns = 4, .marker_scale = 1.8});
    return fig;
}

/// Grouped bars and a histogram. The histogram's data follow the same
/// distribution as those of make_reference.py, with other random numbers.
Figure bars(const Theme& theme) {
    const std::vector<std::string> names{"SPH", "COMA", "AST", "FCUR",
                                         "DIST"};
    const std::vector<double> first{0.8, -0.5, 0.35, 0.6, -0.2};
    const std::vector<double> second{-0.65, 0.42, -0.2, -0.15, 0.3};
    std::mt19937 random(2);
    std::vector<double> errors;
    for (int i = 0; i < 2000; ++i) {
        double sum = 0.0;  // gamma distribution of shape 9
        for (int k = 0; k < 9; ++k) {
            sum -= std::log((static_cast<double>(random()) + 1.0) /
                            4294967297.0);
        }
        errors.push_back(0.011 * sum);
    }
    std::vector<double> sorted = errors;
    std::sort(sorted.begin(), sorted.end());
    const double most = sorted[sorted.size() * 9 / 10];

    Figure fig({.width_mm = 165, .height_mm = 72, .theme = theme});
    Axes& a = fig.subplot(1, 2, 0);
    a.bar(names, first, {.label = "Surface 1"});
    a.bar(names, second, {.label = "Surface 2"});
    a.set_ylabel("Coefficient (waves)");
    a.set_title("Bars");
    a.legend();
    Axes& b = fig.subplot(1, 2, 1);
    b.hist(errors, {.bins = {.count = 28}});
    b.axvline(most, {.color = theme.cycle[1], .dash = Dash::dashed(),
                     .text = "90 %"});
    b.set_xlabel("RMS wavefront error (waves)");
    b.set_ylabel("Trials");
    b.set_title("Histogram");
    return fig;
}

/// Two lobes over a full turn.
Figure polar(const Theme& theme) {
    const std::vector<double> t = linspace(0.0, 2.0 * std::numbers::pi, 721);
    std::vector<double> vertical, horizontal;
    for (const double a : t) {
        const double c = std::abs(std::cos(a)), s = std::abs(std::sin(a));
        vertical.push_back(c * c * c);
        horizontal.push_back(0.75 * s * std::sqrt(s));
    }
    Figure fig({.width_mm = 82.5, .height_mm = 80, .theme = theme});
    PolarAxes& ax = fig.polar(1, 1, 0);
    ax.plot(t, vertical, {.label = "Vertical"});
    ax.plot(t, horizontal, {.label = "Horizontal"});
    ax.set_title("Polar");
    ax.legend();
    return fig;
}

/// A surface over a disc, given at rings and spokes.
Figure surface(const Theme& theme) {
    const int rings = 41, spokes = 145;
    std::vector<double> x, y, z;
    for (const double r : linspace(0.0, 1.0, rings)) {
        for (const double t :
             linspace(0.0, 2.0 * std::numbers::pi, spokes)) {
            const double r2 = r * r;
            x.push_back(r * std::cos(t));
            y.push_back(r * std::sin(t));
            z.push_back(0.35 * (6.0 * r2 * r2 - 6.0 * r2 + 1.0) +
                        0.25 * r2 * std::cos(2.0 * t));
        }
    }
    Figure fig({.width_mm = 82.5, .height_mm = 80, .theme = theme});
    Axes3D& ax = fig.axes3d(1, 1, 0);
    ax.plot_surface(x, y, z, rings, spokes);
    ax.view_init({.elevation_deg = 28, .azimuth_deg = -58});
    ax.set_xticks({-1, 0, 1});
    ax.set_yticks({-1, 0, 1});
    ax.set_xlabel("x");
    ax.set_ylabel("y");
    ax.set_zlabel("OPD (waves)");
    ax.set_title("Surface");
    return fig;
}

/// Bessel function J0 as the mean of cos(x sin t) over half a turn.
double bessel_j0(double x) {
    constexpr int kSteps = 128;
    double sum = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        sum += std::cos(x * std::sin(std::numbers::pi * i / kSteps));
    }
    return sum / kSteps;
}

/// An image with both cross-sections and results in the free corner. The
/// colours show the intensity to a power below 1, so faint rings are
/// visible; the cross-sections are linear.
Figure beam_profile(const Theme& theme, Colormap map, double gamma) {
    constexpr int n = 221;
    constexpr double half = 420.0, core = 41.73;  // µm
    const std::vector<double> x = linspace(-half, half, n);
    std::mt19937 random(1);
    auto noise = [&random] {  // normal distribution, the same everywhere
        const double u =
            (static_cast<double>(random()) + 1.0) / 4294967297.0;
        const double v = static_cast<double>(random()) / 4294967296.0;
        return std::sqrt(-2.0 * std::log(u)) *
               std::cos(2.0 * std::numbers::pi * v);
    };
    std::vector<double> intensity;
    for (const double b : x) {
        for (const double a : x) {
            const double r = std::hypot(a, b);
            const double j = bessel_j0(2.4048 * r / core);
            intensity.push_back(std::max(
                j * j * std::exp(-2.0 * r * r / (700.0 * 700.0)) +
                    0.004 * noise(), 0.0));
        }
    }
    const double peak = *std::max_element(intensity.begin(), intensity.end());
    std::vector<double> row, column;
    for (std::size_t i = 0; i < intensity.size(); ++i) {
        intensity[i] /= peak;
        if (i / n == n / 2) row.push_back(intensity[i]);
        if (i % n == n / 2) column.push_back(intensity[i]);
    }

    Figure fig({.width_mm = 150, .height_mm = 146, .theme = theme});
    fig.gridspec(2, 2, {.width_ratios = {4, 1.05},
                        .height_ratios = {1.05, 4}});
    Axes& image = fig.subplot({.row = 1, .column = 0});
    image.imshow(intensity, n, n,
                 {.cmap = map,
                  .scale = {.scaling = Scaling::Power, .gamma = gamma},
                  .extent = Extent{-half, half, -half, half},
                  .origin = Origin::Lower});
    const std::vector<double> ends{-half, half}, zero{0.0, 0.0};
    const PlotOptions cut{.color = Color{255, 255, 255, 204},
                          .line_width_pt = 0.8, .dash = Dash::dash_dot()};
    image.plot(ends, zero, cut);
    image.plot(zero, ends, cut);
    image.set_xlabel("x (µm)");
    image.set_ylabel("y (µm)");

    Axes& top = fig.subplot({.row = 0, .column = 0}, {.share_x = &image});
    top.plot(x, row);
    top.set_ylim(-0.03, 1.05);
    top.set_yticks({0, 0.5, 1});
    top.set_ylabel("I(x) / I₀");
    Axes& side = fig.subplot({.row = 1, .column = 1}, {.share_y = &image});
    side.plot(column, x);
    side.set_xlim(-0.03, 1.05);
    side.set_xticks({0, 0.5, 1});
    side.set_xlabel("I(y) / I₀");
    fig.readout({.row = 0, .column = 1}, {{"Central diameter", "83.5 µm"},
                                          {"Ring period", "54.5 µm"}});
    return fig;
}

/// A resonance measured at frequencies on a log scale: an image with cells
/// of different widths, its peaks with a band around the usual ones, and a
/// title and a note for the whole figure.
Figure annotated(const Theme& theme) {
    std::vector<double> frequency, power, values, peak;
    for (int i = 0; i <= 80; ++i) {
        frequency.push_back(std::pow(10.0, 1.0 + i / 40.0));
    }
    for (const double p : {0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 10.0}) {
        power.push_back(p);
        const double centre = 90.0 + 11.0 * p;
        for (const double f : frequency) {
            const double d = 6.0 * std::log(f / centre);
            values.push_back(p / (1.0 + d * d));
        }
        peak.push_back(centre);
    }
    Figure fig({.width_mm = 160, .height_mm = 75, .theme = theme});
    Axes& image = fig.subplot(1, 2, 0);
    image.pcolormesh(frequency, power, values);
    image.set_xscale(Scale::Log);
    image.colorbar({.label = "Response"});
    image.set_xlabel("Frequency (Hz)");
    image.set_ylabel("Power (W)");
    image.set_title("Response");
    Axes& peaks = fig.subplot(1, 2, 1);
    peaks.axhspan(100, 150, {.label = "Usual range",
                             .color = theme.cycle[2]});
    peaks.axvspan(8, std::numeric_limits<double>::infinity(),
                  {.label = "Above the rated power",
                   .color = theme.cycle[4]});
    peaks.plot(power, peak, {.label = "Measured", .marker = Marker::Circle,
                             .marker_size_pt = 6, .hollow = true});
    peaks.scatter(std::vector{5.0}, std::vector{145.0},
                  {.label = "Data sheet", .marker = Marker::Star,
                   .marker_size_pt = 9});
    peaks.set_xlabel("Power (W)");
    peaks.set_ylabel("Peak (Hz)");
    peaks.set_title("Peak");
    peaks.legend({.loc = Loc::OutsideBelow, .columns = 2});
    fig.suptitle("Resonance over power");
    fig.note("The powers were not chosen at equal distances; each row of the "
             "image reaches halfway to the next one. Made-up data.");
    return fig;
}

}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path out = argc > 1 ? argv[1] : ".";
    for (const bool dark : {false, true}) {
        const Theme theme = dark ? themes::dark() : themes::light();
        const std::string suffix = dark ? "_dark" : "_light";
        const std::pair<const char*, Figure> figures[]{
            {"lines", lines(theme)},
            {"spots", spots(theme)},
            {"bars", bars(theme)},
            {"polar", polar(theme)},
            {"surface", surface(theme)},
            {"beam_profile_turbo", beam_profile(theme, Colormap::Turbo, 0.6)},
            {"beam_profile_viridis",
             beam_profile(theme, Colormap::Viridis, 0.5)},
            {"annotated", annotated(theme)}};
        for (const auto& [name, fig] : figures) {
            for (const char* ending : {".svg", ".pdf", ".png"}) {
                const auto saved = fig.save(out / (name + suffix + ending));
                if (saved) continue;
                std::fprintf(stderr, "%s\n", saved.error().message.c_str());
                return 1;
            }
        }
    }
    return 0;
}
