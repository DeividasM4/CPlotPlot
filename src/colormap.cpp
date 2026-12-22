#include <cplotplot/colormap.hpp>

#include "colormap_tables.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace cplotplot {

namespace {

const detail::ColorTable& table(Colormap map) noexcept {
    switch (map) {
    case Colormap::Turbo: return detail::kTurbo;
    case Colormap::Balance: return detail::kBalance;
    case Colormap::RomaO: return detail::kRomaO;
    case Colormap::Viridis: break;
    }
    return detail::kViridis;
}

/// Limits after the automatic ones are filled in.
struct Limits {
    double lo;
    double hi;
};

Unexpected<Error> invalid(const char* message) {
    return unexpected(Error{code::kScaleInvalid, message});
}

/// Smallest and largest usable value; lo > hi when there is none.
Limits data_range(std::span<const double> values, bool log) {
    Limits r{1.0, 0.0};
    bool any = false;
    for (const double v : values) {
        if (!std::isfinite(v) || (log && v <= 0.0)) continue;
        r.lo = any ? std::min(r.lo, v) : v;
        r.hi = any ? std::max(r.hi, v) : v;
        any = true;
    }
    return r;
}

/// Position of @p v between the limits, without wrapping. @p v lies
/// strictly between them, or anywhere for a cyclic map.
double position(double v, Limits lim, bool log) {
    if (log) {
        v = std::log10(v);
        lim = {std::log10(lim.lo), std::log10(lim.hi)};
    } else if (!std::isfinite(lim.hi - lim.lo)) {
        // Limits near the largest double: halve, so the span is finite.
        v /= 2;
        lim = {lim.lo / 2, lim.hi / 2};
    }
    const double span = lim.hi - lim.lo;
    if (!(span > 0.0)) return 0.5;  // neighbouring doubles, equal logs
    if (v >= lim.lo && v <= lim.hi) return (v - lim.lo) / span;
    return (std::fmod(v, span) - std::fmod(lim.lo, span)) / span;
}

double apply_gamma(double t, double gamma, Colormap map) {
    if (map != Colormap::Balance) return std::pow(t, gamma);
    const double u = 2.0 * t - 1.0;
    return 0.5 + 0.5 * std::copysign(std::pow(std::abs(u), gamma), u);
}

}  // namespace

Color sample(Colormap map, double t) noexcept {
    if (!std::isfinite(t)) return {0, 0, 0, 0};
    if (map == Colormap::RomaO) t -= std::floor(t);
    const detail::ColorTable& colors = table(map);
    const auto n = static_cast<double>(colors.size());
    const double cell = std::clamp(std::floor(t * n), 0.0, n - 1.0);
    const std::uint32_t c = colors[static_cast<std::size_t>(cell)];
    return {static_cast<std::uint8_t>(c >> 16U & 0xffU),
            static_cast<std::uint8_t>(c >> 8U & 0xffU),
            static_cast<std::uint8_t>(c & 0xffU), 255};
}

Expected<std::vector<Color>> map_colors(std::span<const double> values,
                                        Colormap map,
                                        const ColorScale& scale) {
    const bool log = scale.scaling == Scaling::Log;
    const bool power = scale.scaling == Scaling::Power;
    const bool cyclic = map == Colormap::RomaO;
    if ((scale.vmin && !std::isfinite(*scale.vmin)) ||
        (scale.vmax && !std::isfinite(*scale.vmax))) {
        return invalid("vmin and vmax must be finite");
    }
    if (power && !(std::isfinite(scale.gamma) && scale.gamma > 0.0)) {
        return invalid("gamma must be finite and above zero");
    }

    // Limits. `from_data` marks those that come from the values: they may
    // coincide, or lie beyond a limit the caller gave, without an error.
    const Limits range = data_range(values, log);
    bool from_data = false;
    Limits lim{};
    if (scale.vmin && scale.vmax) {
        lim = {*scale.vmin, *scale.vmax};
    } else if (cyclic) {
        constexpr double kTurn = 2.0 * std::numbers::pi;
        lim = {-std::numbers::pi, std::numbers::pi};
        if (scale.vmin) lim = {*scale.vmin, *scale.vmin + kTurn};
        if (scale.vmax) lim = {*scale.vmax - kTurn, *scale.vmax};
    } else if (map == Colormap::Balance) {
        double m = std::max(std::abs(range.lo), std::abs(range.hi));
        if (m == 0.0) m = 1.0;  // all zero: the middle colour
        lim = {-m, m};
        if (scale.vmin) lim = {*scale.vmin, -*scale.vmin};
        if (scale.vmax) lim = {-*scale.vmax, *scale.vmax};
    } else {
        lim = {scale.vmin.value_or(range.lo), scale.vmax.value_or(range.hi)};
        from_data = true;
    }
    if (!from_data && !(lim.lo < lim.hi)) {
        return invalid("vmin must be below vmax");
    }
    if (log && ((scale.vmin && *scale.vmin <= 0.0) ||
                (scale.vmax && *scale.vmax <= 0.0) ||
                (!from_data && lim.lo <= 0.0))) {
        return invalid("a log scale needs limits above zero");
    }
    const bool all_equal = !scale.vmin && !scale.vmax && from_data &&
                           lim.lo == lim.hi;

    std::vector<Color> out;
    out.reserve(values.size());
    for (const double v : values) {
        if (!std::isfinite(v)) {
            out.push_back({0, 0, 0, 0});
            continue;
        }
        double t = 0.0;
        if (log && v <= 0.0) {
            t = 0.0;
        } else if (all_equal) {
            t = 0.5;
        } else if (cyclic) {
            t = position(v, lim, log);
            t -= std::floor(t);
        } else if (scale.vmin && v <= lim.lo) {
            t = 0.0;  // before vmax: a given vmin may exceed all values
        } else if (v >= lim.hi) {
            t = 1.0;
        } else if (v > lim.lo) {
            t = position(v, lim, log);
        }
        if (power && !all_equal) t = apply_gamma(t, scale.gamma, map);
        out.push_back(sample(map, t));
    }
    return out;
}

}  // namespace cplotplot
