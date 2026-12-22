/// @file
/// The two reference figures of docs/style/ that milestone 1 covers: line
/// plots with a legend, and scatter plots in panels that share their axes.
/// The data are those of docs/style/make_reference.py.
/// Usage: cplotplot_reference_figures [FOLDER]   (default: this folder)

#include <cplotplot/cplotplot.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numbers>
#include <string>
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

}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path out = argc > 1 ? argv[1] : ".";
    for (const bool dark : {false, true}) {
        const Theme theme = dark ? themes::dark() : themes::light();
        const std::string suffix = dark ? "_dark" : "_light";
        for (const char* ending : {".svg", ".pdf", ".png"}) {
            const auto a = lines(theme).save(out / ("lines" + suffix + ending));
            const auto b = spots(theme).save(out / ("spots" + suffix + ending));
            for (const auto* r : {&a, &b}) {
                if (*r) continue;
                std::fprintf(stderr, "%s\n", r->error().message.c_str());
                return 1;
            }
        }
    }
    return 0;
}
