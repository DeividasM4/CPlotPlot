#include <cplotplot/colormap.hpp>

#include "color_mapper.hpp"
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
    case Colormap::Twilight: return detail::kTwilight;
    case Colormap::Inferno: return detail::kInferno;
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
double between(double v, Limits lim, bool log) {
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
    if (detail::cyclic(map)) t -= std::floor(t);
    const detail::ColorTable& colors = table(map);
    const auto n = static_cast<double>(colors.size());
    const double cell = std::clamp(std::floor(t * n), 0.0, n - 1.0);
    const std::uint32_t c = colors[static_cast<std::size_t>(cell)];
    return {static_cast<std::uint8_t>(c >> 16U & 0xffU),
            static_cast<std::uint8_t>(c >> 8U & 0xffU),
            static_cast<std::uint8_t>(c & 0xffU), 255};
}

namespace detail {

Expected<ColorMapper> ColorMapper::make(std::span<const double> values,
                                        Colormap map,
                                        const ColorScale& scale) {
    const bool log = scale.scaling == Scaling::Log;
    const bool power = scale.scaling == Scaling::Power;
    const bool wraps = cyclic(map);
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
    } else if (wraps) {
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
    ColorMapper m;
    m.map_ = map;
    m.scale_ = scale;
    m.low_ = lim.lo;
    m.high_ = lim.hi;
    m.all_equal_ = !scale.vmin && !scale.vmax && from_data &&
                   lim.lo == lim.hi;

    // A colour bar needs a length, whatever the values are.
    if (!(lim.lo < lim.hi)) {
        const bool none = range.lo > range.hi;
        if (scale.vmin) {
            lim.hi = log ? 10.0 * lim.lo : lim.lo + std::abs(lim.lo) + 1.0;
        } else if (scale.vmax) {
            lim.lo = log ? 0.1 * lim.hi : lim.hi - std::abs(lim.hi) - 1.0;
        } else if (none) {
            lim = log ? Limits{1.0, 10.0} : Limits{0.0, 1.0};
        } else if (log) {
            lim = {lim.lo / std::sqrt(10.0), lim.hi * std::sqrt(10.0)};
        } else {
            const double by = lim.lo == 0.0 ? 0.5 : 0.05 * std::abs(lim.lo);
            lim = {lim.lo - by, lim.hi + by};
        }
    }
    m.bar_low_ = lim.lo;
    m.bar_high_ = lim.hi;
    return m;
}

double ColorMapper::position(double v) const noexcept {
    const bool log = scale_.scaling == Scaling::Log;
    double t = 0.0;
    if (log && v <= 0.0) {
        t = 0.0;
    } else if (all_equal_) {
        return 0.5;
    } else if (cyclic(map_)) {
        t = between(v, {low_, high_}, log);
        t -= std::floor(t);
    } else if (scale_.vmin && v <= low_) {
        t = 0.0;  // before vmax: a given vmin may exceed all values
    } else if (v >= high_) {
        t = 1.0;
    } else if (v > low_) {
        t = between(v, {low_, high_}, log);
    }
    if (scale_.scaling == Scaling::Power) {
        t = apply_gamma(t, scale_.gamma, map_);
    }
    return t;
}

Color ColorMapper::color(double v) const noexcept {
    if (!std::isfinite(v)) return {0, 0, 0, 0};
    return sample(map_, position(v));
}

double ColorMapper::bar_position(double v) const noexcept {
    if (v <= bar_low_) return 0.0;
    if (v >= bar_high_) return 1.0;
    const double t = between(v, {bar_low_, bar_high_},
                             scale_.scaling == Scaling::Log);
    return scale_.scaling == Scaling::Power
               ? apply_gamma(t, scale_.gamma, map_)
               : t;
}

}  // namespace detail

Expected<std::vector<Color>> map_colors(std::span<const double> values,
                                        Colormap map,
                                        const ColorScale& scale) {
    const auto mapper = detail::ColorMapper::make(values, map, scale);
    if (!mapper) return unexpected(mapper.error());
    std::vector<Color> out;
    out.reserve(values.size());
    for (const double v : values) out.push_back(mapper->color(v));
    return out;
}

}  // namespace cplotplot
