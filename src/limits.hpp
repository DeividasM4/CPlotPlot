#pragma once
/// @file
/// Private: automatic limits of an axis. Not installed.

#include <cplotplot/figure.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace cplotplot::detail {

/// Smallest and largest usable value of one coordinate.
struct Range {
    double low{std::numeric_limits<double>::infinity()};
    double high{-std::numeric_limits<double>::infinity()};

    void add(double v, Scale scale) {
        if (!std::isfinite(v) || (scale == Scale::Log && !(v > 0.0))) return;
        low = std::min(low, v);
        high = std::max(high, v);
    }
    [[nodiscard]] bool empty() const { return low > high; }
};

/// Limits around the data, with a margin and never of zero length.
inline std::pair<double, double> automatic_limits(const Range& r,
                                                  Scale scale,
                                                  double margin) {
    if (scale == Scale::Log) {
        if (r.empty()) return {1.0, 10.0};
        double a = std::log10(r.low), b = std::log10(r.high);
        if (b - a < 1e-9) {
            a -= 0.5;
            b += 0.5;
        } else {
            const double m = margin * (b - a);
            a -= m;
            b += m;
        }
        return {std::pow(10.0, std::max(a, -307.0)),
                std::pow(10.0, std::min(b, 308.0))};
    }
    if (r.empty()) return {0.0, 1.0};
    const double top = std::max(std::abs(r.low), std::abs(r.high));
    double extra = margin * (r.high - r.low);
    // One value, or values that differ only by rounding.
    if (r.high - r.low <= 1e-12 * top) extra = top > 0.0 ? 0.05 * top : 0.5;
    const double limit = 0.4 * std::numeric_limits<double>::max();
    return {std::max(r.low - extra, -limit), std::min(r.high + extra, limit)};
}

}  // namespace cplotplot::detail
